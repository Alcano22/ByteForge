#pragma once

#include "Engine/Core/Core.h"

namespace ByteForge
{
    enum class Tonemapper : u8
    {
        None,
        ACES
    };

    struct TonemapSettings
    {
        Tonemapper Mode = Tonemapper::ACES;

        f32 Exposure = 0.0f;
    };
}
