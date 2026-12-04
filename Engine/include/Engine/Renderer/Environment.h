#pragma once

#include "Engine/Core/Core.h"

#include <glm/glm.hpp>

#include <array>

namespace ByteForge
{
    enum class EnvironmentMode : u8
    {
        Color,
        Procedural
    };

    inline constexpr f32 MaxSunSize = 20.0f;
    inline constexpr f32 SunDiscBrightness = 20.0f;

    struct ProceduralSkySettings
    {
        glm::vec3 SkyColor{ 0.36f, 0.55f, 0.85f };
        glm::vec3 HorizonColor{ 0.75f, 0.8f, 0.85f };
        glm::vec3 GroundColor{ 0.32f, 0.3f, 0.27f };
        f32 SunSize = 2.0f;

        bool operator==(const ProceduralSkySettings&) const = default;
    };

    struct EnvironmentSettings
    {
        EnvironmentMode Mode = EnvironmentMode::Procedural;
        glm::vec3 Color{ 0.2f };
        ProceduralSkySettings Sky;
        f32 Intensity = 1.0f;

        bool operator==(const EnvironmentSettings&) const = default;
    };

    struct SkyGradient
    {
        glm::vec3 Sky{ 0.0f };
        glm::vec3 Horizon{ 0.0f };
        glm::vec3 Ground{ 0.0f };
    };

    using AmbientSH = std::array<glm::vec3, 9>;

    [[nodiscard]] BYTEFORGE_API SkyGradient PrepareSkyGradient(const EnvironmentSettings& settings, bool linearColors);
    [[nodiscard]] BYTEFORGE_API glm::vec3 EvaluateSkyGradient(const SkyGradient& sky, const glm::vec3& direction);

    [[nodiscard]] BYTEFORGE_API AmbientSH ProjectAmbient(const SkyGradient& sky);
    [[nodiscard]] BYTEFORGE_API glm::vec3 EvaluateAmbient(const AmbientSH& ambient, const glm::vec3& normal);
}
