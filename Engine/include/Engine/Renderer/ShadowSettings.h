#pragma once

#include "Engine/Core/Core.h"

#include <algorithm>
#include <bit>
#include <cmath>

namespace ByteForge
{
    struct ShadowSettings
    {
        static constexpr f32 MinDistance        = 1.0f;
        static constexpr f32 MaxDistance        = 10000.0f;
        static constexpr u32 MaxCascades        = 4;
        static constexpr u32 MinResolution      = 256;
        static constexpr u32 MaxResolution      = 8192;
        static constexpr u32 MinLocalResolution = 1024;
        static constexpr u32 MaxLocalResolution = 8192;

        f32 Distance = 50.0f;
        u32 CascadeCount = 4;
        u32 Resolution = 2048;
        u32 LocalResolution = 2048;

        bool operator==(const ShadowSettings&) const = default;

        [[nodiscard]] ShadowSettings Sanitized() const
        {
            ShadowSettings sanitized = *this;
            sanitized.Distance = std::isfinite(Distance) ? std::clamp(Distance, MinDistance, MaxDistance) : 50.0f;
            sanitized.CascadeCount = std::clamp(CascadeCount, 1u, MaxCascades);
            sanitized.Resolution = std::bit_floor(std::clamp(Resolution, MinResolution, MaxResolution));
            sanitized.LocalResolution = std::bit_floor(std::clamp(LocalResolution,
                                                                  MinLocalResolution, MaxLocalResolution));
            return sanitized;
        }
    };
}
