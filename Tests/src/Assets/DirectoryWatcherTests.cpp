#include "TestUtilities.h"

#include <Engine/Assets/DirectoryWatcher.h>

#include <catch2/catch_test_macros.hpp>

using namespace ByteForge;
using namespace ByteForge::Tests;

namespace
{
    void Touch(const fs::path& file, const std::string_view text, const i32 seconds)
    {
        WriteTextFile(file, text);
        fs::last_write_time(file, fs::file_time_type(std::chrono::seconds(seconds)));
    }
}

TEST_CASE("Watched changes are reported once the file stopped changing", "[assets][watcher]")
{
    const TemporaryDirectory directory;
    DirectoryWatcher watcher(directory.GetPath());

    Touch(directory / "Shaders/Glow.hlsl", "a", 1);
    CHECK(watcher.Poll().IsEmpty());

    const FileChanges added = watcher.Poll();
    REQUIRE(added.Added.size() == 1);
    CHECK(added.Added[0].Path == fs::path("Shaders/Glow.hlsl"));
    CHECK(watcher.Poll().IsEmpty());

    Touch(directory / "Shaders/Glow.hlsl", "bb", 2);
    CHECK(watcher.Poll().IsEmpty());
    const FileChanges modified = watcher.Poll();
    REQUIRE(modified.Modified.size() == 1);
    CHECK(modified.Modified[0].Stamp.Size == 2);

    fs::remove(directory / "Shaders/Glow.hlsl");
    CHECK(watcher.Poll().IsEmpty());
    const FileChanges removed = watcher.Poll();
    REQUIRE(removed.Removed.size() == 1);
    CHECK(removed.Removed[0].Stamp.Size == 2);
}

TEST_CASE("A file rewritten between two polls is one modification", "[assets][watcher]")
{
    const TemporaryDirectory directory;
    Touch(directory / "Tint.bfmat", "{}", 1);
    DirectoryWatcher watcher(directory.GetPath());

    fs::remove(directory / "Tint.bfmat");
    Touch(directory / "Tint.bfmat", "{ }", 2);

    CHECK(watcher.Poll().IsEmpty());
    const FileChanges changes = watcher.Poll();
    CHECK(changes.Added.empty());
    CHECK(changes.Removed.empty());
    CHECK(changes.Modified.size() == 1);
}

TEST_CASE("The watcher filter hides files", "[assets][watcher]")
{
    const TemporaryDirectory directory;
    DirectoryWatcher watcher(directory.GetPath(), [](const fs::path& path) { return path.extension() != ".meta"; });

    Touch(directory / "Tint.bfmat.meta", "{}", 1);
    CHECK(watcher.Poll().IsEmpty());
    CHECK(watcher.Poll().IsEmpty());
}
