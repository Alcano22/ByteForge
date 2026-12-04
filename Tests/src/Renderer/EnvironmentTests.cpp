#include <Engine/Renderer/Environment.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <limits>

using namespace ByteForge;
using Catch::Matchers::WithinAbs;

namespace
{
    void CheckNear(const glm::vec3& actual, const glm::vec3& expected, const f64 epsilon = 2e-3)
    {
        CHECK_THAT(actual.x, WithinAbs(expected.x, epsilon));
        CHECK_THAT(actual.y, WithinAbs(expected.y, epsilon));
        CHECK_THAT(actual.z, WithinAbs(expected.z, epsilon));
    }
}

TEST_CASE("A color environment lights every side with exactly its color", "[renderer][environment]")
{
    const EnvironmentSettings settings{ .Mode = EnvironmentMode::Color, .Color = { 0.2f, 0.4f, 0.6f } };
    const AmbientSH ambient = ProjectAmbient(PrepareSkyGradient(settings, false));

    for (const glm::vec3& normal : { glm::vec3(0, 1, 0), glm::vec3(0, -1, 0), glm::vec3(1, 0, 0),
                                     glm::normalize(glm::vec3(1, 1, -1)) })
        CheckNear(EvaluateAmbient(ambient, normal), { 0.2f, 0.4f, 0.6f });
}

TEST_CASE("The procedural sky is brighter from above than from below", "[renderer][environment]")
{
    EnvironmentSettings settings;
    settings.Sky.SkyColor = glm::vec3(1.0f);
    settings.Sky.HorizonColor = glm::vec3(0.5f);
    settings.Sky.GroundColor = glm::vec3(0.0f);

    const AmbientSH ambient = ProjectAmbient(PrepareSkyGradient(settings, false));
    const glm::vec3 up = EvaluateAmbient(ambient, { 0.0f, 1.0f, 0.0f });
    const glm::vec3 side = EvaluateAmbient(ambient, { 1.0f, 0.0f, 0.0f });
    const glm::vec3 down = EvaluateAmbient(ambient, { 0.0f, -1.0f, 0.0f });

    CHECK(up.r > side.r);
    CHECK(side.r > down.r);
    CHECK(down.r >= 0.0f);
}

TEST_CASE("The sky gradient meets at the horizon", "[renderer][environment]")
{
    const SkyGradient sky{ .Sky = glm::vec3(1.0f), .Horizon = glm::vec3(0.5f), .Ground = glm::vec3(0.0f) };

    CheckNear(EvaluateSkyGradient(sky, { 1.0f, 0.0f, 0.0f }), glm::vec3(0.5f), 1e-6);
    CheckNear(EvaluateSkyGradient(sky, { 0.0f, 1.0f, 0.0f }), glm::vec3(1.0f), 1e-6);
    CheckNear(EvaluateSkyGradient(sky, { 0.0f, -1.0f, 0.0f }), glm::vec3(0.0f), 1e-6);
}

TEST_CASE("Environment intensity and color space are applied", "[renderer][environment]")
{
    const EnvironmentSettings settings{ .Mode = EnvironmentMode::Color, .Color = glm::vec3(0.5f), .Intensity = 2.0f };

    CheckNear(PrepareSkyGradient(settings, false).Sky, glm::vec3(1.0f), 1e-6);
    CHECK_THAT(PrepareSkyGradient(settings, true).Sky.r, WithinAbs(2.0 * 0.214, 2e-3));
}

TEST_CASE("Broken environment values turn into darkness, not NaN", "[renderer][environment]")
{
    constexpr f32 nan = std::numeric_limits<f32>::quiet_NaN();
    const EnvironmentSettings settings{ .Mode = EnvironmentMode::Color, .Color = { nan, -1.0f, 0.5f } };

    const SkyGradient sky = PrepareSkyGradient(settings, false);
    CheckNear(sky.Sky, { 0.0f, 0.0f, 0.5f }, 1e-6);

    const EnvironmentSettings dark{ .Intensity = nan };
    CheckNear(PrepareSkyGradient(dark, false).Sky, glm::vec3(0.0f), 1e-6);
}
