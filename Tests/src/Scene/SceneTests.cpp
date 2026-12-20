#include "TestUtilities.h"

#include <Engine/Core/Error.h>
#include <Engine/Core/Utf8.h>
#include <Engine/Scene/Components.h>
#include <Engine/Scene/Entity.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/SceneSerializer.h>
#include <Engine/Scene/ScenePhysics.h>
#include <Engine/Scene/Physics3DWorld.h>
#include <Engine/Scene/RaycastHit3D.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <glm/glm.hpp>
#include <nlohmann/json.hpp>

#include <string>
#include <vector>

using namespace ByteForge;

namespace
{
    constexpr glm::vec4 Red{ 1.0f, 0.0f, 0.0f, 1.0f };

    struct SampleScene
    {
        Scene World;
        Entity Player = World.CreateEntity("Player");
        Entity Sword = World.CreateEntity("Sword");
        Entity Shield = World.CreateEntity("Shield");

        SampleScene()
        {
            auto& transform = Player.GetComponent<TransformComponent>();
            transform.Position = { 1.0f, 2.0f, 0.5f };
            transform.SetRotation2D(0.5f);
            transform.Scale = { 2.0f, 2.0f, 1.0f };

            auto& sprite = Player.AddComponent<SpriteRendererComponent>();
            sprite.Color = Red;
            sprite.SortingLayer = 3;

            Sword.SetParent(Player, false);
            Shield.SetParent(Player, false);
        }
    };

    std::vector<std::string> ChildTags(const Entity entity)
    {
        std::vector<std::string> tags;
        for (const Entity child : entity.GetChildren())
            tags.push_back(child.GetTag());
        return tags;
    }
}

TEST_CASE("A scene survives the round trip through JSON", "[scene][serializer]")
{
    SampleScene sample;
    const nlohmann::json data = SceneSerializer::Serialize(sample.World);

    Scene loaded;
    SceneSerializer::Deserialize(loaded, data);

    const Entity player = loaded.FindEntityByUUID(sample.Player.GetUUID());
    REQUIRE(player.IsValid());
    CHECK(player.GetTag() == "Player");
    CHECK(player.GetComponent<TransformComponent>() == sample.Player.GetComponent<TransformComponent>());

    REQUIRE(player.HasComponent<SpriteRendererComponent>());
    CHECK(player.GetComponent<SpriteRendererComponent>().Color == Red);
    CHECK(player.GetComponent<SpriteRendererComponent>().SortingLayer == 3);

    CHECK(loaded.GetRootEntities().size() == 1);
    CHECK(ChildTags(player) == std::vector<std::string>{ "Sword", "Shield" });
    CHECK(loaded.FindEntityByUUID(sample.Sword.GetUUID()).GetParent() == player);
}

TEST_CASE("Deserializing replaces what was in the scene", "[scene][serializer]")
{
    SampleScene sample;
    const nlohmann::json data = SceneSerializer::Serialize(sample.World);

    Scene target;
    const UUID old = target.CreateEntity("Old").GetUUID();

    SceneSerializer::Deserialize(target, data);

    CHECK_FALSE(target.FindEntityByUUID(old).IsValid());
    CHECK(target.FindEntityByUUID(sample.Player.GetUUID()).IsValid());
}

TEST_CASE("A scene survives the round trip through a file", "[scene][serializer]")
{
    const Tests::TemporaryDirectory directory;
    const fs::path file = directory / PathFromUtf8(Tests::Text(u8"Level \u00DCberwelt.scene"));

    Scene original;
    const Entity hero = original.CreateEntity(Tests::Text(u8"H\u00E9ros \u6F22"));
    SceneSerializer::SerializeToFile(original, file);

    Scene loaded;
    REQUIRE(SceneSerializer::DeserializeFromFile(loaded, file));
    CHECK(loaded.FindEntityByUUID(hero.GetUUID()).GetTag() == hero.GetTag());
}

TEST_CASE("Loading a missing scene file fails", "[scene][serializer]")
{
    const Tests::TemporaryDirectory directory;

    Scene scene;
    CHECK_FALSE(SceneSerializer::DeserializeFromFile(scene, directory / "missing.scene"));
}

