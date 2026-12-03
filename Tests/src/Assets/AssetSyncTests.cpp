#include "TestUtilities.h"

#include <Engine/Assets/AssetRegistry.h>

#include <catch2/catch_test_macros.hpp>

using namespace ByteForge;
using namespace ByteForge::Tests;

namespace
{
    constexpr FileStamp Stamp{ fs::file_time_type(std::chrono::seconds(7)), 2 };

    struct RegistryScope
    {
        explicit RegistryScope(const fs::path& root) { AssetRegistry::Init(root); }
        ~RegistryScope() { AssetRegistry::Clear(); }
    };
}

TEST_CASE("An asset moved with its .meta keeps its id", "[assets][sync]")
{
    const TemporaryDirectory directory;
    WriteTextFile(directory / "Tint.bfmat", "{}");
    const RegistryScope registry(directory.GetPath());
    const UUID handle = AssetRegistry::GetHandle("Tint.bfmat");

    fs::create_directories(directory / "Materials");
    fs::rename(directory / "Tint.bfmat", directory / "Materials/Red.bfmat");
    fs::rename(directory / "Tint.bfmat.meta", directory / "Materials/Red.bfmat.meta");

    const AssetSyncResult result = AssetRegistry::Synchronize({
        .Added   = { { "Materials/Red.bfmat", Stamp } },
        .Removed = { { "Tint.bfmat", Stamp } }
    });

    CHECK(result.Moved == std::vector{ handle });
    CHECK(result.Removed.empty());
    CHECK(AssetRegistry::GetHandle("Materials/Red.bfmat") == handle);
    CHECK_FALSE(AssetRegistry::GetHandle("Tint.bfmat").IsSet());
}

TEST_CASE("A file renamed without its .meta takes the orphaned .meta along", "[assets][sync]")
{
    const TemporaryDirectory directory;
    WriteTextFile(directory / "Tint.bfmat", "{}");
    const RegistryScope registry(directory.GetPath());
    const UUID handle = AssetRegistry::GetHandle("Tint.bfmat");

    fs::rename(directory / "Tint.bfmat", directory / "Red.bfmat");

    const AssetSyncResult result = AssetRegistry::Synchronize({
        .Added   = { { "Red.bfmat", Stamp } },
        .Removed = { { "Tint.bfmat", Stamp } }
    });

    CHECK(result.Moved == std::vector{ handle });
    CHECK(AssetRegistry::GetHandle("Red.bfmat") == handle);
    CHECK(fs::exists(directory / "Red.bfmat.meta"));
    CHECK_FALSE(fs::exists(directory / "Tint.bfmat.meta"));
}

TEST_CASE("A copied asset gets an id of its own", "[assets][sync]")
{
    const TemporaryDirectory directory;
    WriteTextFile(directory / "Tint.bfmat", "{}");
    const RegistryScope registry(directory.GetPath());
    const UUID original = AssetRegistry::GetHandle("Tint.bfmat");

    fs::copy_file(directory / "Tint.bfmat", directory / "Copy.bfmat");
    fs::copy_file(directory / "Tint.bfmat.meta", directory / "Copy.bfmat.meta");

    const AssetSyncResult result = AssetRegistry::Synchronize({ .Added = { { "Copy.bfmat", Stamp } } });

    REQUIRE(result.Added.size() == 1);
    CHECK(result.Added[0] != original);
    CHECK(AssetRegistry::GetHandle("Copy.bfmat") == result.Added[0]);
    CHECK(AssetRegistry::GetHandle("Tint.bfmat") == original);
}

TEST_CASE("Deleted and modified files reach the registry", "[assets][sync]")
{
    const TemporaryDirectory directory;
    WriteTextFile(directory / "Tint.bfmat", "{}");
    WriteTextFile(directory / "Glow.bfmat", "{}");
    const RegistryScope registry(directory.GetPath());
    const UUID tint = AssetRegistry::GetHandle("Tint.bfmat");
    const UUID glow = AssetRegistry::GetHandle("Glow.bfmat");

    fs::remove(directory / "Tint.bfmat");

    const AssetSyncResult result = AssetRegistry::Synchronize({
        .Removed  = { { "Tint.bfmat", Stamp } },
        .Modified = { { "Glow.bfmat", Stamp } }
    });

    CHECK(result.Removed == std::vector{ tint });
    CHECK(result.Modified == std::vector{ glow });

    AssetMetadata metadata;
    CHECK_FALSE(AssetRegistry::TryGetMetadata(tint, metadata));
}

TEST_CASE("Meta and temporary files are not watched", "[assets][sync]")
{
    CHECK(AssetRegistry::IsWatchedFile("Shaders/Glow.hlsl"));
    CHECK_FALSE(AssetRegistry::IsWatchedFile("Shaders/Glow.hlsl.meta"));
    CHECK_FALSE(AssetRegistry::IsWatchedFile("Shaders/Glow.hlsl.tmp"));
}
