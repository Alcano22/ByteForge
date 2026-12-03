#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Renderer/MeshPrimitives.h"

#include <glm/glm.hpp>
#include <nlohmann/json_fwd.hpp>

namespace ByteForge
{
    struct MeshRendererComponent
    {
        PrimitiveShape Shape = PrimitiveShape::Cube;
        glm::vec4 Color{ 1.0f };

        static void Write(const MeshRendererComponent& component, nlohmann::json& json);
        static void Read(MeshRendererComponent& component, const nlohmann::json& json);
    };
}
