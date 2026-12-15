#include <Engine/Scene/Components.h>
#include <Engine/Scene/Entity.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/SceneSerializer.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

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

TEST_CASE("The scene environment survives the round trip through JSON", "[scene][environment][serializer]")
{
    Scene scene;
    EnvironmentSettings& environment = scene.GetEnvironment();
    environment.Mode = EnvironmentMode::Procedural;
    environment.Sky.SkyColor = { 0.1f, 0.2f, 0.3f };
    environment.Sky.SunSize = 4.0f;
    environment.Intensity = 1.5f;
    environment.Map = UUID(4242);
    environment.Rotation = -45.0f;

    Scene loaded;
    SceneSerializer::Deserialize(loaded, SceneSerializer::Serialize(scene));
    CHECK(loaded.GetEnvironment() == environment);
}

TEST_CASE("Ambient lights of old scenes become a color environment", "[scene][environment][serializer]")
{
    const nlohmann::json data = {
        { "version", 1 },
        { "entities", nlohmann::json::array({
            {
                { "uuid", 5 },
                { "tag", "Ambient Light" },
                { "light3D", { { "type", "Ambient" }, { "color", { 1.0, 0.5, 0.25 } }, { "intensity", 0.4 } } }
            }
        }) }
    };

    Scene scene;
    SceneSerializer::Deserialize(scene, data);

    const EnvironmentSettings& environment = scene.GetEnvironment();
    CHECK(environment.Mode == EnvironmentMode::Color);
    CHECK_THAT(environment.Color.r, Catch::Matchers::WithinAbs(0.4, 1e-6));
    CHECK_THAT(environment.Color.g, Catch::Matchers::WithinAbs(0.2, 1e-6));
    CHECK_THAT(environment.Color.b, Catch::Matchers::WithinAbs(0.1, 1e-6));

    const Entity entity = scene.FindEntityByUUID(UUID(5));
    REQUIRE(entity.IsValid());
    CHECK_FALSE(entity.HasComponent<Light3DComponent>());
}

TEST_CASE("Scenes without an environment get the procedural sky", "[scene][environment][serializer]")
{
    Scene scene;
    SceneSerializer::Deserialize(scene, nlohmann::json{ { "version", 1 }, { "entities", nlohmann::json::array() } });
    CHECK(scene.GetEnvironment() == EnvironmentSettings{});
}

TEST_CASE("Shadow settings of lights and meshes survive the round trip", "[scene][shadows][serializer]")
{
    Scene scene;
    const Entity sun = scene.CreateEntity("Sun");
    auto& light = sun.AddComponent<Light3DComponent>();
    light.Type = Light3DType::Directional;
    light.CastShadows = true;
    light.ShadowStrength = 0.75f;
    light.ShadowDepthBias = 2.0f;
    light.ShadowNormalBias = 0.5f;

    const Entity cube = scene.CreateEntity("Cube");
    auto& meshRenderer = cube.AddComponent<MeshRendererComponent>();
    meshRenderer.CastShadows = false;
    meshRenderer.ReceiveShadows = false;

    Scene loaded;
    SceneSerializer::Deserialize(loaded, SceneSerializer::Serialize(scene));

    const auto& readLight = loaded.FindEntityByUUID(sun.GetUUID()).GetComponent<Light3DComponent>();
    CHECK(readLight.CastShadows);
    CHECK(readLight.ShadowStrength == 0.75f);
    CHECK(readLight.ShadowDepthBias == 2.0f);
    CHECK(readLight.ShadowNormalBias == 0.5f);

    const auto& readMesh = loaded.FindEntityByUUID(cube.GetUUID()).GetComponent<MeshRendererComponent>();
    CHECK_FALSE(readMesh.CastShadows);
    CHECK_FALSE(readMesh.ReceiveShadows);
}
