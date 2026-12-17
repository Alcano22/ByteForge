#include "TestUtilities.h"

#include <Engine/Project/ProjectSettings.h>

#include <catch2/catch_test_macros.hpp>

using namespace ByteForge;

TEST_CASE("Project settings keep the input actions asset", "[project][input]")
{
    const Tests::TemporaryDirectory directory;
    const fs::path file = directory / ProjectSettings::FileName;

    ProjectSettings settings;
    settings.Name = "Game";
    settings.InputActions = UUID(1234);
    Tests::RequireSuccess(settings.Save(file));

    const Result<ProjectSettings> loaded = ProjectSettings::Load(file);
    REQUIRE(loaded.has_value());
    CHECK(loaded->InputActions == UUID(1234));
}

TEST_CASE("Older project files load without input actions", "[project][input]")
{
    const Tests::TemporaryDirectory directory;
    const fs::path file = directory / ProjectSettings::FileName;
    Tests::WriteTextFile(file, R"({ "version": 1, "name": "Game" })");

    const Result<ProjectSettings> loaded = ProjectSettings::Load(file);
    REQUIRE(loaded.has_value());
    CHECK_FALSE(loaded->InputActions.IsSet());
}

TEST_CASE("Project settings keep every shadow setting", "[project][renderer]")
{
    const Tests::TemporaryDirectory directory;
    const fs::path file = directory / ProjectSettings::FileName;

    ProjectSettings settings;
    settings.Shadows.Distance = 75.0f;
    settings.Shadows.CascadeCount = 2;
    settings.Shadows.Resolution = 4096;
    settings.Shadows.LocalResolution = 4096;
    Tests::RequireSuccess(settings.Save(file));

    const Result<ProjectSettings> loaded = ProjectSettings::Load(file);
    REQUIRE(loaded.has_value());
    CHECK(loaded->Shadows == settings.Shadows);
}

TEST_CASE("Project settings keep vsync", "[project][renderer]")
{
    const Tests::TemporaryDirectory directory;
    const fs::path file = directory / ProjectSettings::FileName;

    ProjectSettings settings;
    settings.VSync = false;
    Tests::RequireSuccess(settings.Save(file));

    const Result<ProjectSettings> loaded = ProjectSettings::Load(file);
    REQUIRE(loaded.has_value());
    CHECK_FALSE(loaded->VSync);
}

TEST_CASE("Older project files load with vsync on", "[project][renderer]")
{
    const Tests::TemporaryDirectory directory;
    const fs::path file = directory / ProjectSettings::FileName;
    Tests::WriteTextFile(file, R"({ "version": 1, "name": "Game", "window": { "width": 800, "height": 600 } })");

    const Result<ProjectSettings> loaded = ProjectSettings::Load(file);
    REQUIRE(loaded.has_value());
    CHECK(loaded->VSync);
}

TEST_CASE("Project settings keep the render pipeline asset", "[project][renderer]")
{
    const Tests::TemporaryDirectory directory;
    const fs::path file = directory / ProjectSettings::FileName;

    ProjectSettings settings;
    settings.RenderPipeline = UUID(4321);
    Tests::RequireSuccess(settings.Save(file));

    const Result<ProjectSettings> loaded = ProjectSettings::Load(file);
    REQUIRE(loaded.has_value());
    CHECK(loaded->RenderPipeline == UUID(4321));
}
