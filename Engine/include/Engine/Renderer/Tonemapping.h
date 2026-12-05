#pragma once

#include "Engine/Core/Core.h"

#include <glm/glm.hpp>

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

    struct BloomSettings
    {
        bool Enabled = true;
        f32 Intensity = 0.05f;
        f32 Radius = 0.7f;
        glm::vec3 Tint{ 1.0f };
    };

    struct TonemapSettings
    {
        Tonemapper Mode = Tonemapper::ACES;
        f32 Exposure = 0.0f;

        AntiAliasingMode AntiAliasing = AntiAliasingMode::FXAA;
        f32 Sharpness = 0.5f;

        BloomSettings Bloom;
    };
}
