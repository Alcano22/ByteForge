#include "TestUtilities.h"

#include <Engine/Scene/Components.h>
#include <Engine/Scene/Entity.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/SceneCamera.h>
#include <Engine/Scene/SceneSerializer.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <glm/gtc/constants.hpp>
#include <nlohmann/json.hpp>

#include <cmath>

using namespace ByteForge;
using Catch::Matchers::WithinAbs;

namespace
{
    constexpr f64 Tolerance = 1e-4;
    const glm::vec2 Viewport{ 200.0f, 100.0f };

    void CheckNear(const glm::vec2& actual, const glm::vec2& expected)
    {
        CHECK_THAT(actual.x, WithinAbs(expected.x, Tolerance));
        CHECK_THAT(actual.y, WithinAbs(expected.y, Tolerance));
    }

    TransformComponent At(const glm::vec3& position)
    {
        TransformComponent transform;
        transform.Position = position;
        return transform;
    }
}

TEST_CASE("An orthographic camera picks the same point at any depth", "[scene][camera]")
{
    CameraComponent settings;
    settings.OrthographicSize = 5.0f;

    const SceneCamera camera = MakeSceneCamera(settings, At({ 3.0f, 4.0f, 0.0f }), Viewport.x / Viewport.y);

    CHECK_FALSE(camera.IsPerspective());
    CheckNear(ViewportPointToWorld(camera, Viewport * 0.5f, Viewport), { 3.0f, 4.0f });
    CheckNear(ViewportPointToWorld(camera, Viewport * 0.5f, Viewport, 50.0f), { 3.0f, 4.0f });
    CheckNear(ViewportPointToWorld(camera, { 100.0f, 0.0f }, Viewport), { 3.0f, 9.0f });
}

TEST_CASE("A perspective camera spreads its view over the plane it looks at", "[scene][camera]")
{
    CameraComponent settings;
    settings.Projection = CameraProjection::Perspective;
    settings.FieldOfView = 60.0f;

    const SceneCamera camera = MakeSceneCamera(settings, At({ 0.0f, 0.0f, 10.0f }), Viewport.x / Viewport.y);
    const f32 halfHeight = 10.0f * std::tan(glm::radians(30.0f));

    CHECK(camera.IsPerspective());
    CheckNear(ViewportPointToWorld(camera, Viewport * 0.5f, Viewport), { 0.0f, 0.0f });
    CheckNear(ViewportPointToWorld(camera, { 100.0f, 0.0f }, Viewport), { 0.0f, halfHeight });
    CheckNear(ViewportPointToWorld(camera, { 200.0f, 50.0f }, Viewport), { halfHeight * 2.0f, 0.0f });
}

TEST_CASE("Invalid perspective settings do not break the camera", "[scene][camera]")
{
    CameraComponent settings;
    settings.Projection = CameraProjection::Perspective;
    settings.FieldOfView = 0.0f;
    settings.PerspectiveNear = 0.0f;
    settings.PerspectiveFar = -5.0f;

    CHECK_NOTHROW(MakeSceneCamera(settings, At({ 0.0f, 0.0f, 10.0f }), 0.0f));
}

TEST_CASE("A perspective ray only hits planes in front of it", "[scene][camera]")
{
    const Ray ray{ .Origin = { 0.0f, 0.0f, 10.0f }, .Direction = { 0.0f, 0.0f, 1.0f } };

    CHECK_FALSE(IntersectPlaneZ(ray, 0.0f, true).has_value());
    REQUIRE(IntersectPlaneZ(ray, 0.0f, false).has_value());
    CHECK(IntersectPlaneZ(ray, 0.0f, false)->z == 0.0f);

    const Ray sideways{ .Origin = { 0.0f, 0.0f, 10.0f }, .Direction = { 1.0f, 0.0f, 0.0f } };
    CHECK_FALSE(IntersectPlaneZ(sideways, 0.0f, false).has_value());
}

TEST_CASE("Cameras saved before 3D stay orthographic", "[scene][camera][serializer]")
{
    const nlohmann::json data = {
        { "entities", nlohmann::json::array({ {
            { "uuid", 9 },
            { "camera", { { "orthographicSize", 4.0f }, { "near", -2.0f }, { "far", 2.0f } } }
        } }) }
    };

    Scene scene;
    SceneSerializer::Deserialize(scene, data);

    const Entity entity = scene.FindEntityByUUID(UUID(9));
    REQUIRE(entity.IsValid());

    const auto& camera = entity.GetComponent<CameraComponent>();
    CHECK(camera.Projection == CameraProjection::Orthographic);
    CHECK(camera.OrthographicSize == 4.0f);
    CHECK(camera.OrthographicNear == -2.0f);
    CHECK(camera.OrthographicFar == 2.0f);
}

