#include "Editor/FuzzyMatch.h"

#include <algorithm>
#include <cctype>

namespace ByteForge
{
    namespace
    {
        constexpr i32 MatchScore       = 1;
        constexpr i32 WordStartBonus   = 8;
        constexpr i32 ConsecutiveBonus = 6;
        constexpr usize MaxGapPenalty  = 4;

        char Lower(const char c)
        {
            return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }

        bool IsSeparator(const char c)
        {
            return c == ' ' || c == ':' || c == '/' || c == '\\' || c == '_' || c == '-' || c == '.' ||
                   c == '(' || c == '\'';
        }

        bool IsWordStart(const std::string_view text, const usize index)
        {
            if (index == 0)
                return true;

            const auto previous = static_cast<unsigned char>(text[index - 1]);
            const auto current = static_cast<unsigned char>(text[index]);
            return IsSeparator(static_cast<char>(previous)) || (std::islower(previous) && std::isupper(current));
        }

        bool MatchesRest(const std::string_view pattern, usize patternIndex, const std::string_view text, usize textIndex)
        {
            for (; patternIndex < pattern.size(); ++patternIndex)
            {
                if (pattern[patternIndex] == ' ') continue;

                const char wanted = Lower(pattern[patternIndex]);
                while (textIndex < text.size() && Lower(text[textIndex]) != wanted)
                    ++textIndex;

                if (textIndex == text.size())
                    return false;
                ++textIndex;
            }
            return true;
        }
    }

    std::optional<FuzzyMatch> MatchFuzzy(const std::string_view pattern, const std::string_view text)
    {
        if (!MatchesRest(pattern, 0, text, 0))
            return std::nullopt;

        FuzzyMatch match;
        usize textIndex = 0;
        std::optional<usize> previous;

        for (usize patternIndex = 0; patternIndex < pattern.size(); ++patternIndex)
        {
            if (pattern[patternIndex] == ' ') continue;
            const char wanted = Lower(pattern[patternIndex]);

            usize position = textIndex;
            while (Lower(text[position]) != wanted)
                ++position;

            const bool consecutive = previous && position == *previous + 1;
            if (!consecutive && !IsWordStart(text, position))
            {
                for (usize candidate = position + 1; candidate < text.size(); ++candidate)
                {
                    if (Lower(text[candidate]) == wanted && IsWordStart(text, candidate) &&
                        MatchesRest(pattern, patternIndex + 1, text, candidate + 1))
                    {
                        position = candidate;
                        break;
                    }
                }
            }

            i32 score = MatchScore;
            if (IsWordStart(text, position))
                score += WordStartBonus;

            if (previous && position == *previous + 1)
                score += ConsecutiveBonus;
            else
            {
                const usize gap = previous ? position - *previous - 1 : position;
                score -= static_cast<i32>(std::min(gap, MaxGapPenalty));
            }

            match.Score += score;
            match.Positions.push_back(position);
            previous = position;
            textIndex = position + 1;
        }

        return match;
    }
}
