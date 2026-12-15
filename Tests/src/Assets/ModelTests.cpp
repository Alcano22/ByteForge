#include "TestUtilities.h"

#include <Engine/Assets/Model.h>
#include <Engine/Assets/AssetSettings.h>
#include <Engine/Assets/AssetType.h>
#include <Engine/Scene/Components.h>
#include <Engine/Scene/Entity.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/SceneSerializer.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cstring>
#include <string>
#include <string_view>
#include <variant>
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

    constexpr std::string_view MaterialGltf = R"({
        "asset": { "version": "2.0" },
        "extensionsUsed": [ "KHR_texture_transform", "KHR_materials_emissive_strength" ],
        "images": [ { "uri": "textures/bricks_color.png" }, { "uri": "textures/bricks_normal.png" } ],
        "textures": [ { "source": 0 }, { "source": 1 } ],
        "materials": [
            {
                "name": "Bricks",
                "pbrMetallicRoughness": {
                    "baseColorFactor": [ 1, 0.2140411, 0, 0.5 ],
                    "metallicFactor": 0.25,
                    "roughnessFactor": 0.75,
                    "baseColorTexture": {
                        "index": 0,
                        "extensions": { "KHR_texture_transform": { "scale": [ 2, 3 ], "offset": [ 0.5, 0 ] } }
                    }
                },
                "normalTexture": { "index": 1, "scale": 0.5 },
                "emissiveFactor": [ 1, 0, 0 ],
                "extensions": { "KHR_materials_emissive_strength": { "emissiveStrength": 4 } },
                "alphaMode": "MASK",
                "alphaCutoff": 0.3
            },
            { "alphaMode": "BLEND" }
        ]
    })";

    constexpr std::string_view EmbeddedImageGltf = R"({
        "asset": { "version": "2.0" },
        "buffers": [ { "byteLength": 4, "uri": "data:application/octet-stream;base64,YWJjZA==" } ],
        "bufferViews": [ { "buffer": 0, "byteOffset": 0, "byteLength": 4 } ],
        "images": [ { "name": "Embedded", "bufferView": 0, "mimeType": "image/png" } ],
        "textures": [ { "source": 0 } ],
        "materials": [ { "name": "Leaf", "normalTexture": { "index": 0 }, "doubleSided": true } ]
    })";

    template<typename T>
    T Parameter(const ModelMaterialData& material, const std::string_view name)
    {
        const auto it = material.Data.Parameters.find(name);
        REQUIRE(it != material.Data.Parameters.end());
        REQUIRE(std::holds_alternative<T>(it->second));
        return std::get<T>(it->second);
    }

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
    const Result<ModelInfo> info = ReadModelInfo(Bytes(file));
    RequireSuccess(info);
    CHECK(info->MeshNames == std::vector<std::string>{ "Tri" });
    CHECK(info->Materials.empty());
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

TEST_CASE("glTF materials become Mesh Standard values", "[assets][model][material]")
{
    const std::string file(MaterialGltf);
    const Result<ModelInfo> info = ReadModelInfo(Bytes(file));
    RequireSuccess(info);

    REQUIRE(info->Materials.size() == 2);
    const ModelMaterialData& bricks = info->Materials[0];

    CHECK(bricks.Name == "Bricks");
    CHECK(bricks.Data.Shader == MeshStandardShaderId);
    CHECK(Parameter<f32>(bricks, "u_Metallic") == 0.25f);
    CHECK(Parameter<f32>(bricks, "u_Roughness") == 0.75f);
    CHECK(Parameter<f32>(bricks, "u_AlphaCutoff") == 0.3f);
    CHECK(Parameter<f32>(bricks, "u_NormalScale") == 0.5f);
    CHECK(Parameter<f32>(bricks, "u_EmissionStrength") == 4.0f);
    CHECK(Parameter<glm::vec4>(bricks, "u_BaseColorMapTransform") == glm::vec4(2.0f, 3.0f, 0.5f, 0.0f));
    CHECK_FALSE(bricks.Data.Parameters.contains("u_UVScale"));

    const glm::vec4 baseColor = Parameter<glm::vec4>(bricks, "u_BaseColor");
    CHECK_THAT(baseColor.g, WithinAbs(0.5, 1e-3));
    CHECK(baseColor.a == 0.5f);

    CHECK(bricks.Textures == std::vector<ModelTextureSlot>{
        { .Parameter = "u_BaseColorMap", .Image = 0 },
        { .Parameter = "u_NormalMap", .Image = 1 }
    });
    CHECK(bricks.Warnings.empty());

    REQUIRE(info->Images.size() == 2);
    CHECK(info->Images[0].Uri == "textures/bricks_color.png");
    CHECK(info->Images[0].Name == "bricks_color");
}

