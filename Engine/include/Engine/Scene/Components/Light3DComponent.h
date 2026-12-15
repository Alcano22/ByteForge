#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Renderer/Light3D.h"

#include <glm/glm.hpp>
#include <nlohmann/json_fwd.hpp>

namespace ByteForge
{
    struct Light3DComponent
    {
        Light3DType Type = Light3DType::Point;

        glm::vec3 Color{ 1.0f };
        f32 Intensity = 1.0f;

        f32 Range = 10.0f;

        f32 InnerAngle = glm::radians(30.0f);
        f32 OuterAngle = glm::radians(45.0f);

        bool CastShadows = false;
        f32 ShadowStrength = 1.0f;
        f32 ShadowDepthBias = 1.0f;
        f32 ShadowNormalBias = 1.0f;

        bool operator==(const Light3DComponent&) const = default;

        static void Write(const Light3DComponent& component, nlohmann::json& json);
        static void Read(Light3DComponent& component, const nlohmann::json& json);
    };
}