TEST_CASE("A child's world transform includes its parent's", "[scene][hierarchy]")
{
    Scene scene;
    const Entity parent = scene.CreateEntity("Parent");
    const Entity child = scene.CreateEntity("Child");

    auto& parentTransform = parent.GetComponent<TransformComponent>();
    parentTransform.Position = { 10.0f, 0.0f, 0.0f };
    parentTransform.Scale = { 2.0f, 2.0f, 1.0f };

    child.GetComponent<TransformComponent>().Position = { 1.0f, 0.0f, 0.0f };
    child.SetParent(parent, false);

    const TransformComponent world = child.GetWorldTransform();
    CHECK(world.Position.x == 12.0f);
    CHECK(world.Position.y == 0.0f);
    CHECK(world.Scale == glm::vec3(2.0f, 2.0f, 1.0f));
}

TEST_CASE("Reparenting keeps the world transform by default", "[scene][hierarchy]")
{
    Scene scene;
    const Entity parent = scene.CreateEntity("Parent");
    const Entity child = scene.CreateEntity("Child");

    parent.GetComponent<TransformComponent>().Position = { 10.0f, 0.0f, 0.0f };
    child.GetComponent<TransformComponent>().Position = { 4.0f, 0.0f, 0.0f };

    child.SetParent(parent);

    CHECK(child.GetWorldTransform().Position.x == 4.0f);
    CHECK(child.GetComponent<TransformComponent>().Position.x == -6.0f);
}

TEST_CASE("Copying a subtree gives every entity a new UUID", "[scene][hierarchy]")
{
    SampleScene sample;

    const Entity copy = sample.World.CopySubtree(sample.Player);

    CHECK(copy.GetUUID() != sample.Player.GetUUID());
    CHECK(copy.GetTag() == "Player");
    CHECK(ChildTags(copy) == std::vector<std::string>{ "Sword", "Shield" });

    for (const Entity child : copy.GetChildren())
    {
        CHECK(child.GetUUID() != sample.Sword.GetUUID());
        CHECK(child.GetUUID() != sample.Shield.GetUUID());
    }
}

TEST_CASE("An entity cannot become its own ancestor", "[scene][hierarchy]")
{
    SampleScene sample;

    CHECK_THROWS_AS(sample.Player.SetParent(sample.Sword), LogicError);
    CHECK_THROWS_AS(sample.Player.SetParent(sample.Player), LogicError);
}

TEST_CASE("Two entities cannot share a UUID", "[scene]")
{
    Scene scene;
    const Entity first = scene.CreateEntity("First");

    CHECK_THROWS_AS(scene.CreateEntityWithUUID(first.GetUUID(), "Second"), Error);
}

TEST_CASE("Ambient occlusion settings are clamped when read", "[scene][environment][serializer]")
{
    const nlohmann::json data = {
        { "version", 1 },
        { "entities", nlohmann::json::array() },
        { "environment", { { "ambientOcclusion", { { "radius", 100.0 }, { "intensity", -3.0 } } } } }
    };

    Scene scene;
    SceneSerializer::Deserialize(scene, data);

    const AmbientOcclusionSettings& occlusion = scene.GetEnvironment().AmbientOcclusion;
    CHECK(occlusion.Radius == MaxAmbientOcclusionRadius);
    CHECK(occlusion.Intensity == 0.0f);
    CHECK(occlusion.Enabled);
}

TEST_CASE("3D physics components survive the round trip", "[scene][physics3d][serializer]")
{
    Scene scene;
    const Entity entity = scene.CreateEntity("Body");

    auto& rigidbody = entity.AddComponent<Rigidbody3DComponent>();
    rigidbody.Type = Rigidbody3DComponent::BodyType::Dynamic;
    rigidbody.Mass = 2.5f;
    rigidbody.LockRotation = glm::bvec3(true, false, true);
    rigidbody.Layer = 3;

    auto& capsule = entity.AddComponent<CapsuleCollider3DComponent>();
    capsule.Radius = 0.25f;
    capsule.Height = 1.5f;
    capsule.Axis = ColliderAxis::Z;

    Scene loaded;
    SceneSerializer::Deserialize(loaded, SceneSerializer::Serialize(scene));
    const Entity read = loaded.FindEntityByUUID(entity.GetUUID());

    const auto& body = read.GetComponent<Rigidbody3DComponent>();
    CHECK(body.Type == Rigidbody3DComponent::BodyType::Dynamic);
    CHECK(body.Mass == 2.5f);
    CHECK(body.LockRotation == glm::bvec3(true, false, true));
    CHECK(body.Layer == 3);

    const auto& shape = read.GetComponent<CapsuleCollider3DComponent>();
    CHECK(shape.Radius == 0.25f);
    CHECK(shape.Height == 1.5f);
    CHECK(shape.Axis == ColliderAxis::Z);
}

