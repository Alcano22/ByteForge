#include "TestUtilities.h"

#include <Engine/Assets/AssetRegistry.h>
#include <Engine/Audio/AudioEngine.h>
#include <Engine/Core/Timestep.h>
#include <Engine/Scene/Entity.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/SceneRuntime.h>
#include <Engine/Scene/ScenePhysics.h>
#include <Engine/Scene/SceneSerializer.h>
#include <Engine/Scene/Components.h>
#include <Engine/Scripting/ScriptEngine.h>
#include <Engine/Scripting/NativeScripts.h>

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

using namespace ByteForge;

namespace
{
    constexpr f32 FrameTime = 1.0f / 60.0f;

    struct RuntimeFixture
    {
        Tests::TemporaryDirectory Directory;
        AudioEngine Audio;
        ScriptEngine Scripts;
        Scene World;

        UUID StartId;
        UUID NextLevel;
        UUID GoalId;

        RuntimeFixture()
        {
            fs::create_directories(Directory / "assets");
            AssetRegistry::Init(Directory / "assets");

            StartId = World.CreateEntity("Start").GetUUID();

            Scene level;
            GoalId = level.CreateEntity("Goal").GetUUID();

            const std::string file = std::string("Level2") + SceneExtension;
            SceneSerializer::SerializeToFile(level, Directory / "assets" / file);
            NextLevel = AssetRegistry::Import(file);
            REQUIRE(NextLevel.IsSet());
        }

        ~RuntimeFixture()
        {
            World.OnRuntimeStop();
            AssetRegistry::Clear();
        }

        RuntimeFixture(const RuntimeFixture&) = delete;
        RuntimeFixture& operator=(const RuntimeFixture&) = delete;

        [[nodiscard]] SceneRuntime& Runtime()
        {
            SceneRuntime* runtime = World.GetRuntime();
            REQUIRE(runtime != nullptr);
            return *runtime;
        }

        [[nodiscard]] bool Has(const UUID id) const { return World.FindEntityByUUID(id).IsValid(); }
    };

    std::vector<std::string> s_Calls;

    class LifecycleRecorder final : public ScriptableEntity
    {
    protected:
        void OnCreate() override { s_Calls.emplace_back("Create"); }
        void OnDestroy() override { s_Calls.emplace_back("Destroy"); }
        void OnEnable() override { s_Calls.emplace_back("Enable"); }
        void OnDisable() override { s_Calls.emplace_back("Disable"); }
        void OnUpdate(Timestep) override { s_Calls.emplace_back("Update"); }
    };

    i32 s_Enters = 0;
    u32 s_Exits = 0;

    class ContactCounter final : public ScriptableEntity
    {
    protected:
        void OnCollisionEnter(Entity) override { ++s_Enters; }
        void OnCollisionExit(Entity) override { ++s_Exits; }
    };

    i32 s_FixedSteps = 0;
    f32 s_FixedDelta = 0.0f;

    class FixedStepCounter final : public ScriptableEntity
    {
    protected:
        void OnFixedUpdate(Timestep) override
        {
            ++s_FixedSteps;
            s_FixedDelta = GetEntity().GetScene().GetTime().GetDeltaTime();
        }
    };

    i32 s_Plays = 0;

    class MenuScript final : public ScriptableEntity
    {
    public:
        void Play() { ++s_Plays; }
    };

    std::vector<std::string> s_FrameOrder;
    UUID s_Leader;

    class Leader final : public ScriptableEntity
    {
    protected:
        void OnUpdate(Timestep) override
        {
            GetComponent<TransformComponent>().Position.x += 1.0f;
            s_FrameOrder.emplace_back("Update");
        }
    };

    class Follower final : public ScriptableEntity
    {
    protected:
        void OnLateUpdate(Timestep) override
        {
            const Entity leader = GetEntity().GetScene().FindEntityByUUID(s_Leader);
            GetComponent<TransformComponent>().Position = leader.GetComponent<TransformComponent>().Position;
            s_FrameOrder.emplace_back("LateUpdate");
        }
    };
}

TEST_CASE_METHOD(RuntimeFixture, "A scene has a runtime exactly while it is playing", "[scene][runtime]")
{
    CHECK_FALSE(World.IsRunning());
    CHECK(World.GetRuntime() == nullptr);

    World.OnRuntimeStart();
    CHECK(World.IsRunning());
    CHECK(World.GetRuntime() != nullptr);

    World.OnRuntimeStop();
    CHECK_FALSE(World.IsRunning());
    CHECK(World.GetRuntime() == nullptr);
}

