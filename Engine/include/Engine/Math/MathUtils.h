#pragma once

#include "Engine/Core/Core.h"

#include <glm/glm.hpp>

#include <cmath>

namespace ByteForge
{
    inline constexpr f32 DivisionEpsilon = 1e-6f;

    [[nodiscard]] inline f32 SafeDivide(const f32 value, const f32 divisor, const f32 fallback)
    {
        return std::abs(divisor) < DivisionEpsilon ? fallback : value / divisor;
    }

    [[nodiscard]] inline f32 FiniteOr(const f32 value, const f32 fallback)
    {
        return std::isfinite(value) ? value : fallback;
    }

    template<glm::length_t L, typename T, glm::qualifier Q>
    [[nodiscard]] bool IsFinite(const glm::vec<L, T, Q>& v)
    {
        for (glm::length_t i = 0; i < L; ++i)
        {
            if (!std::isfinite(v[i]))
                return false;
        }
        return true;
    }

    [[nodiscard]] inline glm::vec3 NormalizedOr(const glm::vec3& direction, const glm::vec3& fallback)
    {
        const f32 length = glm::length(direction);
        return std::isfinite(length) && length > 0.0f ? direction / length : fallback;
    }
}
