#include <Engine/Assets/ParticleSystem.h>

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

#include <limits>

using namespace ByteForge;

TEST_CASE("A particle system survives a JSON round trip", "[assets][particles]")
{
    ParticleSystemData data;
    data.Duration = 2.5f;
    data.Looping = false;
    data.MaxParticles = 500;
    data.Space = ParticleSpace::Local;
    data.Bursts = { { .Time = 0.0f, .Count = 30 }, { .Time = 1.0f, .Count = 5 } };
    data.Shape = { .Shape = ParticleShape::Box, .Radius = 1.0f, .Angle = 10.0f, .BoxSize = { 2.0f, 1.0f, 3.0f } };
    data.Speed = { -1.0f, 4.0f };
    data.StartColor = { 1.0f, 0.5f, 0.25f, 0.8f };
    data.GravityScale = 1.0f;
    data.ColorOverLifetime = ColorGradient({ { .Time = 0.0f, .Color = glm::vec4(1.0f) },
                                             { .Time = 1.0f, .Color = { 1.0f, 0.0f, 0.0f, 0.0f } } });
    data.SizeOverLifetime = FloatCurve({ { .Time = 0.0f, .Value = 0.0f }, { .Time = 1.0f, .Value = 2.0f } });
    data.Texture = UUID(0x1234);
    data.Blend = ParticleBlend::Alpha;
    data.FlipbookColumns = 4;
    data.FlipbookRows = 2;

    const Result<ParticleSystemData> parsed = ParseParticleSystem(SerializeParticleSystem(data));
    REQUIRE(parsed);
    CHECK(*parsed == data);
}

TEST_CASE("Missing particle settings fall back to their defaults", "[assets][particles]")
{
    const Result<ParticleSystemData> parsed = ParseParticleSystem(nlohmann::json::object());
    REQUIRE(parsed);
    CHECK(*parsed == ParticleSystemData{});

    CHECK_FALSE(ParseParticleSystem(nlohmann::json::array()));
}

TEST_CASE("Unusable particle settings are repaired", "[assets][particles]")
{
    ParticleSystemData data;
    data.Duration = -1.0f;
    data.MaxParticles = 0;
    data.Lifetime = { 3.0f, -2.0f };
    data.Size = { -1.0f, -0.5f };
    data.Drag = std::numeric_limits<f32>::quiet_NaN();
    data.Shape.Angle = 120.0f;
    data.FlipbookColumns = 0;
    data.Bursts = { { .Time = 99.0f, .Count = 5000 } };

    const ParticleSystemData repaired = SanitizeParticleSystem(data);
    CHECK(repaired.Duration > 0.0f);
    CHECK(repaired.MaxParticles == 1);
    CHECK(repaired.Lifetime.Min > 0.0f);
    CHECK(repaired.Lifetime.Min <= repaired.Lifetime.Max);
    CHECK(repaired.Size.Min == 0.0f);
    CHECK(repaired.Size.Max == 0.0f);
    CHECK(repaired.Drag == 0.0f);
    CHECK(repaired.Shape.Angle == 90.0f);
    CHECK(repaired.FlipbookColumns == 1);
    CHECK(repaired.Bursts[0].Time == repaired.Duration);
    CHECK(repaired.Bursts[0].Count == repaired.MaxParticles);
}
