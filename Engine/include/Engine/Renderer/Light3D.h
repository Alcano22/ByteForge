#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Renderer/SceneLighting.h"

#include <glm/glm.hpp>

#include <span>
#include <vector>

namespace ByteForge
{
    enum class Light3DType : u8
    {
        Directional,
        Point,
        Spot
    };

    struct Light3D
    {
        static constexpr f32 MaxSpotAngle = 3.12413936f; // 179 degrees

        u64 Id = 0;

        Light3DType Type = Light3DType::Point;

        glm::vec3 Position{ 0.0f };
        glm::vec3 Direction{ 0.0f, 0.0f, -1.0f };

        glm::vec3 Color{ 1.0f };
        f32 Intensity = 1.0f;

        f32 Range = 10.0f;

        f32 InnerAngle = 0.52359878f; // 30 degrees
        f32 OuterAngle = 0.78539816f; // 45 degrees

        bool CastShadows = false;
        f32 ShadowStrength = 1.0f;
        f32 ShadowDepthBias = 1.0f;
        f32 ShadowNormalBias = 1.0f;
    };

    struct PreparedLights3D
    {
        std::vector<SceneDirectionalLight> Directional;
        std::vector<SceneLight3D> Lights;
        usize DroppedDirectional = 0;
        usize Dropped = 0;
    };

    [[nodiscard]] BYTEFORGE_API PreparedLights3D PrepareLights3D(std::span<const Light3D> lights,
                                                                 const glm::vec3& focus, bool linearColors);
}
