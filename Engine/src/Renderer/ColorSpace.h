

#pragma once

#include "Engine/Core/Core.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

namespace ByteForge
{
    [[nodiscard]] inline f32 SrgbToLinear(const f32 channel)
    {
        return channel <= 0.04045f ? channel / 12.92f : std::pow((channel + 0.055f) / 1.055f, 2.4f);
    }

    [[nodiscard]] inline glm::vec4 SrgbToLinear(const glm::vec4& color)
    {
        return { SrgbToLinear(color.r), SrgbToLinear(color.g), SrgbToLinear(color.b), color.a };
    }

    [[nodiscard]] inline f32 LinearToSrgb(const f32 channel)
    {
        return channel <= 0.0031308f ? channel * 12.92f : 1.055f * std::pow(channel, 1.0f / 2.4f) - 0.055f;
    }

    [[nodiscard]] inline glm::vec4 LinearToSrgb(const glm::vec4& color)
    {
        return { LinearToSrgb(color.r), LinearToSrgb(color.g), LinearToSrgb(color.b), color.a };
    }

    [[nodiscard]] inline glm::vec3 ToTargetColorSpace(const glm::vec3& color, const bool linearColors)
    {
        glm::vec3 clean;
        for (glm::length_t i = 0; i < 3; ++i)
            clean[i] = std::isfinite(color[i]) ? std::max(color[i], 0.0f) : 0.0f;

        if (!linearColors)
            return clean;

        return { SrgbToLinear(clean.r), SrgbToLinear(clean.g), SrgbToLinear(clean.b) };
    }
}
