#include <Engine/Renderer/Light3D.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

using namespace ByteForge;
using Catch::Matchers::WithinAbs;

namespace
{
    constexpr f64 Epsilon = 1e-5;
    constexpr glm::vec3 Origin{ 0.0f };

    PreparedLights3D Prepare(const std::vector<Light3D>& lights, const bool linearColors = false)
    {
        return PrepareLights3D(lights, Origin, linearColors);
    }

    void CheckNear(const glm::vec3& actual, const glm::vec3& expected)
    {
        CHECK_THAT(actual.x, WithinAbs(expected.x, Epsilon));
        CHECK_THAT(actual.y, WithinAbs(expected.y, Epsilon));
        CHECK_THAT(actual.z, WithinAbs(expected.z, Epsilon));
    }
}

TEST_CASE("Directional lights get a normalized direction", "[renderer][light3d]")
{
    const PreparedLights3D prepared = Prepare({
        { .Type = Light3DType::Directional, .Direction = { 0.0f, -2.0f, 0.0f }, .Intensity = 2.0f },
        { .Type = Light3DType::Directional, .Direction = glm::vec3(0.0f) }
    });

    REQUIRE(prepared.Directional.size() == 2);
    CheckNear(prepared.Directional[0].Direction, { 0.0f, -1.0f, 0.0f });
    CheckNear(prepared.Directional[0].Color, { 2.0f, 2.0f, 2.0f });
    CheckNear(prepared.Directional[1].Direction, { 0.0f, -1.0f, 0.0f });
}

TEST_CASE("Point lights shine in every direction", "[renderer][light3d]")
{
    const PreparedLights3D prepared = Prepare({ { .Type = Light3DType::Point, .Position = { 1.0f, 2.0f, 3.0f }, .Range = 4.0f } });

    REQUIRE(prepared.Lights.size() == 1);
    const SceneLight3D& light = prepared.Lights[0];
    CheckNear(light.Position, { 1.0f, 2.0f, 3.0f });
    CHECK(light.Range == 4.0f);
    CHECK(light.CosOuter < -1.0f);
    CHECK(light.CosInner < -1.0f);
}

TEST_CASE("Spot cones turn into half-angle cosines", "[renderer][light3d]")
{
    const PreparedLights3D prepared = Prepare({ {
        .Type       = Light3DType::Spot,
        .Direction  = { 0.0f, 0.0f, -3.0f },
        .InnerAngle = glm::radians(60.0f),
        .OuterAngle = glm::radians(90.0f)
    } });

    REQUIRE(prepared.Lights.size() == 1);
    const SceneLight3D& light = prepared.Lights[0];
    CheckNear(light.Direction, { 0.0f, 0.0f, -1.0f });
    CHECK_THAT(light.CosOuter, WithinAbs(std::cos(glm::radians(45.0f)), Epsilon));
    CHECK_THAT(light.CosInner, WithinAbs(std::cos(glm::radians(30.0f)), Epsilon));
}

TEST_CASE("A spot with equal angles still has a fade", "[renderer][light3d]")
{
    const PreparedLights3D prepared = Prepare({ {
        .Type = Light3DType::Spot, .InnerAngle = glm::radians(40.0f), .OuterAngle = glm::radians(40.0f)
    } });

    REQUIRE(prepared.Lights.size() == 1);
    CHECK(prepared.Lights[0].CosInner > prepared.Lights[0].CosOuter);
}

TEST_CASE("Broken and dark lights are left out", "[renderer][light3d]")
{
    const f32 nan = std::numeric_limits<f32>::quiet_NaN();

    const PreparedLights3D prepared = Prepare({
        { .Type = Light3DType::Point, .Intensity = 0.0f },
        { .Type = Light3DType::Point, .Range = 0.0f },
        { .Type = Light3DType::Point, .Position = { nan, 0.0f, 0.0f } },
        { .Type = Light3DType::Directional, .Color = { nan, 1.0f, 1.0f } }
    });

    CHECK(prepared.Lights.empty());
    CHECK(prepared.Directional.empty());
}

TEST_CASE("Light colors follow the target's color space", "[renderer][light3d]")
{
    const std::vector<Light3D> lights{ { .Type = Light3DType::Directional, .Color = glm::vec3(0.5f) } };

    CHECK_THAT(Prepare(lights, false).Directional[0].Color.r, WithinAbs(0.5, Epsilon));
    CHECK_THAT(Prepare(lights, true).Directional[0].Color.r, WithinAbs(0.214, 1e-3));
}

TEST_CASE("Over the limits the nearest lights and the brightest suns stay", "[renderer][light3d]")
{
    std::vector<Light3D> lights;
    for (u32 i = 0; i < MaxLights3D + 6; ++i)
        lights.push_back({ .Type = Light3DType::Point, .Position = { static_cast<f32>(i), 0.0f, 0.0f }, .Range = 0.5f });

    for (u32 i = 1; i <= MaxDirectionalLights + 1; ++i)
        lights.push_back({ .Type = Light3DType::Directional, .Intensity = static_cast<f32>(i) });

    const PreparedLights3D prepared = Prepare(lights);

    CHECK(prepared.Lights.size() == MaxLights3D);
    CHECK(prepared.Dropped == 6);
    const auto farthest = std::ranges::max(prepared.Lights, {}, [](const SceneLight3D& light) { return light.Position.x; });
    CHECK(farthest.Position.x == static_cast<f32>(MaxLights3D - 1));

    CHECK(prepared.Directional.size() == MaxDirectionalLights);
    CHECK(prepared.DroppedDirectional == 1);
    for (const SceneDirectionalLight& light : prepared.Directional)
        CHECK(light.Color.r > 1.5f);
}

TEST_CASE("Only the brightest shadow casting directional light keeps its shadows", "[renderer][light3d][shadows]")
{
    const std::vector<Light3D> lights{
        { .Type = Light3DType::Directional, .Intensity = 1.0f, .CastShadows = true },
        { .Type = Light3DType::Directional, .Intensity = 3.0f, .CastShadows = true },
        { .Type = Light3DType::Directional, .Intensity = 5.0f, .CastShadows = false }
    };

    const PreparedLights3D prepared = PrepareLights3D(lights, glm::vec3(0.0f), false);
    REQUIRE(prepared.Directional.size() == 3);

    usize casting = 0;
    for (const SceneDirectionalLight& light : prepared.Directional)
    {
        if (!light.CastsShadows) continue;
        ++casting;
        CHECK_THAT(light.Color.r, WithinAbs(3.0, 1e-5));
    }
    CHECK(casting == 1);
}
