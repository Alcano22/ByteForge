#include "TestUtilities.h"

#include <Engine/Assets/AssetRegistry.h>
#include <Engine/Audio/AudioEngine.h>
#include <Engine/Core/Timestep.h>
#include <Engine/Scene/Entity.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/SceneRuntime.h>
#include <Engine/Scene/SceneSerializer.h>
#include <Engine/Scripting/ScriptEngine.h>

#include <catch2/catch_test_macros.hpp>

#include <string>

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