TEST_CASE_METHOD(RuntimeFixture, "A scene load requested while playing is applied after the update", "[scene][runtime]")
{
    World.OnRuntimeStart();
    Runtime().RequestSceneLoad(NextLevel);

    CHECK(Has(StartId));

    World.OnUpdateRuntime(Timestep(FrameTime));

    CHECK_FALSE(Has(StartId));
    CHECK(Has(GoalId));
    CHECK(World.IsRunning());
}

TEST_CASE_METHOD(RuntimeFixture, "A scene load is applied only once", "[scene][runtime]")
{
    World.OnRuntimeStart();
    Runtime().RequestSceneLoad(NextLevel);
    World.OnUpdateRuntime(Timestep(FrameTime));

    const UUID spawned = World.CreateEntity("Spawned").GetUUID();
    World.OnUpdateRuntime(Timestep(FrameTime));

    CHECK(Has(spawned));
    CHECK(Has(GoalId));
}

TEST_CASE_METHOD(RuntimeFixture, "Stopping the scene drops a pending scene load", "[scene][runtime]")
{
    World.OnRuntimeStart();
    Runtime().RequestSceneLoad(NextLevel);

    World.OnRuntimeStop();
    World.OnUpdateRuntime(Timestep(FrameTime));

    CHECK(Has(StartId));
    CHECK_FALSE(Has(GoalId));
}

TEST_CASE_METHOD(RuntimeFixture, "Loading something that is no scene keeps the current one playing", "[scene][runtime]")
{
    World.OnRuntimeStart();
    Runtime().RequestSceneLoad(UUID());

    World.OnUpdateRuntime(Timestep(FrameTime));

    CHECK(Has(StartId));
    CHECK(World.IsRunning());
}

TEST_CASE_METHOD(RuntimeFixture, "An entity destroyed while playing lives until the end of the update", "[scene][runtime]")
{
    World.OnRuntimeStart();
    Runtime().QueueDestroyEntity(StartId);

    CHECK(Has(StartId));

    World.OnUpdateRuntime(Timestep(FrameTime));

    CHECK_FALSE(Has(StartId));
}

TEST_CASE_METHOD(RuntimeFixture, "Scripts follow the active state of their entity", "[scene][runtime][active]")
{
    using Calls = std::vector<std::string>;

    NativeScripts::Register<LifecycleRecorder>("LifecycleRecorder");
    const auto take = [] { return std::exchange(s_Calls, {}); };
    take();

    const Entity parent = World.CreateEntity("Parent");
    const Entity entity = World.CreateEntity("Recorder");
    entity.SetParent(parent);
    entity.AddComponent<ScriptComponent>().Add("LifecycleRecorder");
    parent.SetActive(false);

    World.OnRuntimeStart();
    World.OnUpdateRuntime(Timestep(FrameTime));
    CHECK(take().empty());

    parent.SetActive(true);
    CHECK(take() == Calls{ "Create", "Enable" });

    World.OnUpdateRuntime(Timestep(FrameTime));
    CHECK(take() == Calls{ "Update" });

    parent.SetActive(false);
    World.OnUpdateRuntime(Timestep(FrameTime));
    CHECK(take() == Calls{ "Disable" });

    parent.SetActive(true);
    CHECK(take() == Calls{ "Enable" });

    World.OnRuntimeStop();
    CHECK(take() == Calls{ "Disable", "Destroy" });
}

TEST_CASE_METHOD(RuntimeFixture, "A 3D body that falls asleep keeps its contacts", "[scene][runtime][physics3d]")
{
    NativeScripts::Register<ContactCounter>("ContactCounter");
    s_Enters = 0;
    s_Exits = 0;

    const Entity floor = World.CreateEntity("Floor");
    floor.AddComponent<Rigidbody3DComponent>();
    floor.AddComponent<BoxCollider3DComponent>().Size = { 10.0f, 1.0f, 10.0f };

    const Entity crate = World.CreateEntity("Crate");
    crate.GetComponent<TransformComponent>().Position.y = 1.01f;
    crate.AddComponent<Rigidbody3DComponent>().Type = Rigidbody3DComponent::BodyType::Dynamic;
    crate.AddComponent<BoxCollider3DComponent>();
    crate.AddComponent<ScriptComponent>().Add("ContactCounter");

    World.OnRuntimeStart();
    for (i32 i = 0; i < 240; ++i)
        World.OnUpdateRuntime(Timestep(FrameTime));

    CHECK(s_Enters == 1);
    CHECK(s_Exits == 0);

    floor.SetActive(false);
    for (i32 i = 0; i < 5; ++i)
        World.OnUpdateRuntime(Timestep(FrameTime));

    CHECK(s_Enters == 1);
    CHECK(s_Exits == 1);
}

