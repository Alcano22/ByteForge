#include "TestUtilities.h"

#include <Engine/Scene/Components.h>
#include <Engine/Scene/Entity.h>
#include <Engine/Scene/Scene.h>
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
    constexpr f64 Tolerance = 1e-5;

    void CheckNear(const glm::vec3& actual, const glm::vec3& expected)
    {
        CHECK_THAT(actual.x, WithinAbs(expected.x, Tolerance));
        CHECK_THAT(actual.y, WithinAbs(expected.y, Tolerance));
        CHECK_THAT(actual.z, WithinAbs(expected.z, Tolerance));
    }

    void CheckNear(const glm::quat& actual, const glm::quat& expected)
    {
        CHECK_THAT(std::abs(glm::dot(actual, expected)), WithinAbs(1.0, Tolerance));
    }
}

TEST_CASE("A 2D angle survives the trip through the quaternion", "[scene][transform]")
{
    TransformComponent transform;

    for (const f32 angle : { 0.0f, 0.5f, -2.5f, 3.0f })
    {
        transform.SetRotation2D(angle);
        CHECK_THAT(transform.GetRotation2D(), WithinAbs(angle, Tolerance));
    }
}

TEST_CASE("Scenes saved before 3D still load", "[scene][transform][serializer]")
{
    const nlohmann::json data = {
        { "entities", nlohmann::json::array({ {
            { "uuid", 7 },
            { "tag", "Old" },
            { "transform", {
                { "position", { 1.0f, 2.0f, 0.5f } },
                { "rotation", 0.5f },
                { "scale",    { 2.0f, 3.0f } }
            } }
        } }) }
    };

    Scene scene;
    SceneSerializer::Deserialize(scene, data);

    const Entity entity = scene.FindEntityByUUID(UUID(7));
    REQUIRE(entity.IsValid());

    const auto& transform = entity.GetComponent<TransformComponent>();
    CHECK(transform.Position == glm::vec3(1.0f, 2.0f, 0.5f));
    CHECK_THAT(transform.GetRotation2D(), WithinAbs(0.5, Tolerance));
    CHECK(transform.Scale == glm::vec3(2.0f, 3.0f, 1.0f));
}

TEST_CASE("A 3D rotation survives the round trip through JSON", "[scene][transform][serializer]")
{
    Scene scene;
    const Entity entity = scene.CreateEntity("Tilted");

    auto& transform = entity.GetComponent<TransformComponent>();
    transform.Rotation = glm::angleAxis(0.7f, glm::normalize(glm::vec3(1.0f, 2.0f, 3.0f)));
    transform.Scale = { 1.0f, 2.0f, 3.0f };

    Scene loaded;
    SceneSerializer::Deserialize(loaded, SceneSerializer::Serialize(scene));

    const Entity copy = loaded.FindEntityByUUID(entity.GetUUID());
    REQUIRE(copy.IsValid());
    CHECK(copy.GetComponent<TransformComponent>() == transform);
}

TEST_CASE("Children follow a parent turned around Y", "[scene][transform][hierarchy]")
{
    Scene scene;
    const Entity parent = scene.CreateEntity("Parent");
    const Entity child = scene.CreateEntity("Child");

    auto& parentTransform = parent.GetComponent<TransformComponent>();
    parentTransform.Position = { 0.0f, 0.0f, 5.0f };
    parentTransform.Rotation = glm::angleAxis(glm::half_pi<f32>(), glm::vec3(0.0f, 1.0f, 0.0f));

    child.GetComponent<TransformComponent>().Position = { 1.0f, 0.0f, 0.0f };
    child.SetParent(parent, false);

    CheckNear(child.GetWorldTransform().Position, { 0.0f, 0.0f, 4.0f });
}

TEST_CASE("Reparenting keeps a 3D world transform", "[scene][transform][hierarchy]")
{
    Scene scene;
    const Entity parent = scene.CreateEntity("Parent");
    const Entity child = scene.CreateEntity("Child");

    auto& parentTransform = parent.GetComponent<TransformComponent>();
    parentTransform.Position = { 3.0f, 1.0f, -2.0f };
    parentTransform.Rotation = glm::angleAxis(0.8f, glm::normalize(glm::vec3(1.0f, 1.0f, 0.0f)));
    parentTransform.Scale = glm::vec3(2.0f);

    auto& childTransform = child.GetComponent<TransformComponent>();
    childTransform.Position = { 1.0f, 4.0f, 2.0f };
    childTransform.Rotation = glm::angleAxis(0.3f, glm::vec3(1.0f, 0.0f, 0.0f));

    const TransformComponent before = child.GetWorldTransform();
    child.SetParent(parent);
    const TransformComponent after = child.GetWorldTransform();

    CheckNear(after.Position, before.Position);
    CheckNear(after.Rotation, before.Rotation);
    CheckNear(after.Scale, before.Scale);
}
