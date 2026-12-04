#include "TestUtilities.h"

#include <Engine/Assets/Model.h>
#include <Engine/Scene/Components.h>
#include <Engine/Scene/Entity.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/SceneSerializer.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cstring>
#include <string>
#include <string_view>
#include <vector>

using namespace ByteForge;
using namespace ByteForge::Tests;
using Catch::Matchers::WithinAbs;

namespace
{
    constexpr std::string_view TriangleGltf = R"({
        "asset": { "version": "2.0" },
        "scene": 0,
        "scenes": [ { "nodes": [ 0 ] } ],
        "nodes": [
            { "name": "Root", "translation": [ 1, 0, 0 ], "children": [ 1 ] },
            { "name": "Child", "mesh": 0, "translation": [ 0, 2, 0 ], "scale": [ 2, 2, 2 ] }
        ],
        "meshes": [ { "name": "Tri", "primitives": [ { "attributes": { "POSITION": 0 }, "indices": 1 } ] } ],
        "buffers": [ { "byteLength": 42, "uri": "@URI@" } ],
        "bufferViews": [
            { "buffer": 0, "byteOffset": 0, "byteLength": 36 },
            { "buffer": 0, "byteOffset": 36, "byteLength": 6 }
        ],
        "accessors": [
            { "bufferView": 0, "componentType": 5126, "count": 3, "type": "VEC3", "min": [ 0, 0, 0 ], "max": [ 1, 1, 0 ] },
            { "bufferView": 1, "componentType": 5123, "count": 3, "type": "SCALAR" }
        ]
    })";

    constexpr std::string_view TriangleBase64 = "AAAAAAAAAAAAAAAAAACAPwAAAAAAAAAAAAAAAAAAgD8AAAAAAAABAAIA";

    std::string MakeGltf(const std::string_view uri)
    {
        std::string text(TriangleGltf);
        text.replace(text.find("@URI@"), 5, uri);
        return text;
    }

    std::string MakeTwoPrimitiveGltf()
    {
        std::string text = MakeGltf(std::string("data:application/octet-stream;base64,") + std::string(TriangleBase64));
        constexpr std::string_view one = R"([ { "attributes": { "POSITION": 0 }, "indices": 1 } ])";
        constexpr std::string_view two = R"([ { "attributes": { "POSITION": 0 }, "indices": 1 },
                                              { "attributes": { "POSITION": 0 }, "indices": 1 } ])";
        text.replace(text.find(one), one.size(), two);
        return text;
    }

    std::span<const std::byte> Bytes(const std::string& text)
    {
        return std::as_bytes(std::span(text.data(), text.size()));
    }

    std::vector<std::byte> TriangleBuffer()
    {
        constexpr f32 positions[] = { 0, 0, 0, 1, 0, 0, 0, 1, 0 };
        constexpr u16 indices[] = { 0, 1, 2 };

        std::vector<std::byte> bytes(sizeof(positions) + sizeof(indices));
        std::memcpy(bytes.data(), positions, sizeof(positions));
        std::memcpy(bytes.data() + sizeof(positions), indices, sizeof(indices));
        return bytes;
    }

    Result<std::vector<std::byte>> NoFiles(const fs::path&)
    {
        return Unexpected("no external files in this test");
    }

    void CheckNear(const glm::vec3& actual, const glm::vec3& expected)
    {
        CHECK_THAT(actual.x, WithinAbs(expected.x, 1e-5));
        CHECK_THAT(actual.y, WithinAbs(expected.y, 1e-5));
        CHECK_THAT(actual.z, WithinAbs(expected.z, 1e-5));
    }
}

TEST_CASE("A glTF triangle with an embedded buffer is parsed", "[assets][model]")
{
    const std::string file = MakeGltf(std::string("data:application/octet-stream;base64,") + std::string(TriangleBase64));
    const Result<ModelData> model = ParseModel(Bytes(file), NoFiles);
    RequireSuccess(model);

    REQUIRE(model->Meshes.size() == 1);
    const ModelMeshData& mesh = model->Meshes[0];
    CHECK(mesh.Name == "Tri");
    REQUIRE(mesh.Vertices.size() == 3);
    CHECK(mesh.Indices == std::vector<u32>{ 0, 1, 2 });
    CHECK(mesh.Submeshes == std::vector<Submesh>{ { .First = 0, .Count = 3 } });
    CheckNear(mesh.Vertices[1].Position, { 1.0f, 0.0f, 0.0f });

    for (const MeshVertex& vertex : mesh.Vertices)
    {
        CheckNear(vertex.Normal, { 0.0f, 0.0f, 1.0f });
        CHECK_THAT(glm::dot(glm::vec3(vertex.Tangent), vertex.Normal), WithinAbs(0.0, 1e-4));
        CHECK(std::abs(vertex.Tangent.w) == 1.0f);
    }
}

TEST_CASE("Model nodes keep their hierarchy and transforms", "[assets][model]")
{
    const std::string file = MakeGltf(std::string("data:application/octet-stream;base64,") + std::string(TriangleBase64));
    const Result<ModelData> model = ParseModel(Bytes(file), NoFiles);
    RequireSuccess(model);

    REQUIRE(model->Nodes.size() == 2);

    const ModelNode& root = model->Nodes[0];
    CHECK(root.Name == "Root");
    CHECK_FALSE(root.Parent.has_value());
    CHECK_FALSE(root.MeshIndex.has_value());
    CheckNear(root.Position, { 1.0f, 0.0f, 0.0f });

    const ModelNode& child = model->Nodes[1];
    CHECK(child.Name == "Child");
    CHECK(child.Parent == 0u);
    CHECK(child.MeshIndex == 0u);
    CheckNear(child.Position, { 0.0f, 2.0f, 0.0f });
    CheckNear(child.Scale, { 2.0f, 2.0f, 2.0f });
}

