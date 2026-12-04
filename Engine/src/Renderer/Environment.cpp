#include "Engine/Renderer/Environment.h"
#include "Renderer/ColorSpace.h"

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>

namespace ByteForge
{
    namespace
    {
        constexpr f32 SkyExponent = 0.5f;
        constexpr f32 GroundExponent = 0.3f;

        constexpr u32 Rings = 32;
        constexpr u32 Segments = 64;

        glm::vec3 ToTargetColorSpace(const glm::vec3& color, const bool linearColors)
        {
            glm::vec3 clean;
            for (glm::length_t i = 0; i < 3; ++i)
                clean[i] = std::isfinite(color[i]) ? std::max(color[i], 0.0f) : 0.0f;

            if (!linearColors)
                return clean;
            return { SrgbToLinear(clean.r), SrgbToLinear(clean.g), SrgbToLinear(clean.b) };
        }

        std::array<f32, 9> Basis(const glm::vec3& d)
        {
            return {
                0.282095f,
                0.488603f * d.y,
                0.488603f * d.z,
                0.488603f * d.x,
                1.092548f * d.x * d.y,
                1.092548f * d.y * d.z,
                0.315392f * (3.0f * d.z * d.z - 1.0f),
                1.092548f * d.x * d.z,
                0.546274f * (d.x * d.x - d.y * d.y)
            };
        }
    }

    SkyGradient PrepareSkyGradient(const EnvironmentSettings& settings, const bool linearColors)
    {
        const f32 intensity = std::isfinite(settings.Intensity) ? std::max(settings.Intensity, 0.0f) : 0.0f;

        if (settings.Mode == EnvironmentMode::Color)
        {
            const glm::vec3 color = ToTargetColorSpace(settings.Color, linearColors) * intensity;
            return { .Sky = color, .Horizon = color, .Ground = color };
        }

        return {
            .Sky     = ToTargetColorSpace(settings.Sky.SkyColor, linearColors) * intensity,
            .Horizon = ToTargetColorSpace(settings.Sky.HorizonColor, linearColors) * intensity,
            .Ground  = ToTargetColorSpace(settings.Sky.GroundColor, linearColors) * intensity
        };
    }

    glm::vec3 EvaluateSkyGradient(const SkyGradient& sky, const glm::vec3& direction)
    {
        if (direction.y >= 0.0f)
            return glm::mix(sky.Horizon, sky.Sky, std::pow(std::min(direction.y, 1.0f), SkyExponent));
        return glm::mix(sky.Horizon, sky.Ground, std::pow(std::min(-direction.y, 1.0f), GroundExponent));
    }

    AmbientSH ProjectAmbient(const SkyGradient& sky)
    {
        AmbientSH ambient{};

        constexpr f32 ringStep = glm::pi<f32>() / static_cast<f32>(Rings);
        constexpr f32 segmentStep = glm::two_pi<f32>() / static_cast<f32>(Segments);

        for (u32 ring = 0; ring < Rings; ++ring)
        {
            const f32 theta = (static_cast<f32>(ring) + 0.5f) * ringStep;
            const f32 sinTheta = std::sin(theta);
            const f32 solidAngle = sinTheta * ringStep * segmentStep;

            for (u32 segment = 0; segment < Segments; ++segment)
            {
                const f32 phi = (static_cast<f32>(segment) + 0.5f) * segmentStep;
                const glm::vec3 direction(sinTheta * std::cos(phi), std::cos(theta), sinTheta * std::sin(phi));

                const glm::vec3 radiance = EvaluateSkyGradient(sky, direction);
                const std::array<f32, 9> basis = Basis(direction);
                for (usize i = 0; i < basis.size(); ++i)
                    ambient[i] += radiance * (basis[i] * solidAngle);
            }
        }

        constexpr std::array<f32, 9> band{ 1.0f, 2.0f / 3.0f, 2.0f / 3.0f, 2.0f / 3.0f,
                                           0.25f, 0.25f, 0.25f, 0.25f, 0.25f };
        for (usize i = 0; i < ambient.size(); ++i)
            ambient[i] *= band[i];

        return ambient;
    }

    glm::vec3 EvaluateAmbient(const AmbientSH& ambient, const glm::vec3& normal)
    {
        const std::array<f32, 9> basis = Basis(normal);

        glm::vec3 result(0.0f);
        for (usize i = 0; i < basis.size(); ++i)
            result += ambient[i] * basis[i];
        return glm::max(result, glm::vec3(0.0f));
    }
}