TEST_CASE("Perspective settings survive the round trip through JSON", "[scene][camera][serializer]")
{
    Scene scene;
    const Entity entity = scene.CreateEntity("Camera");

    auto& camera = entity.AddComponent<CameraComponent>();
    camera.Projection = CameraProjection::Perspective;
    camera.FieldOfView = 75.0f;
    camera.PerspectiveNear = 0.3f;
    camera.PerspectiveFar = 250.0f;

    Scene loaded;
    SceneSerializer::Deserialize(loaded, SceneSerializer::Serialize(scene));

    const Entity copy = loaded.FindEntityByUUID(entity.GetUUID());
    REQUIRE(copy.IsValid());

    const auto& read = copy.GetComponent<CameraComponent>();
    CHECK(read.Projection == CameraProjection::Perspective);
    CHECK(read.FieldOfView == 75.0f);
    CHECK(read.PerspectiveNear == 0.3f);
    CHECK(read.PerspectiveFar == 250.0f);
}

TEST_CASE("Tonemapping settings survive the round trip through JSON", "[scene][camera][serializer]")
{
    Scene scene;
    const Entity entity = scene.CreateEntity("Camera");

    auto& camera = entity.AddComponent<CameraComponent>();
    camera.Tonemap.Mode = Tonemapper::None;
    camera.Tonemap.Exposure = 1.5f;

    Scene loaded;
    SceneSerializer::Deserialize(loaded, SceneSerializer::Serialize(scene));

    const Entity copy = loaded.FindEntityByUUID(entity.GetUUID());
    REQUIRE(copy.IsValid());

    const auto& read = copy.GetComponent<CameraComponent>();
    CHECK(read.Tonemap.Mode == Tonemapper::None);
    CHECK(read.Tonemap.Exposure == 1.5f);
}

TEST_CASE("Cameras saved before HDR use ACES at zero exposure", "[scene][camera][serializer]")
{
    const nlohmann::json data = {
        { "entities", nlohmann::json::array({ {
            { "uuid", 11 },
            { "camera", { { "orthographicSize", 4.0f } } }
        } }) }
    };

    Scene scene;
    SceneSerializer::Deserialize(scene, data);

    const Entity entity = scene.FindEntityByUUID(UUID(11));
    REQUIRE(entity.IsValid());

    const auto& camera = entity.GetComponent<CameraComponent>();
    CHECK(camera.Tonemap.Mode == Tonemapper::ACES);
    CHECK(camera.Tonemap.Exposure == 0.0f);
}

TEST_CASE("The camera background survives the round trip through JSON", "[scene][camera][serializer]")
{
    Scene scene;
    const Entity entity = scene.CreateEntity("Camera");
    entity.AddComponent<CameraComponent>().Background = CameraBackground::Skybox;

    Scene loaded;
    SceneSerializer::Deserialize(loaded, SceneSerializer::Serialize(scene));
    CHECK(loaded.FindEntityByUUID(entity.GetUUID()).GetComponent<CameraComponent>().Background ==
          CameraBackground::Skybox);
}

TEST_CASE("The camera anti-aliasing mode survives the round trip", "[scene][camera][serializer]")
{
    Scene scene;
    const Entity entity = scene.CreateEntity("Camera");
    entity.AddComponent<CameraComponent>().Tonemap.AntiAliasing = AntiAliasingMode::None;

    Scene loaded;
    SceneSerializer::Deserialize(loaded, SceneSerializer::Serialize(scene));
    CHECK(loaded.FindEntityByUUID(entity.GetUUID()).GetComponent<CameraComponent>().Tonemap.AntiAliasing ==
          AntiAliasingMode::None);
}

TEST_CASE("World points and viewport points are converted both ways", "[scene][camera]")
{
    CameraComponent settings;
    settings.OrthographicSize = 5.0f;

    SECTION("orthographic")
    {
        const SceneCamera camera = MakeSceneCamera(settings, At({ 3.0f, 4.0f, 0.0f }), Viewport.x / Viewport.y);
        const glm::vec3 top = WorldToViewportPoint(camera, { 3.0f, 9.0f, 0.0f }, Viewport);

        CheckNear(glm::vec2(top), { 100.0f, 0.0f });
        CHECK(top.z > 0.0f);
    }

    SECTION("perspective")
    {
        settings.Projection = CameraProjection::Perspective;
        const SceneCamera camera = MakeSceneCamera(settings, At({ 0.0f, 0.0f, 10.0f }), Viewport.x / Viewport.y);

        const glm::vec3 point = WorldToViewportPoint(camera, { 2.0f, -1.0f, 0.0f }, Viewport);
        CHECK_THAT(point.z, WithinAbs(10.0, 0.001));

        const glm::vec2 world = ViewportPointToWorld(camera, glm::vec2(point), Viewport);
        CHECK_THAT(world.x, WithinAbs(2.0, 0.001));
        CHECK_THAT(world.y, WithinAbs(-1.0, 0.001));

        CHECK(WorldToViewportPoint(camera, { 0.0f, 0.0f, 20.0f }, Viewport).z < 0.0f);
    }
}
