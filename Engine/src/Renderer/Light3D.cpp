#include "Engine/Renderer/Light3D.h"
#include "Renderer/ColorSpace.h"

#include <algorithm>
#include <cmath>

namespace ByteForge
{
    namespace
    {
        constexpr f32 MinConeFade = 1e-4f;

        bool IsFinite(const glm::vec3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

        f32 FiniteOr(const f32 value, const f32 fallback) { return std::isfinite(value) ? value : fallback; }

        glm::vec3 NormalizedOr(const glm::vec3& direction, const glm::vec3& fallback)
        {
            const f32 length = glm::length(direction);
            return std::isfinite(length) && length > 0.0f ? direction / length : fallback;
        }

        glm::vec3 ToTargetColorSpace(const glm::vec3& color, const bool linearColors)
        {
            const glm::vec3 positive = glm::max(color, glm::vec3(0.0f));
            if (!linearColors)
                return positive;

            return { SrgbToLinear(positive.r), SrgbToLinear(positive.g), SrgbToLinear(positive.b) };
        }

        void SetCone(SceneLight3D& prepared, const Light3D& light)
        {
            const f32 outer = std::clamp(FiniteOr(light.OuterAngle, Light3D::MaxSpotAngle), 0.0f, Light3D::MaxSpotAngle);
            const f32 inner = std::clamp(FiniteOr(light.InnerAngle, outer), 0.0f, outer);

            prepared.CosOuter = std::cos(outer * 0.5f);
            prepared.CosInner = std::max(std::cos(inner * 0.5f), prepared.CosOuter + MinConeFade);
        }

        f32 Brightness(const glm::vec3& color) { return color.r + color.g + color.b; }
    }

    PreparedLights3D PrepareLights3D(const std::span<const Light3D> lights,
                                     const glm::vec3& focus, const bool linearColors)
    {
        PreparedLights3D prepared;

        for (const Light3D& light : lights)
        {
            const f32 intensity = std::max(FiniteOr(light.Intensity, 0.0f), 0.0f);
            if (intensity == 0.0f || !IsFinite(light.Color)) continue;

            const glm::vec3 color = ToTargetColorSpace(light.Color, linearColors) * intensity;

            switch (light.Type)
            {
                case Light3DType::Directional:
                    prepared.Directional.push_back({
                        .Direction        = NormalizedOr(light.Direction, glm::vec3(0.0f, -1.0f, 0.0f)),
                        .Color            = color,
                        .CastsShadows     = light.CastShadows,
                        .ShadowStrength   = std::clamp(FiniteOr(light.ShadowStrength, 1.0f), 0.0f, 1.0f),
                        .ShadowDepthBias  = std::max(FiniteOr(light.ShadowDepthBias, 1.0f), 0.0f),
                        .ShadowNormalBias = std::max(FiniteOr(light.ShadowNormalBias, 1.0f), 0.0f)
                    });
                    break;

                case Light3DType::Point:
                case Light3DType::Spot:
                {
                    const f32 range = FiniteOr(light.Range, 0.0f);
                    if (range <= 0.0f || !IsFinite(light.Position))
                        break;

                    SceneLight3D& added = prepared.Lights.emplace_back();
                    added.Position  = light.Position;
                    added.Range     = range;
                    added.Color     = color;
                    added.Direction = NormalizedOr(light.Direction, glm::vec3(0.0f, 0.0f, -1.0f));

                    added.Id               = light.Id;
                    added.CastsShadows     = light.CastShadows;
                    added.ShadowStrength   = std::clamp(FiniteOr(light.ShadowStrength, 1.0f), 0.0f, 1.0f);
                    added.ShadowDepthBias  = std::max(FiniteOr(light.ShadowDepthBias, 1.0f), 0.0f);
                    added.ShadowNormalBias = std::max(FiniteOr(light.ShadowNormalBias, 1.0f), 0.0f);

                    if (light.Type == Light3DType::Spot)
                        SetCone(added, light);
                    break;
                }
            }
        }

        if (prepared.Directional.size() > MaxDirectionalLights)
        {
            prepared.DroppedDirectional = prepared.Directional.size() - MaxDirectionalLights;

            const auto keep = prepared.Directional.begin() + static_cast<isize>(MaxDirectionalLights);
            std::ranges::nth_element(prepared.Directional, keep, std::ranges::greater{},
                                     [](const SceneDirectionalLight& light) { return Brightness(light.Color); });
            prepared.Directional.erase(keep, prepared.Directional.end());
        }

        if (prepared.Lights.size() > MaxLights3D)
        {
            prepared.Dropped = prepared.Lights.size() - MaxLights3D;

            const auto keep = prepared.Lights.begin() + static_cast<isize>(MaxLights3D);
            std::ranges::nth_element(prepared.Lights, keep, {}, [&focus](const SceneLight3D& light)
            {
                return glm::distance(light.Position, focus) - light.Range;
            });
            prepared.Lights.erase(keep, prepared.Lights.end());
        }

        SceneDirectionalLight* sun = nullptr;
        for (SceneDirectionalLight& light : prepared.Directional)
        {
            if (!light.CastsShadows) continue;

            if (sun == nullptr || Brightness(light.Color) > Brightness(sun->Color))
            {
                if (sun != nullptr)
                    sun->CastsShadows = false;
                sun = &light;
            } else
                light.CastsShadows = false;
        }

        return prepared;
    }
}
