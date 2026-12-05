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

        f32 SafeIntensity(const f32 intensity)
        {
            return std::isfinite(intensity) ? std::max(intensity, 0.0f) : 0.0f;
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

        void Accumulate(AmbientSH& ambient, const glm::vec3& direction,
                        const glm::vec3& radiance, const f32 solidAngle)
        {
            const std::array<f32, 9> basis = Basis(direction);
            for (usize i = 0; i < basis.size(); ++i)
                ambient[i] += radiance * (basis[i] * solidAngle);
        }

        void ApplyCosineLobe(AmbientSH& ambient)
        {
            constexpr std::array<f32, 9> band{ 1.0f, 2.0f / 3.0f, 2.0f / 3.0f, 2.0f / 3.0f,
                                               0.25f, 0.25f, 0.25f, 0.25f, 0.25f };
            for (usize i = 0; i < ambient.size(); ++i)
                ambient[i] *= band[i];
        }

        f32 RadicalInverse(u32 bits)
        {
            bits = (bits << 16u) | (bits >> 16u);
            bits = ((bits & 0x55555555u) << 1u) | ((bits & 0xAAAAAAAAu) >> 1u);
            bits = ((bits & 0x33333333u) << 2u) | ((bits & 0xCCCCCCCCu) >> 2u);
            bits = ((bits & 0x0F0F0F0Fu) << 4u) | ((bits & 0xF0F0F0F0u) >> 4u);
            bits = ((bits & 0x00FF00FFu) << 8u) | ((bits & 0xFF00FF00u) >> 8u);
            return static_cast<f32>(bits) * 2.3283064365386963e-10f;
        }

        glm::vec3 ImportanceSampleGgx(const glm::vec2& xi, const f32 alpha)
        {
            const f32 phi = glm::two_pi<f32>() * xi.x;
            const f32 a2 = alpha * alpha;
            const f32 cosTheta = std::sqrt((1.0f - xi.y) / (1.0f + (a2 - 1.0f) * xi.y));
            const f32 sinTheta = std::sqrt(std::max(0.0f, 1.0f - cosTheta * cosTheta));
            return { sinTheta * std::cos(phi), sinTheta * std::sin(phi), cosTheta };
        }

        f32 SmithGgxCorrelated(const f32 NoV, const f32 NoL, const f32 alpha)
        {
            const f32 a2 = alpha * alpha;
            const f32 lambdaV = NoL * std::sqrt(NoV * NoV * (1.0f - a2) + a2);
            const f32 lambdaL = NoV * std::sqrt(NoL * NoL * (1.0f - a2) + a2);
            return 0.5f / (lambdaV + lambdaL);
        }
    }

    SkyGradient PrepareSkyGradient(const EnvironmentSettings& settings, const bool linearColors)
    {
        const f32 intensity = SafeIntensity(settings.Intensity);

        switch (settings.Mode)
        {
            case EnvironmentMode::Color:
            {
                const glm::vec3 color = ToTargetColorSpace(settings.Color, linearColors) * intensity;
                return { .Sky = color, .Horizon = color, .Ground = color };
            }
            case EnvironmentMode::Procedural:
                return {
                    .Sky     = ToTargetColorSpace(settings.Sky.SkyColor, linearColors) * intensity,
                    .Horizon = ToTargetColorSpace(settings.Sky.HorizonColor, linearColors) * intensity,
                    .Ground  = ToTargetColorSpace(settings.Sky.GroundColor, linearColors) * intensity
                };
            case EnvironmentMode::Hdri:
                break;
        }

        return {};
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

    AmbientSH ProjectAmbient(const EnvironmentImage& image, const f32 rotationDegrees, const f32 intensity)
    {
        AmbientSH ambient{};
        if (image.Width == 0 || image.Height == 0 ||
            image.Pixels.size() != static_cast<usize>(image.Width) * image.Height)
            return ambient;

        const f32 scale = SafeIntensity(intensity);
        const f32 pixelArea = (glm::two_pi<f32>() / static_cast<f32>(image.Width)) *
                              (glm::pi<f32>() / static_cast<f32>(image.Height));

        for (u32 y = 0; y < image.Height; ++y)
        {
            const f32 v = (static_cast<f32>(y) + 0.5f) / static_cast<f32>(image.Height);
            const f32 solidAngle = pixelArea * std::sin(v * glm::pi<f32>());

            for (u32 x = 0; x < image.Width; ++x)
            {
                const f32 u = (static_cast<f32>(x) + 0.5f) / static_cast<f32>(image.Width);
                const glm::vec3 direction = RotateAroundY(EquirectDirection({ u, v }), rotationDegrees);
                const glm::vec3& radiance = image.Pixels[static_cast<usize>(y) * image.Width + x];
                Accumulate(ambient, direction, radiance * scale, solidAngle);
            }
        }

        ApplyCosineLobe(ambient);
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

    glm::vec2 EquirectUV(const glm::vec3& direction)
    {
        return {
            std::atan2(direction.x, -direction.z) / glm::two_pi<f32>() + 0.5f,
            std::acos(std::clamp(direction.y, -1.0f, 1.0f)) / glm::pi<f32>()
        };
    }

    glm::vec3 EquirectDirection(const glm::vec2& uv)
    {
        const f32 phi = (uv.x - 0.5f) * glm::two_pi<f32>();
        const f32 theta = uv.y * glm::pi<f32>();
        const f32 sinTheta = std::sin(theta);
        return { sinTheta * std::sin(phi), std::cos(theta), -sinTheta * std::cos(phi) };
    }

    glm::vec3 RotateAroundY(const glm::vec3& direction, const f32 degrees)
    {
        const f32 angle = glm::radians(degrees);
        const f32 s = std::sin(angle);
        const f32 c = std::cos(angle);
        return { c * direction.x + s * direction.z, direction.y, -s * direction.x + c * direction.z };
    }

    EnvironmentImage DownsampleEnvironment(const EnvironmentImage& image, const u32 maxWidth)
    {
        if (maxWidth == 0 || image.Width <= maxWidth)
            return image;

        const u32 width = maxWidth;
        const u32 height = std::max(1u, static_cast<u32>(static_cast<u64>(image.Height) * width / image.Width));

        EnvironmentImage result{
            .Width  = width,
            .Height = height,
            .Pixels = std::vector<glm::vec3>(static_cast<usize>(width) * height)
        };

        for (u32 y = 0; y < height; ++y)
        {
            const u32 y0 = static_cast<u32>(static_cast<u64>(y) * image.Height / height);
            const u32 y1 = std::max(y0 + 1, static_cast<u32>(static_cast<u64>(y + 1) * image.Height / height));

            for (u32 x = 0; x < width; ++x)
            {
                const u32 x0 = static_cast<u32>(static_cast<u64>(x) * image.Width / width);
                const u32 x1 = std::max(x0 + 1, static_cast<u32>(static_cast<u64>(x + 1) * image.Width / width));

                glm::vec3 sum(0.0f);
                for (u32 sy = y0; sy < y1; ++sy)
                    for (u32 sx = x0; sx < x1; ++sx)
                        sum += image.Pixels[static_cast<usize>(sy) * image.Width + sx];

                result.Pixels[static_cast<usize>(y) * width + x] = sum / static_cast<f32>((y1 - y0) * (x1 - x0));
            }
        }

        return result;
    }

    std::vector<glm::vec2> ComputeBrdfLut(const u32 size, const u32 sampleCount)
    {
        std::vector<glm::vec2> lut(static_cast<usize>(size) * size, glm::vec2(0.0f));
        if (size == 0 || sampleCount == 0)
            return lut;

        for (u32 y = 0; y < size; ++y)
        {
            const f32 roughness = (static_cast<f32>(y) + 0.5f) / static_cast<f32>(size);
            const f32 alpha = roughness * roughness;

            for (u32 x = 0; x < size; ++x)
            {
                const f32 NoV = std::max((static_cast<f32>(x) + 0.5f) / static_cast<f32>(size), 1e-4f);
                const glm::vec3 V(std::sqrt(1.0f - NoV * NoV), 0.0f, NoV);

                glm::vec2 sum(0.0f);
                for (u32 i = 0; i < sampleCount; ++i)
                {
                    const glm::vec2 xi(static_cast<f32>(i) / static_cast<f32>(sampleCount), RadicalInverse(i));
                    const glm::vec3 H = ImportanceSampleGgx(xi, alpha);
                    const f32 VoH = glm::dot(V, H);
                    const glm::vec3 L = 2.0f * VoH * H - V;

                    const f32 NoL = L.z;
                    const f32 NoH = H.z;
                    if (NoL <= 0.0f || VoH <= 0.0f || NoH <= 0.0f) continue;

                    const f32 weight = SmithGgxCorrelated(NoV, NoL, alpha) * 4.0f * NoL * VoH / NoH;
                    const f32 fresnel = std::pow(1.0f - VoH, 5.0f);
                    sum += glm::vec2((1.0f - fresnel) * weight, fresnel * weight);
                }

                lut[static_cast<usize>(y) * size + x] = sum / static_cast<f32>(sampleCount);
            }
        }

        return lut;
    }
}
