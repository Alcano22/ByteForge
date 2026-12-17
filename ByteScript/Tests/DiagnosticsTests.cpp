#include "ByteScript/Diagnostics.h"

#include <catch2/catch_test_macros.hpp>

using namespace ByteScript;

TEST_CASE("DiagnosticBag counts only errors", "[Diagnostics]")
{
    DiagnosticBag bag;
    REQUIRE_FALSE(bag.HasErrors());

    bag.Warning({ 0, 1, 1 }, 1, "unused variable");
    REQUIRE_FALSE(bag.HasErrors());

    bag.Error({ 4, 1, 5 }, 3, "unexpected token");
    REQUIRE(bag.HasErrors());
    REQUIRE(bag.ErrorCount() == 1);
    REQUIRE(bag.All().size() == 2);
}

TEST_CASE("DiagnosticBag formats file, line and column", "[Diagnostics]")
{
    DiagnosticBag bag;
    bag.Error({ 20, 3, 7 }, 1, "expected ')'");

    REQUIRE(DiagnosticBag::Format(bag.All().front(), "Player.bs") == "Player.bs:3:7: error: expected ')'");
}
