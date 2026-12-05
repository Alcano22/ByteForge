#include <Engine/Renderer/TemporalJitter.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <set>
#include <utility>

using namespace ByteForge;
using Catch::Matchers::WithinAbs;

TEST_CASE("Halton numbers are radical inverses", "[renderer][taa]")
{
    CHECK_THAT(Halton(1, 2), WithinAbs(0.5, 1e-6));
    CHECK_THAT(Halton(2, 2), WithinAbs(0.25, 1e-6));
    CHECK_THAT(Halton(3, 2), WithinAbs(0.75, 1e-6));
    CHECK_THAT(Halton(1, 3), WithinAbs(1.0 / 3.0, 1e-6));
    CHECK_THAT(Halton(2, 3), WithinAbs(2.0 / 3.0, 1e-6));
    CHECK_THAT(Halton(3, 3), WithinAbs(1.0 / 9.0, 1e-6));
}

TEST_CASE("Temporal jitter stays within half a pixel and repeats", "[renderer][taa]")
{
    std::set<std::pair<f32, f32>> positions;
    glm::vec2 sum(0.0f);

    for (u64 frame = 0; frame < JitterSequenceLength; ++frame)
    {
        const glm::vec2 jitter = GetTemporalJitter(frame);
        CHECK(jitter.x >= -0.5f);
        CHECK(jitter.x <= 0.5f);
        CHECK(jitter.y >= -0.5f);
        CHECK(jitter.y <= 0.5f);

        positions.emplace(jitter.x, jitter.y);
        sum += jitter;
    }

    CHECK(positions.size() == JitterSequenceLength);
    CHECK_THAT(sum.x / JitterSequenceLength, WithinAbs(0.0, 0.07));
    CHECK_THAT(sum.y / JitterSequenceLength, WithinAbs(0.0, 0.07));

    CHECK(GetTemporalJitter(3) == GetTemporalJitter(3 + JitterSequenceLength));
}