TEST_CASE("Submeshes remember their glTF material", "[assets][model][material]")
{
    std::string file = MakeGltf(std::string("data:application/octet-stream;base64,") + std::string(TriangleBase64));

    constexpr std::string_view primitive = R"("indices": 1 })";
    file.replace(file.find(primitive), primitive.size(), R"("indices": 1, "material": 0 })");
    file.replace(file.find(R"("meshes":)"), 0, R"("materials": [ { "name": "Red" } ], )");

    const Result<ModelData> model = ParseModel(Bytes(file), NoFiles);
    RequireSuccess(model);

    REQUIRE(model->Materials.size() == 1);
    CHECK(model->Materials[0].Name == "Red");
    CHECK(model->Meshes[0].SubmeshMaterials == std::vector<std::optional<usize>>{ 0 });
}

TEST_CASE("Material ids are stable and distinct from mesh ids", "[assets][model][material]")
{
    const UUID model(1234);
    CHECK(GetModelMaterialId(model, 0) == GetModelMaterialId(model, 0));
    CHECK(GetModelMaterialId(model, 0) != GetModelMaterialId(model, 1));
    CHECK(GetModelMaterialId(model, 0) != GetModelMeshId(model, 0));
}

TEST_CASE("Model settings keep remapped materials", "[assets][model][material]")
{
    ModelAssetSettings settings;
    settings.ImportScale = 0.01f;
    settings.RemappedMaterials[2] = UUID(99);
    settings.ExtractedTextures[1] = UUID(55);
    settings.TexturesConfigured = true;

    const AssetSettings read = DeserializeAssetSettings(AssetType::Model, SerializeAssetSettings(settings));
    const auto* model = std::get_if<ModelAssetSettings>(&read);
    REQUIRE(model != nullptr);
    CHECK(model->ImportScale == 0.01f);
    CHECK(model->RemappedMaterials == std::map<u32, UUID>{ { 2u, UUID(99) } });
    CHECK(model->ExtractedTextures == std::map<u32, UUID>{ { 1u, UUID(55) } });
    CHECK(model->TexturesConfigured);
}

TEST_CASE("Embedded glTF images are described and can be read", "[assets][model][texture]")
{
    const std::string file(EmbeddedImageGltf);

    const Result<ModelInfo> info = ReadModelInfo(Bytes(file));
    RequireSuccess(info);

    REQUIRE(info->Images.size() == 1);
    const ModelImageData& image = info->Images[0];
    CHECK(image.Name == "Embedded");
    CHECK(image.Uri.empty());
    CHECK(image.Extension == ".png");
    CHECK(image.Usage == ModelImageUsage::Normal);

    const Result<std::vector<std::byte>> bytes = ReadModelImage(Bytes(file), NoFiles, 0);
    RequireSuccess(bytes);
    const std::string text(reinterpret_cast<const char*>(bytes->data()), bytes->size());
    CHECK(text == "abcd");

    CHECK_FALSE(ReadModelImage(Bytes(file), NoFiles, 1).has_value());
}

TEST_CASE("glTF double-sided materials stay double-sided", "[assets][model][material]")
{
    const std::string file(EmbeddedImageGltf);
    const Result<ModelInfo> info = ReadModelInfo(Bytes(file));
    RequireSuccess(info);

    REQUIRE(info->Materials.size() == 1);
    CHECK(info->Materials[0].Data.DoubleSided);
}

TEST_CASE("Image usage decides the texture settings", "[assets][model][texture]")
{
    const std::string file(MaterialGltf);
    const Result<ModelInfo> info = ReadModelInfo(Bytes(file));
    RequireSuccess(info);

    CHECK(info->Images[0].Usage == ModelImageUsage::Color);
    CHECK(info->Images[1].Usage == ModelImageUsage::Normal);
    CHECK(info->Images[0].Extension == ".png");

    CHECK(GetModelTextureSettings(ModelImageUsage::Normal).Type == TextureType::NormalMap);
    CHECK(GetModelTextureSettings(ModelImageUsage::Linear).Sampling.Format == ImageFormat::RGBA8_UNORM);
    CHECK(GetModelTextureSettings(ModelImageUsage::Color).Sampling.Format == ImageFormat::RGBA8_SRGB);
}

