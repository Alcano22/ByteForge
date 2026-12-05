#pragma once

#include "Engine/Core/Core.h"

#include <glm/glm.hpp>

namespace ByteForge
{
    inline constexpr u32 JitterSequenceLength = 8;

    [[nodiscard]] BYTEFORGE_API f32 Halton(u32 index, u32 base);

    [[nodiscard]] BYTEFORGE_API glm::vec2 GetTemporalJitter(u64 frame);
}
