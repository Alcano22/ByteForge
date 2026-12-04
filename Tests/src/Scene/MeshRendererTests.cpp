#include "TestUtilities.h"

#include <Engine/Scene/Components.h>
#include <Engine/Scene/Entity.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/SceneSerializer.h>

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

using namespace ByteForge;

TEST_CASE("Mesh renderers survive the round trip through JSON", "[scene][mesh][serializer]")
{
    Scene scene;
    const Entity entity = scene.CreateEntity("Ball");

    auto& meshRenderer = entity.AddComponent<MeshRendererComponent>();
    meshRenderer.Shape = PrimitiveShape::Sphere;
    meshRenderer.Color = { 0.2f, 0.4f, 0.6f, 1.0f };

    Scene loaded;
    SceneSerializer::Deserialize(loaded, SceneSerializer::Serialize(scene));

    const Entity copy = loaded.FindEntityByUUID(entity.GetUUID());
    REQUIRE(copy.IsValid());

    const auto& read = copy.GetComponent<MeshRendererComponent>();
    CHECK(read.Shape == PrimitiveShape::Sphere);
    CHECK(read.Color == glm::vec4(0.2f, 0.4f, 0.6f, 1.0f));
}

TEST_CASE("An unknown mesh shape falls back to a cube", "[scene][mesh][serializer]")
{
    const nlohmann::json data = {
        { "entities", nlohmann::json::array({ {
            { "uuid", 11 },
            { "meshRenderer", { { "shape", "Teapot" } } }
        } }) }
    };

    Scene scene;
    SceneSerializer::Deserialize(scene, data);

    const Entity entity = scene.FindEntityByUUID(UUID(11));
    REQUIRE(entity.IsValid());
    CHECK(entity.GetComponent<MeshRendererComponent>().Shape == PrimitiveShape::Cube);
    CHECK(entity.GetComponent<MeshRendererComponent>().Color == glm::vec4(1.0f));
}

TEST_CASE("Mesh renderer material slots grow and trim", "[scene][mesh]")
{
    MeshRendererComponent meshRenderer;
    CHECK_FALSE(meshRenderer.GetMaterial(3).IsSet());

    meshRenderer.SetMaterial(2, UUID(9));
    REQUIRE(meshRenderer.Materials.size() == 3);
    CHECK_FALSE(meshRenderer.GetMaterial(0).IsSet());
    CHECK(meshRenderer.GetMaterial(2) == UUID(9));

    meshRenderer.SetMaterial(5, UUID{ 0 });
    CHECK(meshRenderer.Materials.size() == 3);

    meshRenderer.SetMaterial(2, UUID{ 0 });
    CHECK(meshRenderer.Materials.empty());
}

TEST_CASE("Mesh renderer material slots survive the round trip through JSON", "[scene][mesh][serializer]")
{
    Scene scene;
    const Entity entity = scene.CreateEntity("Car");

    auto& meshRenderer = entity.AddComponent<MeshRendererComponent>();
    meshRenderer.SetMaterial(0, UUID(11));
    meshRenderer.SetMaterial(2, UUID(33));

    Scene loaded;
    SceneSerializer::Deserialize(loaded, SceneSerializer::Serialize(scene));

    const auto& read = loaded.FindEntityByUUID(entity.GetUUID()).GetComponent<MeshRendererComponent>();
    REQUIRE(read.Materials.size() == 3);
    CHECK(read.GetMaterial(0) == UUID(11));
    CHECK_FALSE(read.GetMaterial(1).IsSet());
    CHECK(read.GetMaterial(2) == UUID(33));
}

TEST_CASE("The old single mesh material key is read as slot 0", "[scene][mesh][serializer]")
{
    const nlohmann::json json = { { "shape", "Cube" }, { "material", 77 } };

    MeshRendererComponent meshRenderer;
    MeshRendererComponent::Read(meshRenderer, json);

    REQUIRE(meshRenderer.Materials.size() == 1);
    CHECK(meshRenderer.GetMaterial(0) == UUID(77));
}