TEST_CASE_METHOD(RuntimeFixture, "OnFixedUpdate does not depend on the frame rate", "[scene][runtime]")
{
    NativeScripts::Register<FixedStepCounter>("FixedStepCounter");
    s_FixedSteps = 0;
    s_FixedDelta = 0.0f;
    World.CreateEntity("Counter").AddComponent<ScriptComponent>().Add("FixedStepCounter");

    const auto frame = [this](const f32 steps)
    {
        World.OnUpdateRuntime(Timestep(ScenePhysics::FixedTimestep * steps));
    };

    World.OnRuntimeStart();

    frame(1.5f);
    CHECK(s_FixedSteps == 1);
    CHECK(s_FixedDelta == ScenePhysics::FixedTimestep);
    CHECK(World.GetTime().GetDeltaTime() > ScenePhysics::FixedTimestep);

    frame(0.25f);
    CHECK(s_FixedSteps == 1);

    frame(2.5f);
    CHECK(s_FixedSteps == 4);

    World.GetTime().SetTimeScale(0.0f);
    frame(3.0f);
    CHECK(s_FixedSteps == 4);
}

TEST_CASE_METHOD(RuntimeFixture, "A button calls functions on other entities", "[scene][runtime][ui]")
{
    NativeScripts::Register<MenuScript>("MenuScript", { { "Play", &MenuScript::Play } });
    s_Plays = 0;

    const Entity menu = World.CreateEntity("Menu");
    menu.AddComponent<ScriptComponent>().Add("MenuScript");

    const Entity button = World.CreateEntity("Button");
    std::vector<ScriptEventCall>& calls = button.AddComponent<ButtonComponent>().OnClick.Calls;
    const ScriptEventCall play{ .Target = EntityRef{ menu.GetUUID() }, .Script = "MenuScript", .Function = "Play" };

    SECTION("an active target") { calls.push_back(play); }

    SECTION("an inactive target, so that a button can show a hidden menu")
    {
        calls.push_back(play);
        menu.SetActive(false);
    }

    SECTION("broken calls do not stop the others")
    {
        ScriptEventCall missingFunction = play;
        missingFunction.Function = "Missing";
        ScriptEventCall missingScript = play;
        missingScript.Script = "Other";

        calls.emplace_back();
        calls.push_back(missingFunction);
        calls.push_back(missingScript);
        calls.push_back(play);
    }

    World.OnRuntimeStart();
    CHECK_NOTHROW(Runtime().ClickButton(button));
    CHECK(s_Plays == 1);
}

TEST_CASE_METHOD(RuntimeFixture, "Native scripts list the functions they were registered with", "[scene][runtime]")
{
    NativeScripts::Register<MenuScript>("MenuScript", { { "Play", &MenuScript::Play } });

    CHECK(Scripts.GetFunctions("MenuScript") == std::vector<std::string>{ "Play" });
    CHECK(Scripts.GetFunctions("Unknown").empty());
}

TEST_CASE_METHOD(RuntimeFixture, "A script event calls its functions", "[scene][runtime][scripting]")
{
    NativeScripts::Register<MenuScript>("MenuScript", { { "Play", &MenuScript::Play } });
    s_Plays = 0;

    const Entity owner = World.CreateEntity("Owner");
    ScriptEntry& script = owner.AddComponent<ScriptComponent>().Add("MenuScript");
    script.Events["OnDeath"].Calls = {
            { .Target = EntityRef{ owner.GetUUID() }, .Script = "MenuScript", .Function = "Play" }
    };
    const UUID scriptId = script.Id;

    World.OnRuntimeStart();
    Runtime().InvokeScriptEvent(owner.GetUUID(), scriptId, "OnDeath");
    CHECK(s_Plays == 1);

    Runtime().InvokeScriptEvent(owner.GetUUID(), scriptId, "Unknown");
    Runtime().InvokeScriptEvent(UUID(), scriptId, "OnDeath");
    CHECK(s_Plays == 1);
}

