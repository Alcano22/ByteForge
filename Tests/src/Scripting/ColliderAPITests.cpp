#include "Scripting/ScriptTestHelpers.h"

#include <Engine/Scene/Components.h>
#include <Engine/Scene/Entity.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/ScenePhysics.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <glm/glm.hpp>

#include <cmath>

using namespace ByteForge;
using namespace ByteForge::Tests;
using Catch::Matchers::WithinAbs;

TEST_CASE("Changing a 3D collider from scripts rebuilds its body", "[scripting][physics3d]")
{
    Scene scene;
    const ScriptCallContext context{ &scene };

    const Entity floor = scene.CreateEntity("Floor");
    floor.AddComponent<Rigidbody3DComponent>();
    floor.AddComponent<BoxCollider3DComponent>().Size = { 10.0f, 1.0f, 10.0f };
    scene.GetPhysics().EnsureRuntimeBody(floor);

    const EntityRef ref{ floor.GetUUID() };
    const auto topOfFloor = [&]
    {
        REQUIRE(CallScriptAs<i32>(context, "Physics3D.QueryRaycast",
                                  { glm::vec3(0.0f, 10.0f, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f), 100.0f,
                                    i32{ -1 }, EntityRef{}, false }) == 1);
        return CallScriptAs<glm::vec3>(context, "Physics.GetHitPoint", { i32{ 0 } }).y;
    };

    CHECK_THAT(topOfFloor(), WithinAbs(0.5, 0.01));

    CallScript(context, "BoxCollider3D.SetSize", { ref, glm::vec3(10.0f, 4.0f, 10.0f) });
    CHECK_THAT(topOfFloor(), WithinAbs(2.0, 0.01));

    CallScript(context, "BoxCollider3D.SetSize", { ref, glm::vec3(0.0f) });
    CHECK(floor.GetComponent<BoxCollider3DComponent>().Size == glm::vec3(0.01f));

    CHECK_THROWS_AS(CallScript(context, "BoxCollider3D.SetCenter", { ref, glm::vec3(std::nanf("")) }), ScriptError);
}

TEST_CASE("Rigidbody 2D settings can change from scripts", "[scripting][physics2d]")
{
    Scene scene;
    const ScriptCallContext context{ &scene };

    const Entity crate = scene.CreateEntity("Crate");
    crate.AddComponent<Rigidbody2DComponent>();
    crate.AddComponent<BoxCollider2DComponent>();
    scene.GetPhysics().EnsureRuntimeBody(crate);

    const EntityRef ref{ crate.GetUUID() };
    const auto& rigidbody = crate.GetComponent<Rigidbody2DComponent>();

    CallScript(context, "Rigidbody2D.SetBodyType", { ref, i32{ 2 } });
    CHECK(rigidbody.Type == Rigidbody2DComponent::BodyType::Dynamic);
    CHECK(rigidbody.HasRuntimeBody());

    CallScript(context, "Rigidbody2D.SetLinearVelocity", { ref, glm::vec2(2.0f, 0.0f) });
    CallScript(context, "Rigidbody2D.SetGravityScale", { ref, 0.5f });
    CHECK_THAT(CallScriptAs<glm::vec2>(context, "Rigidbody2D.GetLinearVelocity", { ref }).x, WithinAbs(2.0, 1e-4));
    CHECK(rigidbody.GravityScale == 0.5f);

    CHECK_THROWS_AS(CallScript(context, "Rigidbody2D.SetGravityScale", { ref, std::nanf("") }), ScriptError);
}
