#include <Engine/Scene/Components.h>
#include <Engine/Scene/Entity.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/ScenePhysics.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

using namespace ByteForge;
using Catch::Matchers::WithinAbs;

namespace
{
    constexpr f32 FixedStep = ScenePhysics::FixedTimestep;
    constexpr f32 Speed = 6.0f;

    Entity CreateMover2D(Scene& scene)
    {
        const Entity entity = scene.CreateEntity("Mover");
        auto& rigidbody = entity.AddComponent<Rigidbody2DComponent>();
        rigidbody.Type = Rigidbody2DComponent::BodyType::Dynamic;
        rigidbody.GravityScale = 0.0f;
        entity.AddComponent<BoxCollider2DComponent>();

        scene.GetPhysics().EnsureBodiesCreated();
        entity.GetComponent<Rigidbody2DComponent>().SetLinearVelocity({ Speed, 0.0f });
        return entity;
    }

    Entity CreateMover3D(Scene& scene)
    {
        const Entity entity = scene.CreateEntity("Mover");
        auto& rigidbody = entity.AddComponent<Rigidbody3DComponent>();
        rigidbody.Type = Rigidbody3DComponent::BodyType::Dynamic;
        rigidbody.GravityScale = 0.0f;
        rigidbody.LinearDamping = 0.0f;
        entity.AddComponent<BoxCollider3DComponent>();

        scene.GetPhysics().EnsureBodiesCreated();
        entity.GetComponent<Rigidbody3DComponent>().SetLinearVelocity({ Speed, 0.0f, 0.0f });
        return entity;
    }

    void CheckSmoothMovement(Scene& scene, const Entity mover)
    {
        constexpr f32 FrameTime = 1.0f / 144.0f;
        constexpr i32 WarmupFrames = 10;

        f32 last = 0.0f;
        for (i32 i = 0; i < 300; ++i)
        {
            scene.GetPhysics().Step(FrameTime);

            const f32 x = mover.GetRenderTransform().Position.x;
            if (i > WarmupFrames)
                CHECK_THAT(x - last, WithinAbs(Speed * FrameTime, 0.001));
            last = x;
        }
    }
}

TEST_CASE("Bodies are drawn smoothly between physics steps", "[scene][physics][interpolation]")
{
    Scene scene;

    SECTION("2D") { CheckSmoothMovement(scene, CreateMover2D(scene)); }
    SECTION("3D") { CheckSmoothMovement(scene, CreateMover3D(scene)); }
}

TEST_CASE("Interpolation leaves the simulated transform alone", "[scene][physics][interpolation]")
{
    Scene scene;
    const Entity mover = CreateMover2D(scene);
    const Entity child = scene.CreateEntity("Child");
    child.SetParent(mover, false);

    scene.GetPhysics().Step(FixedStep * 1.5f);

    CHECK_THAT(mover.GetWorldTransform().Position.x, WithinAbs(Speed * FixedStep, 0.001));
    CHECK_THAT(mover.GetRenderTransform().Position.x, WithinAbs(Speed * FixedStep * 0.5f, 0.001));
    CHECK_THAT(child.GetRenderTransform().Position.x, WithinAbs(Speed * FixedStep * 0.5f, 0.001));

    scene.GetPhysics().GetInterpolation() = {};
    CHECK(mover.GetRenderTransform() == mover.GetWorldTransform());
}

TEST_CASE("A teleport is not smeared across the screen", "[scene][physics][interpolation]")
{
    Scene scene;
    const Entity mover = CreateMover2D(scene);
    scene.GetPhysics().Step(FixedStep * 1.5f);

    TransformComponent world = mover.GetWorldTransform();
    world.Position.x = 500.0f;
    mover.SetWorldTransform(world);
    scene.GetPhysics().SyncRuntimeBodies(mover);
    CHECK(mover.GetRenderTransform().Position.x == 500.0f);

    scene.GetPhysics().Step(FixedStep);
    CHECK(mover.GetRenderTransform().Position.x >= 500.0f);
}

TEST_CASE("Turning a body by hand keeps its movement smooth", "[scene][physics][interpolation]")
{
    Scene scene;
    const Entity mover = CreateMover2D(scene);
    scene.GetPhysics().Step(FixedStep * 1.5f);
    const f32 before = mover.GetRenderTransform().Position.x;

    TransformComponent world = mover.GetWorldTransform();
    world.SetRotation2D(1.0f);
    mover.SetWorldTransform(world);
    scene.GetPhysics().SyncRuntimeBodies(mover);

    CHECK_THAT(mover.GetRenderTransform().Position.x, WithinAbs(before, 0.0001));
    CHECK_THAT(mover.GetRenderTransform().GetRotation2D(), WithinAbs(1.0, 0.001));
}

TEST_CASE("Kinematic bodies moved in a fixed step are drawn smoothly", "[scene][physics][interpolation]")
{
    Scene scene;
    const Entity platform = scene.CreateEntity("Platform");
    platform.AddComponent<Rigidbody3DComponent>().Type = Rigidbody3DComponent::BodyType::Kinematic;
    platform.AddComponent<BoxCollider3DComponent>();
    scene.GetPhysics().EnsureBodiesCreated();

    scene.GetPhysics().Step(FixedStep * 1.5f, [&platform](f32)
    {
        platform.GetComponent<TransformComponent>().Position.x += 1.0f;
    });

    CHECK_THAT(platform.GetWorldTransform().Position.x, WithinAbs(1.0, 0.001));
    CHECK_THAT(platform.GetRenderTransform().Position.x, WithinAbs(0.5, 0.001));
}
