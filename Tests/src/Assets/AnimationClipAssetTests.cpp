#include "TestUtilities.h"

#include <Engine/Core/FileSystem.h>
#include <Engine/Assets/AnimationClip.h>
#include <Engine/Assets/AssetManager.h>
#include <Engine/Assets/AssetRegistry.h>

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include <string>

using namespace ByteForge;

namespace
{
    struct ClipFixture
    {
        Tests::TemporaryDirectory Directory;
        std::string File = std::string("Walk") + AnimationClipExtension;

        ClipFixture()
        {
            fs::create_directories(Directory / "assets");
            AssetRegistry::Init(Directory / "assets");
        }

        ~ClipFixture()
        {
            AssetManager::Clear();
            AssetRegistry::Clear();
        }

        ClipFixture(const ClipFixture&) = delete;
        ClipFixture& operator=(const ClipFixture&) = delete;

        [[nodiscard]] UUID Create() const
        {
            const Result<UUID> created = AssetManager::CreateAnimationClip(File);
            Tests::RequireSuccess(created);
            return *created;
        }
    };
}

TEST_CASE_METHOD(ClipFixture, "A created clip loads with default data", "[assets][animation]")
{
    const UUID handle = Create();

    const Ref<AnimationClipAsset> clip = AssetManager::LoadAnimationClip(handle);

    CHECK(clip->GetHandle() == handle);
    CHECK(clip->GetData().FramesPerSecond == AnimationClipData{}.FramesPerSecond);
    CHECK(clip->IsEmpty());
}

TEST_CASE_METHOD(ClipFixture, "Loading a clip twice returns the cached asset", "[assets][animation]")
{
    const UUID handle = Create();

    CHECK(AssetManager::LoadAnimationClip(handle) == AssetManager::LoadAnimationClip(handle));
}

TEST_CASE_METHOD(ClipFixture, "A saved clip survives clearing the cache", "[assets][animation]")
{
    const UUID handle = Create();

    AnimationClipData data;
    data.FramesPerSecond = 24.0f;
    AssetManager::SetAnimationClip(handle, data);
    REQUIRE(AssetManager::SaveAnimationClip(handle));

    AssetManager::Clear();

    CHECK(AssetManager::LoadAnimationClip(handle)->GetData().FramesPerSecond == 24.0f);
}

TEST_CASE_METHOD(ClipFixture, "Set changes the loaded clip without touching the file", "[assets][animation]")
{
    const UUID handle = Create();

    AnimationClipData data;
    data.FramesPerSecond = 30.0f;
    AssetManager::SetAnimationClip(handle, data);

    CHECK(AssetManager::LoadAnimationClip(handle)->GetData().FramesPerSecond == 30.0f);

    AssetManager::Clear();

    CHECK(AssetManager::LoadAnimationClip(handle)->GetData().FramesPerSecond == AnimationClipData{}.FramesPerSecond);
}

TEST_CASE_METHOD(ClipFixture, "A clip is never created over an existing file", "[assets][animation]")
{
    Create();

    CHECK_FALSE(AssetManager::CreateAnimationClip(File).has_value());
}

TEST_CASE_METHOD(ClipFixture, "An unknown handle loads as an empty clip", "[assets][animation]")
{
    const Ref<AnimationClipAsset> clip = AssetManager::LoadAnimationClip(UUID());

    REQUIRE(clip != nullptr);
    CHECK(clip->IsEmpty());
}

TEST_CASE_METHOD(ClipFixture, "Saving a clip that was never loaded fails", "[assets][animation]")
{
    const UUID handle = Create();

    CHECK_FALSE(AssetManager::SaveAnimationClip(handle));
}

TEST_CASE_METHOD(ClipFixture, "Reloading a loaded clip picks up changes on disk", "[assets][animation]")
{
    const UUID handle = Create();
    const Ref<AnimationClipAsset> clip = AssetManager::LoadAnimationClip(handle);

    AnimationClipData changed;
    changed.FramesPerSecond = 48.0f;
    Tests::RequireSuccess(WriteJsonFile(Directory / "assets" / File, SerializeAnimationClip(changed)));

    AssetManager::Reload(handle);

    CHECK(AssetManager::LoadAnimationClip(handle) == clip);
    CHECK(clip->GetData().FramesPerSecond == 48.0f);
}

TEST_CASE_METHOD(ClipFixture, "Reloading a clip that was never loaded leaves it unloaded", "[assets][animation]")
{
    const UUID handle = Create();

    AnimationClipData changed;
    changed.FramesPerSecond = 48.0f;
    Tests::RequireSuccess(WriteJsonFile(Directory / "assets" / File, SerializeAnimationClip(changed)));

    AssetManager::Reload(handle);
    REQUIRE_FALSE(AssetManager::SaveAnimationClip(handle));

    CHECK(AssetManager::LoadAnimationClip(handle)->GetData().FramesPerSecond == 48.0f);
}