TEST_CASE("A dynamic sphere falls and comes to rest on a static box", "[scene][physics3d]")
{
    Scene scene;

    const Entity floor = scene.CreateEntity("Floor");
    floor.AddComponent<Rigidbody3DComponent>();
    floor.AddComponent<BoxCollider3DComponent>().Size = { 10.0f, 1.0f, 10.0f };

    const Entity ball = scene.CreateEntity("Ball");
    ball.GetComponent<TransformComponent>().Position = { 0.0f, 3.0f, 0.0f };
    ball.AddComponent<Rigidbody3DComponent>().Type = Rigidbody3DComponent::BodyType::Dynamic;
    ball.AddComponent<SphereCollider3DComponent>();

    Physics3DWorld world;
    world.EnsureBodiesCreated(scene);
    for (i32 i = 0; i < 180; ++i)
        world.Step(ScenePhysics::FixedTimestep, scene);

    CHECK_THAT(ball.GetWorldTransform().Position.y, Catch::Matchers::WithinAbs(1.0, 0.05));
}

TEST_CASE("Colliders on children become part of their parent's body", "[scene][physics3d]")
{
    Scene scene;

    const Entity floor = scene.CreateEntity("Floor");
    floor.AddComponent<Rigidbody3DComponent>();
    floor.AddComponent<BoxCollider3DComponent>().Size = { 10.0f, 1.0f, 10.0f };

    const Entity body = scene.CreateEntity("Body");
    body.GetComponent<TransformComponent>().Position = { 0.0f, 3.0f, 0.0f };
    body.AddComponent<Rigidbody3DComponent>().Type = Rigidbody3DComponent::BodyType::Dynamic;

    const Entity shape = scene.CreateEntity("Shape");
    shape.SetParent(body, false);
    shape.AddComponent<SphereCollider3DComponent>();

    Physics3DWorld world;
    world.EnsureBodiesCreated(scene);
    REQUIRE(body.GetComponent<Rigidbody3DComponent>().HasRuntimeBody());

    for (i32 i = 0; i < 180; ++i)
        world.Step(ScenePhysics::FixedTimestep, scene);

    CHECK_THAT(body.GetWorldTransform().Position.y, Catch::Matchers::WithinAbs(1.0, 0.05));
    CHECK_THAT(shape.GetWorldTransform().Position.y, Catch::Matchers::WithinAbs(1.0, 0.05));
}

TEST_CASE("3D collider materials and meshes survive the round trip", "[scene][physics3d][serializer]")
{
    Scene scene;
    const Entity entity = scene.CreateEntity("Rock");
    entity.AddComponent<ConvexHullCollider3DComponent>().Mesh = UUID(4242);

    Scene loaded;
    SceneSerializer::Deserialize(loaded, SceneSerializer::Serialize(scene));

    const Entity read = loaded.FindEntityByUUID(entity.GetUUID());
    CHECK(read.GetComponent<ConvexHullCollider3DComponent>().Mesh == UUID(4242));
    CHECK_FALSE(read.GetComponent<ConvexHullCollider3DComponent>().Material);
}

