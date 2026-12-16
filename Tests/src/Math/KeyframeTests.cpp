#include <Engine/Math/ColorGradient.h>
#include <Engine/Math/FloatCurve.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <nlohmann/json.hpp>

#include <limits>

using namespace ByteForge;
using Catch::Matchers::WithinAbs;

TEST_CASE("A color gradient interpolates between its keys and clamps outside them", "[math][gradient]")
{
    const ColorGradient gradient({
        { .Time = 0.0f, .Color = { 1.0f, 0.0f, 0.0f, 1.0f } },
        { .Time = 1.0f, .Color = { 0.0f, 0.0f, 1.0f, 0.0f } }
    });

    const glm::vec4 middle = gradient.Evaluate(0.5f);
    CHECK_THAT(middle.r, WithinAbs(0.5, 1e-6));
    CHECK_THAT(middle.b, WithinAbs(0.5, 1e-6));
    CHECK_THAT(middle.a, WithinAbs(0.5, 1e-6));

    CHECK(gradient.Evaluate(-1.0f) == glm::vec4(1.0f, 0.0f, 0.0f, 1.0f));
    CHECK(gradient.Evaluate(2.0f) == glm::vec4(0.0f, 0.0f, 1.0f, 0.0f));
    CHECK(gradient.Evaluate(std::numeric_limits<f32>::quiet_NaN()) == glm::vec4(1.0f, 0.0f, 0.0f, 1.0f));
}

TEST_CASE("Gradient keys are clamped to 0..1 and sorted, an empty gradient is white", "[math][gradient]")
{
    const ColorGradient gradient({
        { .Time = 2.0f,  .Color = glm::vec4(0.0f) },
        { .Time = -1.0f, .Color = glm::vec4(1.0f) }
    });

    REQUIRE(gradient.GetKeys().size() == 2);
    CHECK(gradient.GetKeys()[0].Time == 0.0f);
    CHECK(gradient.GetKeys()[1].Time == 1.0f);

    CHECK(ColorGradient(std::vector<ColorGradientKey>{}).Evaluate(0.3f) == glm::vec4(1.0f));
}

TEST_CASE("A float curve interpolates linearly and survives a JSON round trip", "[math][curve]")
{
    const FloatCurve curve({ { .Time = 0.0f, .Value = 2.0f }, { .Time = 0.5f, .Value = 0.0f }, { .Time = 1.0f, .Value = 1.0f } });

    CHECK_THAT(curve.Evaluate(0.25f), WithinAbs(1.0, 1e-6));
    CHECK_THAT(curve.Evaluate(0.75f), WithinAbs(0.5, 1e-6));

    CHECK(ParseFloatCurve(SerializeFloatCurve(curve)) == curve);
    CHECK(ParseColorGradient(nlohmann::json("not a gradient")) == ColorGradient());
}
