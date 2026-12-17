#include "TestUtilities.h"

#include <Engine/Assets/AssetManager.h>
#include <Engine/Assets/AssetRegistry.h>
#include <Engine/Core/FileSystem.h>
#include <Engine/Core/JobSystem.h>

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

#include <chrono>
#include <thread>

using namespace ByteForge;

namespace
{
    struct ModelFixture
    {
        Tests::TemporaryDirectory Directory;
        Scope<JobSystem> Jobs;

        ModelFixture()
        {
            fs::create_directories(Directory / "assets");
            AssetRegistry::Init(Directory / "assets");
            Jobs = MakeScope<JobSystem>(2);
        }

        ~ModelFixture()
        {
            Jobs.reset();
            AssetManager::Clear();
            AssetRegistry::Clear();
        }

        ModelFixture(const ModelFixture&) = delete;
        ModelFixture& operator=(const ModelFixture&) = delete;

        [[nodiscard]] UUID ImportEmptyModel() const
        {
            const nlohmann::json gltf{ { "asset", { { "version", "2.0" } } } };
            Tests::RequireSuccess(WriteJsonFile(Directory / "assets" / "Empty.gltf", gltf));

            const UUID handle = AssetRegistry::Import("Empty.gltf");
            REQUIRE(handle.IsSet());
            return handle;
        }
    };
}

TEST_CASE_METHOD(ModelFixture, "An unknown model loads as an empty model", "[assets][model]")
{
    const Ref<const ModelData> model = AssetManager::LoadModel(UUID());

    REQUIRE(model != nullptr);
    CHECK(model->Meshes.empty());
    CHECK(model->Materials.empty());
}

TEST_CASE_METHOD(ModelFixture, "Loading a model twice returns the cached data", "[assets][model]")
{
    const UUID handle = ImportEmptyModel();

    const Ref<const ModelData> model = AssetManager::LoadModel(handle);

    CHECK(AssetManager::IsModelLoaded(handle));
    CHECK(AssetManager::LoadModel(handle) == model);
}

TEST_CASE_METHOD(ModelFixture, "A prefetched model is finished by Update", "[assets][model]")
{
    const UUID handle = ImportEmptyModel();

    AssetManager::PrefetchModel(handle);
    CHECK_FALSE(AssetManager::IsModelLoaded(handle));

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (!AssetManager::IsModelLoaded(handle))
    {
        REQUIRE(std::chrono::steady_clock::now() < deadline);
        AssetManager::Update();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

TEST_CASE_METHOD(ModelFixture, "Loading a prefetched model picks up the prefetch", "[assets][model]")
{
    const UUID handle = ImportEmptyModel();

    AssetManager::PrefetchModel(handle);
    const Ref<const ModelData> model = AssetManager::LoadModel(handle);

    CHECK(AssetManager::IsModelLoaded(handle));
    CHECK(AssetManager::LoadModel(handle) == model);
}

TEST_CASE_METHOD(ModelFixture, "Reloading a model drops the cached data", "[assets][model]")
{
    const UUID handle = ImportEmptyModel();
    const Ref<const ModelData> first = AssetManager::LoadModel(handle);

    AssetManager::Reload(handle);

    CHECK_FALSE(AssetManager::IsModelLoaded(handle));
    CHECK(AssetManager::LoadModel(handle) != first);
}
