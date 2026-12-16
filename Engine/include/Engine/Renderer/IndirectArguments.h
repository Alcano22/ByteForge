#pragma once

#include "Engine/Core/Core.h"

namespace ByteForge
{
    struct DispatchIndirectArgs
    {
        u32 X = 0;
        u32 Y = 1;
        u32 Z = 1;
    };
    static_assert(sizeof(DispatchIndirectArgs) == 12);

    struct DrawIndirectArgs
    {
        u32 VertexCount = 0;
        u32 InstanceCount = 0;
        u32 FirstVertex = 0;
        u32 FirstInstance = 0;
    };
    static_assert(sizeof(DrawIndirectArgs) == 16);

    struct DrawIndexedIndirectArgs
    {
        u32 IndexCount = 0;
        u32 InstanceCount = 0;
        u32 FirstIndex = 0;
        i32 VertexOffset = 0;
        u32 FirstInstance = 0;
    };
    static_assert(sizeof(DrawIndexedIndirectArgs) == 20);
}
