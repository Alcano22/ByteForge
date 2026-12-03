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
