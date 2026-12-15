#pragma once

#include "Engine/Core/Core.h"

#include <array>

namespace ByteForge
{
    struct DispatchSize
    {
        u32 X = 1;
        u32 Y = 1;
        u32 Z = 1;
    };

    [[nodiscard]] constexpr DispatchSize GroupsForThreads(const DispatchSize& threads,
                                                          const std::array<u32, 3>& workgroupSize)
    {
        return {
            (threads.X + workgroupSize[0] - 1) / workgroupSize[0],
            (threads.Y + workgroupSize[1] - 1) / workgroupSize[1],
            (threads.Z + workgroupSize[2] - 1) / workgroupSize[2]
        };
    }
}
