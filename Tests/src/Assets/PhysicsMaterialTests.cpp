#include "TestUtilities.h"

#include <Engine/Assets/PhysicsMaterial2D.h>
#include <Engine/Assets/PhysicsMaterial3D.h>

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

#include <limits>

using namespace ByteForge;

TEST_CASE("A 2D physics material survives the round trip through JSON", "[assets][physics]")
{
    const PhysicsMaterial2D material{ .Friction = 0.2f, .Bounciness = 0.8f };

    const Result<PhysicsMaterial2D> parsed = ParsePhysicsMaterial2D(SerializePhysicsMaterial2D(material));

    Tests::RequireSuccess(parsed);
    CHECK(*parsed == material);
}

TEST_CASE("A 3D physics material survives the round trip through JSON", "[assets][physics]")
{
    const PhysicsMaterial3D material{
        .Friction        = 0.3f,
        .Bounciness      = 0.5f,
        .FrictionCombine = PhysicsCombine::Minimum,
        .BounceCombine   = PhysicsCombine::Maximum
    };

    const Result<PhysicsMaterial3D> parsed = ParsePhysicsMaterial3D(SerializePhysicsMaterial3D(material));

    Tests::RequireSuccess(parsed);
    CHECK(*parsed == material);
}

TEST_CASE("Missing values in a physics material fall back to the defaults", "[assets][physics]")
{
    const Result<PhysicsMaterial3D> parsed = ParsePhysicsMaterial3D(nlohmann::json::object());

    Tests::RequireSuccess(parsed);
    CHECK(*parsed == PhysicsMaterial3D{});
}

TEST_CASE("A 3D physics material clamps values it cannot use", "[assets][physics]")
{
    const nlohmann::json json{
        { "friction",        -1.0f },
        { "bounciness",      2.0f },
        { "frictionCombine", "NotACombineMode" }
    };

    const Result<PhysicsMaterial3D> parsed = ParsePhysicsMaterial3D(json);

    Tests::RequireSuccess(parsed);
    CHECK(parsed->Friction == 0.0f);
    CHECK(parsed->Bounciness == 1.0f);
    CHECK(parsed->FrictionCombine == PhysicsCombine::Average);
}

TEST_CASE("A physics material that is no JSON object is rejected", "[assets][physics]")
{
    CHECK_FALSE(ParsePhysicsMaterial2D(nlohmann::json::array()).has_value());
    CHECK_FALSE(ParsePhysicsMaterial3D(nlohmann::json("text")).has_value());
}

TEST_CASE("A physics material with a value of the wrong type is rejected", "[assets][physics]")
{
    CHECK_FALSE(ParsePhysicsMaterial2D(nlohmann::json{ { "friction", "slippery" } }).has_value());
}