TEST_CASE("3D sensors overlap without blocking and follow their body", "[scene][physics3d]")
{
    Scene scene;

    const Entity floor = scene.CreateEntity("Floor");
    floor.AddComponent<Rigidbody3DComponent>();
    floor.AddComponent<BoxCollider3DComponent>().Size = { 10.0f, 1.0f, 10.0f };

    const Entity zone = scene.CreateEntity("Zone");
    zone.GetComponent<TransformComponent>().Position = { 0.0f, 3.0f, 0.0f };
    zone.AddComponent<Rigidbody3DComponent>();
    auto& zoneBox = zone.AddComponent<BoxCollider3DComponent>();
    zoneBox.Size = glm::vec3(4.0f);
    zoneBox.IsSensor = true;

    const Entity ball = scene.CreateEntity("Ball");
    ball.GetComponent<TransformComponent>().Position = { 0.0f, 6.0f, 0.0f };
    ball.AddComponent<Rigidbody3DComponent>().Type = Rigidbody3DComponent::BodyType::Dynamic;
    ball.AddComponent<SphereCollider3DComponent>();

    const Entity reach = scene.CreateEntity("Reach");
    reach.SetParent(ball, false);
    auto& reachSphere = reach.AddComponent<SphereCollider3DComponent>();
    reachSphere.Radius = 2.0f;
    reachSphere.IsSensor = true;

    Physics3DWorld world;
    world.EnsureBodiesCreated(scene);

    for (i32 i = 0; i < 240; ++i)
        world.Step(ScenePhysics::FixedTimestep, scene);

    CHECK_THAT(ball.GetWorldTransform().Position.y, Catch::Matchers::WithinAbs(1.0, 0.05));

    const glm::quat identity(1.0f, 0.0f, 0.0f, 0.0f);
    CHECK(world.Overlap(SphereQuery3D{ 0.1f }, { 0.0f, 4.5f, 0.0f }, identity, scene).empty());

    const std::vector<Entity> inZone =
        world.Overlap(SphereQuery3D{ 0.1f }, { 0.0f, 4.5f, 0.0f }, identity, scene, { .HitTriggers = true });
    REQUIRE(inZone.size() == 1);
    CHECK(inZone.front() == zone);

    const std::vector<Entity> inReach =
        world.Overlap(SphereQuery3D{ 0.1f }, { 1.5f, 0.8f, 0.0f }, identity, scene, { .HitTriggers = true });
    REQUIRE(inReach.size() == 1);
    CHECK(inReach.front() == reach);
}

TEST_CASE("3D raycasts and shape casts find the nearest collider", "[scene][physics3d]")
{
    Scene scene;

    const Entity nearBox = scene.CreateEntity("Near");
    nearBox.GetComponent<TransformComponent>().Position = { 0.0f, 0.0f, -5.0f };
    nearBox.AddComponent<Rigidbody3DComponent>();
    nearBox.AddComponent<BoxCollider3DComponent>();

    const Entity farBox = scene.CreateEntity("Far");
    farBox.GetComponent<TransformComponent>().Position = { 0.0f, 0.0f, -10.0f };
    farBox.AddComponent<Rigidbody3DComponent>().Layer = 3;
    farBox.AddComponent<BoxCollider3DComponent>();

    Physics3DWorld world;
    world.EnsureBodiesCreated(scene);

    const glm::vec3 forward{ 0.0f, 0.0f, -1.0f };
    const RaycastHit3D hit = world.Raycast(glm::vec3(0.0f), forward, 100.0f, scene);
    REQUIRE(hit);
    CHECK(hit.HitEntity == nearBox);
    CHECK(hit.Body == nearBox);
    CHECK_THAT(hit.Distance, Catch::Matchers::WithinAbs(4.5, 0.01));
    CHECK_THAT(hit.Normal.z, Catch::Matchers::WithinAbs(1.0, 0.01));

    const std::vector<RaycastHit3D> all = world.RaycastAll(glm::vec3(0.0f), forward, 100.0f, scene);
    REQUIRE(all.size() == 2);
    CHECK(all[0].HitEntity == nearBox);
    CHECK(all[1].HitEntity == farBox);

    CHECK(world.Raycast({ 0.0f, 0.0f, -5.0f }, forward, 100.0f, scene).HitEntity == farBox);

    CHECK(world.Raycast(glm::vec3(0.0f), forward, 100.0f, scene, { .Ignore = nearBox.GetUUID() }).HitEntity == farBox);
    CHECK_FALSE(world.Raycast(glm::vec3(0.0f), forward, 100.0f, scene,
                              { .LayerMask = ~PhysicsLayers::ToBit(3), .Ignore = nearBox.GetUUID() }));

    const RaycastHit3D cast = world.ShapeCast(SphereQuery3D{ 0.5f }, glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
                                              forward, 100.0f, scene);
    REQUIRE(cast);
    CHECK(cast.HitEntity == nearBox);
    CHECK_THAT(cast.Distance, Catch::Matchers::WithinAbs(4.0, 0.01));
}