TEST_CASE("The import scale scales vertices and node positions but not node scales", "[assets][model]")
{
    const std::string file = MakeGltf(std::string("data:application/octet-stream;base64,") + std::string(TriangleBase64));
    const Result<ModelData> model = ParseModel(Bytes(file), NoFiles, 0.5f);
    RequireSuccess(model);

    CheckNear(model->Meshes[0].Vertices[1].Position, { 0.5f, 0.0f, 0.0f });
    CheckNear(model->Nodes[0].Position, { 0.5f, 0.0f, 0.0f });
    CheckNear(model->Nodes[1].Position, { 0.0f, 1.0f, 0.0f });
    CheckNear(model->Nodes[1].Scale, { 2.0f, 2.0f, 2.0f });

    CHECK_FALSE(ParseModel(Bytes(file), NoFiles, 0.0f).has_value());
}

TEST_CASE("External buffers are read through the given reader", "[assets][model]")
{
    const std::string file = MakeGltf("tri%20data.bin");

    fs::path requested;
    const Result<ModelData> model = ParseModel(Bytes(file), [&requested](const fs::path& path)
        -> Result<std::vector<std::byte>>
    {
        requested = path;
        return TriangleBuffer();
    });
    RequireSuccess(model);

    CHECK(requested == fs::path("tri data.bin"));
    CHECK(model->Meshes[0].Vertices.size() == 3);

    CHECK_FALSE(ParseModel(Bytes(file), NoFiles).has_value());
}

TEST_CASE("Mesh names are listed without loading the buffers", "[assets][model]")
{
    const std::string file = MakeGltf("missing.bin");

    const Result<std::vector<std::string>> names = ReadModelMeshNames(Bytes(file));
    RequireSuccess(names);
    CHECK(*names == std::vector<std::string>{ "Tri" });

    const std::string broken = "{ not json";
    CHECK_FALSE(ReadModelMeshNames(Bytes(broken)).has_value());
}

TEST_CASE("Mesh ids are stable and distinct", "[assets][model]")
{
    const UUID model(1234);

    CHECK(GetModelMeshId(model, 0) == GetModelMeshId(model, 0));
    CHECK(GetModelMeshId(model, 0) != GetModelMeshId(model, 1));
    CHECK(GetModelMeshId(model, 0) != GetModelMeshId(UUID(1235), 0));
    CHECK(GetModelMeshId(model, 0) != model);
}

TEST_CASE("A model becomes an entity tree with mesh renderers", "[assets][model][scene]")
{
    const std::string file = MakeGltf(std::string("data:application/octet-stream;base64,") + std::string(TriangleBase64));
    const Result<ModelData> model = ParseModel(Bytes(file), NoFiles);
    RequireSuccess(model);

    Scene scene;
    const UUID handle(77);
    const Entity root = CreateModelEntities(scene, handle, *model, "Triangle");
    CHECK(root.GetTag() == "Triangle");

    const std::vector<Entity> top = root.GetChildren();
    REQUIRE(top.size() == 1);
    CHECK(top[0].GetTag() == "Root");
    CHECK_FALSE(top[0].HasComponent<MeshRendererComponent>());

    const std::vector<Entity> nested = top[0].GetChildren();
    REQUIRE(nested.size() == 1);
    CHECK(nested[0].GetTag() == "Child");
    REQUIRE(nested[0].HasComponent<MeshRendererComponent>());
    CHECK(nested[0].GetComponent<MeshRendererComponent>().Mesh == GetModelMeshId(handle, 0));

    CheckNear(nested[0].GetWorldTransform().Position, { 1.0f, 2.0f, 0.0f });
}

TEST_CASE("A mesh renderer's mesh asset survives the round trip through JSON", "[scene][mesh][serializer]")
{
    Scene scene;
    const Entity entity = scene.CreateEntity("Part");
    entity.AddComponent<MeshRendererComponent>().Mesh = UUID(4242);

    Scene loaded;
    SceneSerializer::Deserialize(loaded, SceneSerializer::Serialize(scene));

    const Entity copy = loaded.FindEntityByUUID(entity.GetUUID());
    REQUIRE(copy.IsValid());
    CHECK(copy.GetComponent<MeshRendererComponent>().Mesh == UUID(4242));
}

TEST_CASE("Every glTF primitive becomes a submesh of one mesh", "[assets][model]")
{
    const std::string file = MakeTwoPrimitiveGltf();
    const Result<ModelData> model = ParseModel(Bytes(file), NoFiles);
    RequireSuccess(model);

    REQUIRE(model->Meshes.size() == 1);
    const ModelMeshData& mesh = model->Meshes[0];
    CHECK(mesh.Vertices.size() == 6);
    CHECK(mesh.Indices == std::vector<u32>{ 0, 1, 2, 3, 4, 5 });
    CHECK(mesh.Submeshes == std::vector<Submesh>{ { .First = 0, .Count = 3 }, { .First = 3, .Count = 3 } });
}
