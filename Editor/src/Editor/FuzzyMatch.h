#pragma once

#include <Engine/Core/Core.h>

#include <optional>
#include <string_view>
#include <vector>

namespace ByteForge
{
    struct FuzzyMatch
    {
        i32 Score = 0;
        std::vector<usize> Positions;
    };

    [[nodiscard]] std::optional<FuzzyMatch> MatchFuzzy(std::string_view pattern, std::string_view text);
}