TEST_CASE("Character controller 3D stands on the floor and stops at walls", "[scene][physics3d]")
{
    Scene scene;

    const Entity floor = scene.CreateEntity("Floor");
    floor.AddComponent<Rigidbody3DComponent>();
    floor.AddComponent<BoxCollider3DComponent>().Size = { 20.0f, 1.0f, 20.0f };

    const Entity wall = scene.CreateEntity("Wall");
    wall.GetComponent<TransformComponent>().Position = { 3.0f, 2.0f, 0.0f };
    wall.AddComponent<Rigidbody3DComponent>();
    wall.AddComponent<BoxCollider3DComponent>().Size = { 1.0f, 4.0f, 20.0f };

    const Entity player = scene.CreateEntity("Player");
    player.GetComponent<TransformComponent>().Position = { 0.0f, 3.0f, 0.0f };
    player.AddComponent<CharacterController3DComponent>();

    scene.GetPhysics().EnsureRuntimeBody(floor);
    scene.GetPhysics().EnsureRuntimeBody(wall);

    constexpr f32 dt = ScenePhysics::FixedTimestep;
    f32 fall = 0.0f;
    const auto step = [&](const glm::vec3& walk)
    {
        fall -= 9.81f * dt;
        scene.GetPhysics().MoveCharacter3D(player, glm::vec3(walk.x, fall, walk.z) * dt);
        if (player.GetComponent<CharacterController3DComponent>().IsGrounded())
            fall = 0.0f;
    };

    for (i32 i = 0; i < 120; ++i)
        step(glm::vec3(0.0f));

    const auto& controller = player.GetComponent<CharacterController3DComponent>();
    REQUIRE(controller.HasRuntimeCharacter());
    CHECK(controller.IsGrounded());
    CHECK((controller.GetCollisionFlags() & CollisionFlags3D::Below) != 0);
    CHECK_THAT(player.GetWorldTransform().Position.y, Catch::Matchers::WithinAbs(1.5, 0.05));

    for (i32 i = 0; i < 120; ++i)
        step({ 4.0f, 0.0f, 0.0f });

    CHECK_THAT(player.GetWorldTransform().Position.x, Catch::Matchers::WithinAbs(2.0, 0.05));
    CHECK((controller.GetCollisionFlags() & CollisionFlags3D::Sides) != 0);
}

TEST_CASE("An inactive parent deactivates its children", "[scene][active]")
{
    SampleScene sample;
    CHECK(sample.Sword.IsActiveInHierarchy());

    sample.Player.SetActive(false);

    CHECK_FALSE(sample.Player.IsActiveSelf());
    CHECK(sample.Sword.IsActiveSelf());
    CHECK_FALSE(sample.Sword.IsActiveInHierarchy());

    sample.Sword.SetParent({});
    CHECK(sample.Sword.IsActiveInHierarchy());
}

TEST_CASE("Reactivating a parent keeps children that are off themselves", "[scene][active]")
{
    SampleScene sample;
    sample.Sword.SetActive(false);
    sample.Player.SetActive(false);
    sample.Player.SetActive(true);

    CHECK_FALSE(sample.Sword.IsActiveInHierarchy());
    CHECK(sample.Shield.IsActiveInHierarchy());
}

TEST_CASE("The active state survives copying and the round trip through JSON", "[scene][active][serializer]")
{
    SampleScene sample;
    sample.Player.SetActive(false);

    CHECK_FALSE(sample.World.CopySubtree(sample.Player).IsActiveSelf());
    CHECK_FALSE(SceneSerializer::SerializeEntity(sample.Sword).contains("active"));

    Scene loaded;
    SceneSerializer::Deserialize(loaded, SceneSerializer::Serialize(sample.World));

    CHECK_FALSE(loaded.FindEntityByUUID(sample.Player.GetUUID()).IsActiveSelf());
    CHECK(loaded.FindEntityByUUID(sample.Sword.GetUUID()).IsActiveSelf());
}

TEST_CASE("Inactive cameras are not the primary camera", "[scene][active][camera]")
{
    Scene scene;
    const Entity rig = scene.CreateEntity("Rig");
    const Entity camera = scene.CreateEntity("Camera");
    camera.AddComponent<CameraComponent>().Primary = true;
    camera.SetParent(rig);
    REQUIRE(scene.GetPrimaryCamera() == camera);

    rig.SetActive(false);
    CHECK_FALSE(scene.GetPrimaryCamera().IsValid());

    rig.SetActive(true);
    CHECK(scene.GetPrimaryCamera() == camera);
}

