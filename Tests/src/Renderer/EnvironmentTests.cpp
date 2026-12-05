#include <Engine/Renderer/Environment.h>
#include <Engine/Renderer/ImageDecoder.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <limits>
#include <string>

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

TEST_CASE("Equirect mapping goes there and back", "[renderer][environment]")
{
    for (const glm::vec3& direction : { glm::vec3(0, 0, -1), glm::vec3(1, 0, 0), glm::normalize(glm::vec3(-1, 0.5f, 1)),
                                        glm::normalize(glm::vec3(0.3f, -0.8f, -0.2f)) })
        CheckNear(EquirectDirection(EquirectUV(direction)), direction, 1e-5);

    CheckNear(glm::vec3(EquirectUV({ 0.0f, 0.0f, -1.0f }), 0.0f), { 0.5f, 0.5f, 0.0f }, 1e-6);
    CHECK_THAT(EquirectUV({ 0.0f, 1.0f, 0.0f }).y, WithinAbs(0.0, 1e-6));
}

TEST_CASE("A uniform environment map lights every side with its radiance", "[renderer][environment]")
{
    const EnvironmentImage image{ .Width = 64, .Height = 32,
                                  .Pixels = std::vector<glm::vec3>(64 * 32, glm::vec3(0.5f, 1.0f, 2.0f)) };
    const AmbientSH ambient = ProjectAmbient(image, 37.0f, 2.0f);

    for (const glm::vec3& normal : { glm::vec3(0, 1, 0), glm::vec3(0, -1, 0), glm::vec3(0, 0, 1) })
        CheckNear(EvaluateAmbient(ambient, normal), { 1.0f, 2.0f, 4.0f }, 5e-3);
}

TEST_CASE("Rotating the environment map turns its light", "[renderer][environment]")
{
    EnvironmentImage image{ .Width = 64, .Height = 32, .Pixels = std::vector<glm::vec3>(64 * 32, glm::vec3(0.0f)) };
    for (u32 y = 0; y < image.Height; ++y)
        for (u32 x = 0; x < image.Width / 2; ++x)
            image.Pixels[y * image.Width + x] = glm::vec3(1.0f);

    const AmbientSH unrotated = ProjectAmbient(image, 0.0f, 1.0f);
    CHECK(EvaluateAmbient(unrotated, { -1.0f, 0.0f, 0.0f }).r > EvaluateAmbient(unrotated, { 1.0f, 0.0f, 0.0f }).r);

    const AmbientSH turned = ProjectAmbient(image, 180.0f, 1.0f);
    CHECK(EvaluateAmbient(turned, { 1.0f, 0.0f, 0.0f }).r > EvaluateAmbient(turned, { -1.0f, 0.0f, 0.0f }).r);
}

TEST_CASE("Environment images are scaled down with a box filter", "[renderer][environment]")
{
    const EnvironmentImage image{ .Width = 4, .Height = 2, .Pixels = {
        glm::vec3(1.0f), glm::vec3(3.0f), glm::vec3(0.0f), glm::vec3(0.0f),
        glm::vec3(1.0f), glm::vec3(3.0f), glm::vec3(4.0f), glm::vec3(4.0f)
    } };

    const EnvironmentImage small = DownsampleEnvironment(image, 2);
    REQUIRE(small.Width == 2);
    REQUIRE(small.Height == 1);
    CheckNear(small.Pixels[0], glm::vec3(2.0f), 1e-6);
    CheckNear(small.Pixels[1], glm::vec3(2.0f), 1e-6);

    CHECK(DownsampleEnvironment(image, 8).Width == 4);
}

TEST_CASE("Radiance HDR files decode to linear floats", "[renderer][environment]")
{
    std::string file = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 1 +X 2\n";
    for (const char byte : { '\x80', '\x80', '\x80', '\x81', '\x80', '\x80', '\x80', '\x82' })
        file.push_back(byte);

    const Result<EnvironmentImage> image = DecodeHdrImage(std::as_bytes(std::span(file.data(), file.size())), "test");
    REQUIRE(image.has_value());
    REQUIRE(image->Width == 2);
    REQUIRE(image->Height == 1);
    CheckNear(image->Pixels[0], glm::vec3(1.0f), 1e-6);
    CheckNear(image->Pixels[1], glm::vec3(2.0f), 1e-6);

    const std::string png = "\x89PNG not really";
    CHECK_FALSE(DecodeHdrImage(std::as_bytes(std::span(png.data(), png.size())), "png").has_value());
}

TEST_CASE("The BRDF lookup table reflects everything for smooth surfaces seen head on", "[renderer][environment]")
{
    constexpr u32 size = 16;
    const std::vector<glm::vec2> lut = ComputeBrdfLut(size, 256);
    REQUIRE(lut.size() == size * size);

    const glm::vec2 headOn = lut[size - 1];
    CHECK_THAT(headOn.x, WithinAbs(1.0, 0.05));
    CHECK_THAT(headOn.y, WithinAbs(0.0, 0.02));
}

TEST_CASE("The BRDF lookup table stays energy conserving", "[renderer][environment]")
{
    constexpr u32 size = 16;
    const std::vector<glm::vec2> lut = ComputeBrdfLut(size, 256);

    for (const glm::vec2& value : lut)
    {
        CHECK(value.x >= 0.0f);
        CHECK(value.y >= 0.0f);
        CHECK(value.x + value.y <= 1.05f);
    }

    const glm::vec2 roughGrazing = lut[(size - 1) * size];
    const glm::vec2 smoothHeadOn = lut[size - 1];
    CHECK(roughGrazing.x + roughGrazing.y < smoothHeadOn.x + smoothHeadOn.y);
}

TEST_CASE("An empty BRDF lookup table is empty", "[renderer][environment]")
{
    CHECK(ComputeBrdfLut(0, 64).empty());
    CHECK(ComputeBrdfLut(4, 0) == std::vector<glm::vec2>(16, glm::vec2(0.0f)));
}
