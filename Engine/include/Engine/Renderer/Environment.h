#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Scene/UUID.h"

#include <glm/glm.hpp>

#include <array>
#include <vector>

namespace ByteForge
{
    enum class EnvironmentMode : u8
    {
        Color,
        Procedural,
        Hdri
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

    inline constexpr f32 MinAmbientOcclusionRadius    = 0.05f;
    inline constexpr f32 MaxAmbientOcclusionRadius    = 5.0f;
    inline constexpr f32 MaxAmbientOcclusionIntensity = 4.0f;

    struct AmbientOcclusionSettings
    {
        bool Enabled = true;

        f32 Radius = 0.5f;
        f32 Intensity = 1.0f;

        bool HalfResolution = true;
        bool SpecularOcclusion = true;

        bool operator==(const AmbientOcclusionSettings&) const = default;
    };

    struct EnvironmentSettings
    {
        EnvironmentMode Mode = EnvironmentMode::Procedural;
        glm::vec3 Color{ 0.2f };
        ProceduralSkySettings Sky;
        UUID Map{ 0 };
        f32 Rotation = 0.0f;
        f32 Intensity = 1.0f;
        AmbientOcclusionSettings AmbientOcclusion;

        bool operator==(const EnvironmentSettings&) const = default;
    };

    struct SkyGradient
    {
        glm::vec3 Sky{ 0.0f };
        glm::vec3 Horizon{ 0.0f };
        glm::vec3 Ground{ 0.0f };
    };

    struct EnvironmentImage
    {
        u32 Width = 0;
        u32 Height = 0;
        std::vector<glm::vec3> Pixels;
    };

    using AmbientSH = std::array<glm::vec3, 9>;

    [[nodiscard]] BYTEFORGE_API SkyGradient PrepareSkyGradient(const EnvironmentSettings& settings, bool linearColors);
    [[nodiscard]] BYTEFORGE_API glm::vec3 EvaluateSkyGradient(const SkyGradient& sky, const glm::vec3& direction);

    [[nodiscard]] BYTEFORGE_API AmbientSH ProjectAmbient(const SkyGradient& sky);
    [[nodiscard]] BYTEFORGE_API AmbientSH ProjectAmbient(const EnvironmentImage& image,
                                                         f32 rotationDegrees, f32 intensity);
    [[nodiscard]] BYTEFORGE_API glm::vec3 EvaluateAmbient(const AmbientSH& ambient, const glm::vec3& normal);

    [[nodiscard]] BYTEFORGE_API glm::vec2 EquirectUV(const glm::vec3& direction);
    [[nodiscard]] BYTEFORGE_API glm::vec3 EquirectDirection(const glm::vec2& uv);
    [[nodiscard]] BYTEFORGE_API glm::vec3 RotateAroundY(const glm::vec3& direction, f32 degrees);

    [[nodiscard]] BYTEFORGE_API EnvironmentImage DownsampleEnvironment(const EnvironmentImage& image, u32 maxWidth);

    [[nodiscard]] BYTEFORGE_API std::vector<glm::vec2> ComputeBrdfLut(u32 size, u32 sampleCount);
}