TEST_CASE("Inactive 2D bodies are not hit and come back where the entity is", "[scene][active][physics2d]")
{
    Scene scene;
    const Entity floor = scene.CreateEntity("Floor");
    floor.AddComponent<Rigidbody2DComponent>();
    floor.AddComponent<BoxCollider2DComponent>();

    ScenePhysics& physics = scene.GetPhysics();
    physics.EnsureBodiesCreated();

    const auto cast = [&physics] { return physics.Raycast2D({ 0.0f, 5.0f }, { 0.0f, -1.0f }, 100.0f); };
    REQUIRE(cast());

    floor.SetActive(false);
    CHECK_FALSE(cast());

    floor.GetComponent<TransformComponent>().Position.y = -3.0f;
    floor.SetActive(true);
    REQUIRE(cast());
    CHECK_THAT(cast().Point.y, Catch::Matchers::WithinAbs(-2.5, 0.01));
}

TEST_CASE("Inactive children take their 3D colliders out of the parent's body", "[scene][active][physics3d]")
{
    Scene scene;
    const Entity body = scene.CreateEntity("Body");
    body.AddComponent<Rigidbody3DComponent>();
    body.AddComponent<BoxCollider3DComponent>();

    const Entity top = scene.CreateEntity("Top");
    top.GetComponent<TransformComponent>().Position.y = 2.0f;
    top.SetParent(body, false);
    top.AddComponent<BoxCollider3DComponent>();

    ScenePhysics& physics = scene.GetPhysics();
    physics.EnsureBodiesCreated();

    const auto cast = [&physics] { return physics.Raycast3D({ 0.0f, 10.0f, 0.0f }, { 0.0f, -1.0f, 0.0f }, 100.0f); };
    CHECK(cast().HitEntity == top);

    top.SetActive(false);
    CHECK(cast().HitEntity == body);

    body.SetActive(false);
    CHECK_FALSE(cast());

    top.SetActive(true);
    body.SetActive(true);
    physics.EnsureBodiesCreated();
    CHECK(cast().HitEntity == top);
}

TEST_CASE("A sleeping 3D body falls when its floor is switched off", "[scene][active][physics3d]")
{
    Scene scene;
    const Entity floor = scene.CreateEntity("Floor");
    floor.AddComponent<Rigidbody3DComponent>();
    floor.AddComponent<BoxCollider3DComponent>().Size = { 10.0f, 1.0f, 10.0f };

    const Entity crate = scene.CreateEntity("Crate");
    crate.GetComponent<TransformComponent>().Position.y = 1.01f;
    crate.AddComponent<Rigidbody3DComponent>().Type = Rigidbody3DComponent::BodyType::Dynamic;
    crate.AddComponent<BoxCollider3DComponent>();

    ScenePhysics& physics = scene.GetPhysics();
    physics.EnsureBodiesCreated();

    const auto step = [&physics](const i32 count)
    {
        for (i32 i = 0; i < count; ++i)
            physics.Step(ScenePhysics::FixedTimestep);
    };

    step(240);
    REQUIRE_THAT(crate.GetWorldTransform().Position.y, Catch::Matchers::WithinAbs(1.0, 0.05));

    floor.SetActive(false);
    step(30);
    CHECK(crate.GetWorldTransform().Position.y < 0.5f);
}

