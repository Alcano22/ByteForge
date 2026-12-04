#include <Engine/Scene/Components.h>
#include <Engine/Scene/Entity.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/SceneSerializer.h>

#include <catch2/catch_test_macros.hpp>

#include <glm/glm.hpp>
#include <nlohmann/json.hpp>

using namespace ByteForge;

TEST_CASE("3D lights survive the round trip through JSON", "[scene][light3d][serializer]")
{
    Scene scene;
    const Entity entity = scene.CreateEntity("Lamp");

    auto& light = entity.AddComponent<Light3DComponent>();
    light.Type = Light3DType::Spot;
    light.Color = { 1.0f, 0.5f, 0.25f };
    light.Intensity = 3.0f;
    light.Range = 12.0f;
    light.InnerAngle = glm::radians(20.0f);
    light.OuterAngle = glm::radians(50.0f);

    Scene loaded;
    SceneSerializer::Deserialize(loaded, SceneSerializer::Serialize(scene));

    const Entity copy = loaded.FindEntityByUUID(entity.GetUUID());
    REQUIRE(copy.IsValid());
    CHECK(copy.GetComponent<Light3DComponent>() == light);
}

TEST_CASE("Broken 3D light values are repaired when read", "[scene][light3d][serializer]")
{
    const nlohmann::json data = {
        { "entities", nlohmann::json::array({ {
            { "uuid", 5 },
            { "light3D", {
                { "type", "Laser" },
                { "range", -4.0f },
                { "innerAngle", 2.0f },
                { "outerAngle", 1.0f }
            } }
        } }) }
    };

    Scene scene;
    SceneSerializer::Deserialize(scene, data);

    const Entity entity = scene.FindEntityByUUID(UUID(5));
    REQUIRE(entity.IsValid());

    const auto& light = entity.GetComponent<Light3DComponent>();
    CHECK(light.Type == Light3DType::Point);
    CHECK(light.Range == 0.0f);
    CHECK(light.InnerAngle == light.OuterAngle);
}

TEST_CASE("The mesh material and tint survive the round trip through JSON", "[scene][mesh][serializer]")
{
    Scene scene;
    const Entity entity = scene.CreateEntity("Crate");

    auto& meshRenderer = entity.AddComponent<MeshRendererComponent>();
    meshRenderer.SetMaterial(0, UUID(77));
    meshRenderer.Color = glm::vec4(0.5f, 0.25f, 1.0f, 1.0f);

    Scene loaded;
    SceneSerializer::Deserialize(loaded, SceneSerializer::Serialize(scene));

    const auto& read = loaded.FindEntityByUUID(entity.GetUUID()).GetComponent<MeshRendererComponent>();
    CHECK(read.GetMaterial(0) == UUID(77));
    CHECK(read.Color == glm::vec4(0.5f, 0.25f, 1.0f, 1.0f));
}