TEST_CASE_METHOD(RuntimeFixture, "Scripts added while playing start at once and leave at the end of the frame",
                 "[scene][runtime][scripting]")
{
    using Calls = std::vector<std::string>;

    NativeScripts::Register<LifecycleRecorder>("LifecycleRecorder");
    const auto take = [] { return std::exchange(s_Calls, {}); };
    take();

    const Entity entity = World.CreateEntity("Recorder");
    World.OnRuntimeStart();

    REQUIRE(Runtime().AddComponent(entity, "LifecycleRecorder"));
    CHECK(take() == Calls{ "Create", "Enable" });

    const UUID script = entity.GetComponent<ScriptComponent>().Scripts.front().Id;
    Runtime().QueueRemoveScript(entity.GetUUID(), script);
    CHECK(take().empty());

    World.OnUpdateRuntime(Timestep(FrameTime));
    CHECK(take() == Calls{ "Update", "Disable", "Destroy" });
    CHECK_FALSE(entity.HasComponent<ScriptComponent>());

    CHECK_FALSE(Runtime().AddComponent(entity, "Unknown"));
}

TEST_CASE_METHOD(RuntimeFixture, "Built-in components can be added and removed while playing", "[scene][runtime]")
{
    const Entity entity = World.CreateEntity("Entity");
    World.OnRuntimeStart();

    REQUIRE(Runtime().AddComponent(entity, "ByteForge.Button"));
    CHECK(entity.HasComponent<ButtonComponent>());
    CHECK(entity.HasComponent<RectTransformComponent>());

    REQUIRE(Runtime().QueueRemoveComponent(entity, "ByteForge.Button"));
    CHECK(entity.HasComponent<ButtonComponent>());
    World.OnUpdateRuntime(Timestep(FrameTime));
    CHECK_FALSE(entity.HasComponent<ButtonComponent>());

    REQUIRE(Runtime().AddComponent(entity, "ByteForge.Rigidbody3D"));
    REQUIRE(Runtime().QueueRemoveComponent(entity, "ByteForge.Rigidbody3D"));
    REQUIRE(Runtime().AddComponent(entity, "ByteForge.Rigidbody3D"));
    World.OnUpdateRuntime(Timestep(FrameTime));
    CHECK(entity.HasComponent<Rigidbody3DComponent>());

    CHECK_FALSE(Runtime().QueueRemoveComponent(entity, "ByteForge.Transform"));
}

TEST_CASE_METHOD(RuntimeFixture, "Colliders added while playing build the body at once", "[scene][runtime][physics3d]")
{
    const Entity crate = World.CreateEntity("Crate");
    crate.AddComponent<Rigidbody3DComponent>();

    World.OnRuntimeStart();
    World.OnUpdateRuntime(Timestep(FrameTime));
    CHECK_FALSE(crate.GetComponent<Rigidbody3DComponent>().HasRuntimeBody());

    REQUIRE(Runtime().AddComponent(crate, "ByteForge.BoxCollider3D"));
    CHECK(crate.GetComponent<Rigidbody3DComponent>().HasRuntimeBody());

    REQUIRE(Runtime().QueueRemoveComponent(crate, "ByteForge.BoxCollider3D"));
    CHECK(crate.GetComponent<Rigidbody3DComponent>().HasRuntimeBody());

    World.OnUpdateRuntime(Timestep(FrameTime));
    CHECK_FALSE(crate.GetComponent<Rigidbody3DComponent>().HasRuntimeBody());
}

TEST_CASE_METHOD(RuntimeFixture, "OnLateUpdate runs after every OnUpdate of the frame", "[scene][runtime]")
{
    NativeScripts::Register<Leader>("Leader");
    NativeScripts::Register<Follower>("Follower");
    s_FrameOrder.clear();

    const Entity follower = World.CreateEntity("Follower");
    follower.AddComponent<ScriptComponent>().Add("Follower");

    const Entity leader = World.CreateEntity("Leader");
    leader.AddComponent<ScriptComponent>().Add("Leader");
    s_Leader = leader.GetUUID();

    World.OnRuntimeStart();
    World.OnUpdateRuntime(Timestep(FrameTime));
    World.OnUpdateRuntime(Timestep(FrameTime));

    CHECK(follower.GetComponent<TransformComponent>().Position.x == 2.0f);
    CHECK(s_FrameOrder == std::vector<std::string>{ "Update", "LateUpdate", "Update", "LateUpdate" });
}
