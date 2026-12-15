#include "Scripting/ScriptTestHelpers.h"

#include <Engine/Scene/Components.h>
#include <Engine/Scene/Entity.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/ScenePhysics.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <glm/glm.hpp>

using namespace ByteForge;
using namespace ByteForge::Tests;
using Catch::Matchers::WithinAbs;

namespace
{
    EntityRef ToEntityRef(const Entity entity) { return EntityRef{ entity.GetUUID() }; }

    struct BallScene
    {
        Scene World;
        Entity Floor = World.CreateEntity("Floor");
        Entity Ball = World.CreateEntity("Ball");

        BallScene()
        {
            Floor.AddComponent<Rigidbody3DComponent>();
            Floor.AddComponent<BoxCollider3DComponent>().Size = { 10.0f, 1.0f, 10.0f };

            Ball.GetComponent<TransformComponent>().Position = { 0.0f, 3.0f, 0.0f };
            Ball.AddComponent<Rigidbody3DComponent>().Type = Rigidbody3DComponent::BodyType::Dynamic;
            Ball.AddComponent<SphereCollider3DComponent>();

            World.GetPhysics().EnsureRuntimeBody(Floor);
            World.GetPhysics().EnsureRuntimeBody(Ball);
        }

        [[nodiscard]] ScriptCallContext Context() { return ScriptCallContext{ &World }; }
    };
}

TEST_CASE("Rigidbody 3D can be driven from scripts", "[scripting][physics3d]")
{
    BallScene scene;
    const ScriptCallContext context = scene.Context();
    const EntityRef ball = ToEntityRef(scene.Ball);

    CHECK(CallScriptAs<bool>(context, "Rigidbody3D.Exists", { ball }));

    CallScript(context, "Rigidbody3D.SetLinearVelocity", { ball, glm::vec3(2.0f, 0.0f, 0.0f) });
    CHECK_THAT(CallScriptAs<glm::vec3>(context, "Rigidbody3D.GetLinearVelocity", { ball }).x, WithinAbs(2.0, 1e-4));

    CallScript(context, "Rigidbody3D.SetBodyType", { ball, i32{ 1 } });
    const auto& rigidbody = scene.Ball.GetComponent<Rigidbody3DComponent>();
    CHECK(rigidbody.Type == Rigidbody3DComponent::BodyType::Kinematic);
    CHECK(rigidbody.HasRuntimeBody());
    CHECK_THROWS_AS(CallScript(context, "Rigidbody3D.ApplyImpulse", { ball, glm::vec3(1.0f) }), ScriptError);

    CallScript(context, "Rigidbody3D.MovePosition", { ball, glm::vec3(0.0f, 5.0f, 0.0f) });
    CHECK_THAT(scene.Ball.GetWorldTransform().Position.y, WithinAbs(5.0, 1e-4));

    CHECK_THROWS_AS(CallScript(context, "Rigidbody3D.SetLayer", { ball, i32{ 32 } }), ScriptError);
}

TEST_CASE("3D queries fill the hit buffer for C#", "[scripting][physics3d]")
{
    BallScene scene;
    const ScriptCallContext context = scene.Context();
    const glm::vec3 above(0.0f, 10.0f, 0.0f);
    const glm::vec3 down(0.0f, -1.0f, 0.0f);

    REQUIRE(CallScriptAs<i32>(context, "Physics3D.QueryRaycast",
                              { above, down, 100.0f, i32{ -1 }, EntityRef{}, false }) == 1);
    CHECK(CallScriptAs<EntityRef>(context, "Physics.GetHitEntity", { i32{ 0 } }).Id == scene.Ball.GetUUID());
    CHECK_THAT(CallScriptAs<glm::vec3>(context, "Physics.GetHitPoint", { i32{ 0 } }).y, WithinAbs(3.5, 0.01));

    REQUIRE(CallScriptAs<i32>(context, "Physics3D.QueryRaycast",
                              { above, down, 100.0f, i32{ -1 }, ToEntityRef(scene.Ball), false }) == 1);
    CHECK(CallScriptAs<EntityRef>(context, "Physics.GetHitEntity", { i32{ 0 } }).Id == scene.Floor.GetUUID());
    CHECK_THAT(CallScriptAs<f32>(context, "Physics.GetHitDistance", { i32{ 0 } }), WithinAbs(9.5, 0.01));

    CHECK(CallScriptAs<i32>(context, "Physics3D.QueryRaycastAll",
                            { above, down, 100.0f, i32{ -1 }, EntityRef{}, false }) == 2);

    REQUIRE(CallScriptAs<i32>(context, "Physics3D.QueryOverlap",
                              { i32{ 0 }, glm::vec3(0.2f, 0.0f, 0.0f), glm::vec4(0.0f, 0.0f, 0.0f, 1.0f),
                                glm::vec3(3.0f, 0.5f, 0.0f), i32{ -1 }, EntityRef{}, false }) == 1);
    CHECK(CallScriptAs<EntityRef>(context, "Physics.GetHitBody", { i32{ 0 } }).Id == scene.Floor.GetUUID());

    CHECK_THROWS_AS(CallScript(context, "Physics.GetHitEntity", { i32{ 5 } }), ScriptError);
}

TEST_CASE("Transform rotation crosses the script API as a quaternion", "[scripting]")
{
    Scene scene;
    const Entity entity = scene.CreateEntity("Turned");
    const ScriptCallContext context{ &scene };

    CallScript(context, "Transform.SetEulerAngles", { ToEntityRef(entity), glm::vec3(0.0f, 90.0f, 0.0f) });

    const glm::vec4 rotation = CallScriptAs<glm::vec4>(context, "Transform.GetRotation3D", { ToEntityRef(entity) });
    CHECK_THAT(rotation.y, WithinAbs(0.7071, 1e-3));
    CHECK_THAT(rotation.w, WithinAbs(0.7071, 1e-3));

    CHECK_THAT(CallScriptAs<glm::vec3>(context, "Transform.GetForward", { ToEntityRef(entity) }).x, WithinAbs(-1.0, 1e-4));

    CHECK_THROWS_AS(CallScript(context, "Transform.SetRotation3D", { ToEntityRef(entity), glm::vec4(0.0f) }), ScriptError);
}

TEST_CASE("Hidden script functions stay out of the graph palette", "[scripting]")
{
    const ScriptFunction* query = ScriptAPI::Get().Find("Physics3D.QueryRaycast");
    REQUIRE(query != nullptr);
    CHECK(query->Hidden);
    CHECK_FALSE(ScriptAPI::Get().Find("Physics3D.Raycast")->Hidden);
}
