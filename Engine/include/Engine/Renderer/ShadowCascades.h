#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Renderer/ShadowSettings.h"

#include <glm/glm.hpp>

#include <limits>
#include <vector>

namespace ByteForge
{
    inline constexpr f32 ShadowSplitLambda   = 0.75f;
    inline constexpr f32 ShadowBlendFraction = 0.1f;
    inline constexpr f32 ShadowFadeStart     = 0.9f;

    struct ShadowCascade
    {
        glm::mat4 ViewProjection{ 1.0f };
        f32 FarDepth = 0.0f;
        f32 TexelSize = 0.0f;
        f32 DepthRange = 0.0f;
    };

    struct ShadowCascadeInput
    {
        glm::mat4 CameraViewProjection{ 1.0f };
        glm::vec3 CameraPosition{ 0.0f };
        glm::vec3 LightDirection{ 0.0f, -1.0f, 0.0f };
        f32 CasterMinDepth = std::numeric_limits<f32>::max();
        ShadowSettings Settings;
    };

    struct ShadowCascadeSet
    {
        std::vector<ShadowCascade> Cascades;
        glm::vec3 CameraForward{ 0.0f, 0.0f, -1.0f };
        f32 Distance = 0.0f;
    };

    [[nodiscard]] BYTEFORGE_API ShadowCascadeSet ComputeShadowCascades(const ShadowCascadeInput& input);
}
