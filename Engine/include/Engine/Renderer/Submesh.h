#pragma once

#include "Engine/Core/Core.h"

namespace ByteForge
{
    struct Submesh
    {
        u32 First = 0;
        u32 Count = 0;

        [[nodiscard]] bool operator==(const Submesh&) const = default;
    };
}
