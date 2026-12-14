#pragma once

#include "Engine/Core/Core.h"

#include <cstddef>
#include <span>
#include <vector>

namespace ByteForge
{
    [[nodiscard]] BYTEFORGE_API Result<std::vector<std::byte>> EncodePng(u32 width, u32 height,
                                                                         std::span<const std::byte> rgba);
}
