#include "Scene/ParticleEmission.h"

#include <catch2/catch_test_macros.hpp>

using namespace ByteForge;

namespace
{
    u32 Run(EmissionState& state, const ParticleSystemData& data, const f32 dt, const u32 steps)
    {
        u32 total = 0;
        for (u32 i = 0; i < steps; ++i)
            total += AdvanceEmission(state, data, dt);
        return total;
    }
}

TEST_CASE("Rate emission carries fractions over between steps", "[scene][particles]")
{
    ParticleSystemData data;
    data.RateOverTime = 10.0f;

    EmissionState state;
    CHECK(Run(state, data, 0.25f, 4) == 10);
    CHECK(Run(state, data, 0.05f, 2) == 1);
}

TEST_CASE("A burst at the start fires once per cycle", "[scene][particles]")
{
    ParticleSystemData data;
    data.RateOverTime = 0.0f;
    data.Duration = 1.0f;
    data.Bursts = { { .Time = 0.0f, .Count = 30 } };

    EmissionState state;
    CHECK(AdvanceEmission(state, data, 0.5f) == 30);
    CHECK(AdvanceEmission(state, data, 0.4f) == 0);
    CHECK(AdvanceEmission(state, data, 0.2f) == 30);
}

TEST_CASE("A non-looping system stops emitting after its duration", "[scene][particles]")
{
    ParticleSystemData data;
    data.Looping = false;
    data.Duration = 1.0f;
    data.RateOverTime = 10.0f;
    data.Bursts = { { .Time = 1.0f, .Count = 5 } };

    EmissionState state;
    CHECK(AdvanceEmission(state, data, 2.0f) == 15);
    CHECK_FALSE(state.Emitting);
    CHECK(AdvanceEmission(state, data, 1.0f) == 0);
}

TEST_CASE("Emission never exceeds the particle pool", "[scene][particles]")
{
    ParticleSystemData data;
    data.MaxParticles = 100;
    data.RateOverTime = 1000.0f;

    EmissionState state;
    CHECK(AdvanceEmission(state, data, 1.0f) == 100);
    CHECK(AdvanceEmission(state, data, -1.0f) == 0);
}
