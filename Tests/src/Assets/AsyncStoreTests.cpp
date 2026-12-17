#include "TestUtilities.h"

#include "Assets/AsyncStore.h"

#include <Engine/Assets/AssetMetadata.h>
#include <Engine/Core/Error.h>
#include <Engine/Core/JobSystem.h>

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <string>
#include <thread>
#include <unordered_map>

using namespace ByteForge;

namespace
{
    struct FakeAsset
    {
        explicit FakeAsset(const UUID handle)
            : Handle(handle) {}

        UUID Handle;
        std::string Content;
        u32 Settled = 0;
        AssetLoadState m_State = AssetLoadState::Loading;
    };

    std::unordered_map<u64, Result<std::string>> s_Files;
}

namespace ByteForge
{
    template<>
    struct AsyncAssetTraits<FakeAsset>
    {
        using Decoded = std::string;

        static constexpr std::string_view Name = "fake asset";

        [[nodiscard]] static Ref<FakeAsset> CreatePlaceholder(const UUID handle) { return MakeRef<FakeAsset>(handle); }

        [[nodiscard]] static Result<AsyncJob<std::string>> PrepareJob(const UUID handle)
        {
            const auto it = s_Files.find(static_cast<u64>(handle));
            if (it == s_Files.end())
                return Unexpected("{} is not a known fake asset", static_cast<u64>(handle));

            return [file = it->second]() -> Result<std::string> { return file; };
        }

        static void Finish(FakeAsset& asset, std::string decoded)
        {
            if (decoded == "broken")
                throw Error("cannot upload");

            asset.Content = std::move(decoded);
        }

        static void OnSettled(FakeAsset& asset) { ++asset.Settled; }
    };
}

namespace
{
    struct AsyncFixture
    {
        AsyncStore<FakeAsset> Store;
        // [Static]
        Scope<JobSystem> Jobs;

        AsyncFixture()
        {
            s_Files.clear();
            Jobs = MakeScope<JobSystem>(2);
        }

        ~AsyncFixture()
        {
            Jobs.reset();
            s_Files.clear();
        }

        AsyncFixture(const AsyncFixture&) = delete;
        AsyncFixture& operator=(const AsyncFixture&) = delete;

        void Settle(const FakeAsset& asset, const u32 attempts = 1)
        {
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
            while (asset.Settled < attempts)
            {
                REQUIRE(std::chrono::steady_clock::now() < deadline);
                Store.Update();
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }
    };
}

TEST_CASE_METHOD(AsyncFixture, "A background asset is handed out at once and filled in later", "[assets][async]")
{
    s_Files[1] = "hello";

    const Ref<FakeAsset> asset = Store.Load(UUID(1));
    CHECK(asset->m_State == AssetLoadState::Loading);

    Settle(*asset);

    CHECK(asset->m_State == AssetLoadState::Loaded);
    CHECK(asset->Content == "hello");
}

TEST_CASE_METHOD(AsyncFixture, "Loading a background asset twice returns the cached one", "[assets][async]")
{
    s_Files[1] = "hello";

    const Ref<FakeAsset> asset = Store.Load(UUID(1));
    Settle(*asset);

    CHECK(Store.Load(UUID(1)) == asset);
}

TEST_CASE_METHOD(AsyncFixture, "An unknown handle fails at once without starting a job", "[assets][async]")
{
    const Ref<FakeAsset> asset = Store.Load(UUID(2));

    CHECK(asset->m_State == AssetLoadState::Failed);
    CHECK(asset->Settled == 0);
}

TEST_CASE_METHOD(AsyncFixture, "A failed read marks the asset as failed", "[assets][async]")
{
    s_Files[3] = Unexpected("missing file");

    const Ref<FakeAsset> asset = Store.Load(UUID(3));
    Settle(*asset);

    CHECK(asset->m_State == AssetLoadState::Failed);
    CHECK(asset->Content.empty());
}

TEST_CASE_METHOD(AsyncFixture, "A reload replaces the content of the same asset", "[assets][async]")
{
    s_Files[4] = "first";
    const Ref<FakeAsset> asset = Store.Load(UUID(4));
    Settle(*asset);

    s_Files[4] = "second";
    Store.Reload(UUID(4), AssetMetadata{});
    Settle(*asset, 2);

    CHECK(Store.Load(UUID(4)) == asset);
    CHECK(asset->Content == "second");
}

TEST_CASE_METHOD(AsyncFixture, "A failed reload keeps what was loaded before", "[assets][async]")
{
    s_Files[5] = "first";
    const Ref<FakeAsset> asset = Store.Load(UUID(5));
    Settle(*asset);

    s_Files[5] = "broken";
    Store.Reload(UUID(5), AssetMetadata{});
    Settle(*asset, 2);

    CHECK(asset->m_State == AssetLoadState::Loaded);
    CHECK(asset->Content == "first");
}

TEST_CASE_METHOD(AsyncFixture, "Clearing drops cached background assets", "[assets][async]")
{
    s_Files[6] = "hello";
    const Ref<FakeAsset> asset = Store.Load(UUID(6));
    Settle(*asset);

    Store.Clear();

    CHECK_FALSE(Store.Contains(UUID(6)));
    CHECK(Store.Load(UUID(6)) != asset);
}