TEST_CASE("A sleeping body falls when its floor is teleported away", "[scene][physics]")
{
    Scene scene;
    const Entity floor = scene.CreateEntity("Floor");
    const Entity crate = scene.CreateEntity("Crate");
    crate.GetComponent<TransformComponent>().Position.y = 1.01f;

    SECTION("2D")
    {
        floor.AddComponent<Rigidbody2DComponent>();
        floor.AddComponent<BoxCollider2DComponent>().Size = { 10.0f, 1.0f };
        crate.AddComponent<Rigidbody2DComponent>().Type = Rigidbody2DComponent::BodyType::Dynamic;
        crate.AddComponent<BoxCollider2DComponent>();
    }

    SECTION("3D")
    {
        floor.AddComponent<Rigidbody3DComponent>();
        floor.AddComponent<BoxCollider3DComponent>().Size = { 10.0f, 1.0f, 10.0f };
        crate.AddComponent<Rigidbody3DComponent>().Type = Rigidbody3DComponent::BodyType::Dynamic;
        crate.AddComponent<BoxCollider3DComponent>();
    }

    ScenePhysics& physics = scene.GetPhysics();
    physics.EnsureBodiesCreated();

    const auto step = [&physics](const i32 count)
    {
        for (i32 i = 0; i < count; ++i)
            physics.Step(ScenePhysics::FixedTimestep);
    };

    step(240);
    REQUIRE_THAT(crate.GetWorldTransform().Position.y, Catch::Matchers::WithinAbs(1.0, 0.05));

    floor.GetComponent<TransformComponent>().Position.x = 100.0f;
    physics.SyncRuntimeBodies(floor);
    step(30);
    CHECK(crate.GetWorldTransform().Position.y < 0.5f);
}

TEST_CASE("Button events survive the round trip", "[scene][serializer][ui]")
{
    Scene scene;
    const Entity menu = scene.CreateEntity("Menu");
    const Entity button = scene.CreateEntity("Button");
    button.AddComponent<ButtonComponent>().OnClick.Calls = {
        { .Target = EntityRef{ menu.GetUUID() }, .Script = "MainMenu", .Function = "Play" }
    };

    Scene loaded;
    SceneSerializer::Deserialize(loaded, SceneSerializer::Serialize(scene));

    const Entity read = loaded.FindEntityByUUID(button.GetUUID());
    REQUIRE(read.IsValid());

    const std::vector<ScriptEventCall>& calls = read.GetComponent<ButtonComponent>().OnClick.Calls;
    REQUIRE(calls.size() == 1);
    CHECK(calls.front().Target.Id == menu.GetUUID());
    CHECK(calls.front().Script == "MainMenu");
    CHECK(calls.front().Function == "Play");
}

TEST_CASE("Duplicated buttons call the copy of their target", "[scene][ui]")
{
    Scene scene;
    const Entity outside = scene.CreateEntity("Outside");
    const Entity menu = scene.CreateEntity("Menu");
    const Entity button = scene.CreateEntity("Button");
    button.SetParent(menu, false);
    button.AddComponent<ButtonComponent>().OnClick.Calls = {
        { .Target = EntityRef{ menu.GetUUID() },    .Script = "MainMenu", .Function = "Play"  },
        { .Target = EntityRef{ outside.GetUUID() }, .Script = "Audio",    .Function = "Click" }
    };

    const Entity copy = scene.DuplicateEntity(menu);
    const std::vector<Entity> children = copy.GetChildren();
    REQUIRE(children.size() == 1);

    const std::vector<ScriptEventCall>& calls = children.front().GetComponent<ButtonComponent>().OnClick.Calls;
    REQUIRE(calls.size() == 2);
    CHECK(calls[0].Target.Id == copy.GetUUID());
    CHECK(calls[1].Target.Id == outside.GetUUID());
}

TEST_CASE("Script events are saved and follow a duplicate", "[scene][serializer][scripting]")
{
    Scene scene;
    const Entity enemy = scene.CreateEntity("Enemy");
    ScriptEntry& script = enemy.AddComponent<ScriptComponent>().Add("Health");
    script.Events["OnDeath"].Calls = {
            { .Target = EntityRef{ enemy.GetUUID() }, .Script = "Loot", .Function = "Drop" }
    };
    script.Events["OnHeal"] = {};

    Scene loaded;
    SceneSerializer::Deserialize(loaded, SceneSerializer::Serialize(scene));

    const Entity read = loaded.FindEntityByUUID(enemy.GetUUID());
    REQUIRE(read.IsValid());
    const ScriptEntry& readScript = read.GetComponent<ScriptComponent>().Scripts.front();
    REQUIRE(readScript.Events.contains("OnDeath"));
    CHECK_FALSE(readScript.Events.contains("OnHeal"));
    CHECK(readScript.Events.at("OnDeath").Calls.front().Function == "Drop");

    const Entity copy = scene.DuplicateEntity(enemy);
    const ScriptEntry& copied = copy.GetComponent<ScriptComponent>().Scripts.front();
    CHECK(copied.Events.at("OnDeath").Calls.front().Target.Id == copy.GetUUID());
}
