#pragma once

#include "Engine/Core/Core.h"

namespace ByteForge
{
    enum class Tonemapper : u8
    {
        None,
        ACES
    };

    enum class AntiAliasingMode : u8
    {
        None,
        FXAA,
        TAA
    };

    struct TonemapSettings
    {
        Tonemapper Mode = Tonemapper::ACES;
        f32 Exposure = 0.0f;

        AntiAliasingMode AntiAliasing = AntiAliasingMode::FXAA;
        f32 Sharpness = 0.5f;
    };
}