TEST_CASE("Texture ids are distinct from mesh and material ids", "[assets][model][texture]")
{
    const UUID model(1234);
    CHECK(GetModelTextureId(model, 0) == GetModelTextureId(model, 0));
    CHECK(GetModelTextureId(model, 0) != GetModelTextureId(model, 1));
    CHECK(GetModelTextureId(model, 0) != GetModelMeshId(model, 0));
    CHECK(GetModelTextureId(model, 0) != GetModelMaterialId(model, 0));
}

TEST_CASE("Environment map settings survive the round trip and are clamped", "[assets][environment]")
{
    CHECK(AssetTypeFromExtension(".HDR") == AssetType::EnvironmentMap);

    const AssetSettings read = DeserializeAssetSettings(AssetType::EnvironmentMap,
                                                        SerializeAssetSettings(EnvironmentMapSettings{ .MaxWidth = 4096 }));
    const auto* settings = std::get_if<EnvironmentMapSettings>(&read);
    REQUIRE(settings != nullptr);
    CHECK(settings->MaxWidth == 4096);

    const AssetSettings huge = DeserializeAssetSettings(AssetType::EnvironmentMap, nlohmann::json{ { "maxWidth", 100000 } });
    CHECK(std::get<EnvironmentMapSettings>(huge).MaxWidth == MaxEnvironmentMapWidth);
}

TEST_CASE("glTF blending becomes a transparent surface", "[assets][model][material]")
{
    const std::string file(MaterialGltf);
    const Result<ModelInfo> info = ReadModelInfo(Bytes(file));
    RequireSuccess(info);

    const ModelMaterialData& blended = info->Materials[1];
    CHECK(blended.Name == "Material 1");
    CHECK(blended.Data.Surface == SurfaceType::Transparent);
    CHECK(blended.Data.Transparency == TransparencyMode::Alpha);
    CHECK(Parameter<f32>(blended, "u_AlphaCutoff") == 0.0f);
    CHECK(Parameter<f32>(blended, "u_Metallic") == 1.0f);
    CHECK(blended.Warnings.empty());
}

TEST_CASE("glTF transmission becomes refracting glass", "[assets][model][material]")
{
    const std::string file = R"({
        "asset": { "version": "2.0" },
        "extensionsUsed": [ "KHR_materials_transmission", "KHR_materials_ior", "KHR_materials_volume" ],
        "materials": [ {
            "name": "Glass",
            "extensions": {
                "KHR_materials_transmission": { "transmissionFactor": 1.0 },
                "KHR_materials_ior": { "ior": 1.33 },
                "KHR_materials_volume": { "thicknessFactor": 0.2 }
            }
        } ]
    })";

    const Result<ModelInfo> info = ReadModelInfo(Bytes(file));
    RequireSuccess(info);
    REQUIRE(info->Materials.size() == 1);

    const ModelMaterialData& glass = info->Materials[0];
    CHECK(glass.Data.Surface == SurfaceType::Transparent);
    CHECK(glass.Data.Transparency == TransparencyMode::Premultiplied);
    CHECK(Parameter<f32>(glass, "u_Transmission") == 1.0f);
    CHECK_THAT(Parameter<f32>(glass, "u_IOR"), Catch::Matchers::WithinAbs(1.33, 1e-5));
    CHECK_THAT(Parameter<f32>(glass, "u_Thickness"), Catch::Matchers::WithinAbs(0.2, 1e-5));
    CHECK(glass.Warnings.empty());
}

