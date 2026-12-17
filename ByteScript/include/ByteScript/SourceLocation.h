#pragma once

#include "ByteScript/Core/Types.h"

namespace ByteScript
{
    struct SourceLocation
    {
        u32 Offset = 0;
        u32 Line = 1;
        u32 Column = 1;
    };
}
