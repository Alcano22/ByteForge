#include <Engine/Renderer/ShadowCascades.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>

using namespace ByteForge;
using Catch::Matchers::WithinAbs;

namespace
{
    constexpr f32 FieldOfView = 60.0f;
    constexpr f32 Aspect = 16.0f / 9.0f;

    glm::mat4 CameraAt(const glm::vec3& position)
    {
        const glm::mat4 projection = glm::perspective(glm::radians(FieldOfView), Aspect, 0.1f, 1000.0f);
        const glm::mat4 view = glm::lookAt(position, position + glm::vec3(0.0f, 0.0f, -1.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        return projection * view;
    }

    ShadowCascadeSet Compute(const glm::vec3& position)
    {
        return ComputeShadowCascades({
            .CameraViewProjection = CameraAt(position),
            .CameraPosition       = position,
            .LightDirection       = glm::normalize(glm::vec3(-0.3f, -1.0f, -0.2f)),
            .Settings             = { .Distance = 50.0f, .CascadeCount = 4, .Resolution = 2048 }
        });
    }

    bool Inside(const glm::mat4& viewProjection, const glm::vec3& point)
    {
        const glm::vec4 clip = viewProjection * glm::vec4(point, 1.0f);
        const glm::vec3 ndc = glm::vec3(clip) / clip.w;
        return std::abs(ndc.x) <= 1.0f && std::abs(ndc.y) <= 1.0f && ndc.z >= 0.0f && ndc.z <= 1.0f;
    }
}

TEST_CASE("Shadow cascades split the shadow distance front to back", "[renderer][shadows]")
{
    const ShadowCascadeSet set = Compute({ 0.0f, 2.0f, 0.0f });
    REQUIRE(set.Cascades.size() == 4);
    CHECK_THAT(set.Distance, WithinAbs(50.0, 1e-3));
    CHECK_THAT(set.Cascades.back().FarDepth, WithinAbs(50.0, 1e-3));

    for (usize i = 1; i < set.Cascades.size(); ++i)
    {
        CHECK(set.Cascades[i].FarDepth > set.Cascades[i - 1].FarDepth);
        CHECK(set.Cascades[i].TexelSize >= set.Cascades[i - 1].TexelSize);
    }
}

TEST_CASE("Every cascade covers the corners of its slice", "[renderer][shadows]")
{
    const glm::vec3 position(0.0f, 2.0f, 0.0f);
    const ShadowCascadeSet set = Compute(position);
    const f32 tangent = std::tan(glm::radians(FieldOfView) * 0.5f);

    for (const ShadowCascade& cascade : set.Cascades)
    {
        const f32 depth = cascade.FarDepth * 0.999f;
        const glm::vec3 center = position + glm::vec3(0.0f, 0.0f, -depth);
        const glm::vec3 corner = center + glm::vec3(depth * tangent * Aspect, depth * tangent, 0.0f);

        CHECK(Inside(cascade.ViewProjection, center));
        CHECK(Inside(cascade.ViewProjection, corner));
    }
}

TEST_CASE("Moving the camera keeps shadow texels in place", "[renderer][shadows]")
{
    const ShadowCascadeSet a = Compute({ 0.0f, 2.0f, 0.0f });
    const ShadowCascadeSet b = Compute({ 0.37f, 2.0f, -0.81f });

    REQUIRE(a.Cascades[0].TexelSize == b.Cascades[0].TexelSize);

    const glm::vec4 point(3.0f, 0.0f, -4.0f, 1.0f);
    const glm::vec2 texelA = glm::vec2(a.Cascades[0].ViewProjection * point) * 1024.0f;
    const glm::vec2 texelB = glm::vec2(b.Cascades[0].ViewProjection * point) * 1024.0f;
    const glm::vec2 difference = texelA - texelB;

    CHECK_THAT(difference.x - std::round(difference.x), WithinAbs(0.0, 0.02));
    CHECK_THAT(difference.y - std::round(difference.y), WithinAbs(0.0, 0.02));
}

TEST_CASE("Casters behind the cascade extend its depth range", "[renderer][shadows]")
{
    const glm::vec3 position(0.0f, 2.0f, 0.0f);
    const glm::vec3 light(0.0f, -1.0f, 0.0f);

    const ShadowCascadeSet plain = ComputeShadowCascades({ .CameraViewProjection = CameraAt(position),
                                                           .CameraPosition = position, .LightDirection = light });
    const ShadowCascadeSet tall = ComputeShadowCascades({ .CameraViewProjection = CameraAt(position),
                                                          .CameraPosition = position, .LightDirection = light,
                                                          .CasterMinDepth = -200.0f });

    CHECK(tall.Cascades[0].DepthRange > plain.Cascades[0].DepthRange + 150.0f);
}

TEST_CASE("Shadow settings are kept in range", "[renderer][shadows]")
{
    const ShadowSettings wild{ .Distance = -5.0f, .CascadeCount = 9, .Resolution = 3000 };
    const ShadowSettings sanitized = wild.Sanitized();
    CHECK(sanitized.Distance == ShadowSettings::MinDistance);
    CHECK(sanitized.CascadeCount == ShadowSettings::MaxCascades);
    CHECK(sanitized.Resolution == 2048);
}