TEST_CASE("Every glTF map keeps its own texture transform", "[assets][model][material]")
{
    std::string file(MaterialGltf);
    constexpr std::string_view normal = R"("normalTexture": { "index": 1, "scale": 0.5 })";
    file.replace(file.find(normal), normal.size(),
                 R"("normalTexture": { "index": 1, "scale": 0.5, )"
                 R"("extensions": { "KHR_texture_transform": { "scale": [ 4, 4 ], "offset": [ 0, 0.25 ] } } })");

    const Result<ModelInfo> info = ReadModelInfo(Bytes(file));
    RequireSuccess(info);

    const ModelMaterialData& bricks = info->Materials[0];
    CHECK(Parameter<glm::vec4>(bricks, "u_BaseColorMapTransform") == glm::vec4(2.0f, 3.0f, 0.5f, 0.0f));
    CHECK(Parameter<glm::vec4>(bricks, "u_NormalMapTransform") == glm::vec4(4.0f, 4.0f, 0.0f, 0.25f));
    CHECK(bricks.Warnings.empty());
}

TEST_CASE("The glTF clearcoat layer becomes Mesh Standard values", "[assets][model][material]")
{
    const std::string file = R"({
        "asset": { "version": "2.0" },
        "extensionsUsed": [ "KHR_materials_clearcoat" ],
        "images": [ { "uri": "textures/coat.png" }, { "uri": "textures/coat_normal.png" } ],
        "textures": [ { "source": 0 }, { "source": 1 } ],
        "materials": [ {
            "name": "Paint",
            "extensions": { "KHR_materials_clearcoat": {
                "clearcoatFactor": 0.8,
                "clearcoatTexture": { "index": 0 },
                "clearcoatRoughnessFactor": 0.2,
                "clearcoatRoughnessTexture": { "index": 0 },
                "clearcoatNormalTexture": { "index": 1, "scale": 0.5 }
            } }
        } ]
    })";

    const Result<ModelInfo> info = ReadModelInfo(Bytes(file));
    RequireSuccess(info);

    const ModelMaterialData& paint = info->Materials[0];
    CHECK(Parameter<f32>(paint, "u_Clearcoat") == 0.8f);
    CHECK(Parameter<f32>(paint, "u_ClearcoatRoughness") == 0.2f);
    CHECK(Parameter<f32>(paint, "u_ClearcoatNormalScale") == 0.5f);
    CHECK(paint.Textures == std::vector<ModelTextureSlot>{
        { .Parameter = "u_ClearcoatMap",          .Image = 0 },
        { .Parameter = "u_ClearcoatRoughnessMap", .Image = 0 },
        { .Parameter = "u_ClearcoatNormalMap",    .Image = 1 }
    });
    CHECK(paint.Warnings.empty());

    CHECK(info->Images[0].Usage == ModelImageUsage::Linear);
    CHECK(info->Images[1].Usage == ModelImageUsage::Normal);
}

TEST_CASE("The glTF sheen layer becomes Mesh Standard values", "[assets][model][material]")
{
    const std::string file = R"({
        "asset": { "version": "2.0" },
        "extensionsUsed": [ "KHR_materials_sheen" ],
        "images": [ { "uri": "textures/sheen_color.png" }, { "uri": "textures/sheen_roughness.png" } ],
        "textures": [ { "source": 0 }, { "source": 1 } ],
        "materials": [ {
            "name": "Velvet",
            "extensions": { "KHR_materials_sheen": {
                "sheenColorFactor": [ 1, 0, 0 ],
                "sheenColorTexture": { "index": 0 },
                "sheenRoughnessFactor": 0.5,
                "sheenRoughnessTexture": { "index": 1 }
            } }
        } ]
    })";

    const Result<ModelInfo> info = ReadModelInfo(Bytes(file));
    RequireSuccess(info);

    const ModelMaterialData& velvet = info->Materials[0];
    const glm::vec3 sheenColor = Parameter<glm::vec3>(velvet, "u_SheenColor");
    CHECK_THAT(sheenColor.r, WithinAbs(1.0, 1e-5));
    CHECK(sheenColor.g == 0.0f);
    CHECK(sheenColor.b == 0.0f);
    CHECK(Parameter<f32>(velvet, "u_SheenRoughness") == 0.5f);
    CHECK(velvet.Textures == std::vector<ModelTextureSlot>{
        { .Parameter = "u_SheenColorMap",     .Image = 0 },
        { .Parameter = "u_SheenRoughnessMap", .Image = 1 }
    });
    CHECK(velvet.Warnings.empty());

    CHECK(info->Images[0].Usage == ModelImageUsage::Color);
    CHECK(info->Images[1].Usage == ModelImageUsage::Linear);
}
