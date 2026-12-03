#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Scene/UUID.h"
#include "Engine/Renderer/MeshPrimitives.h"

#include <glm/glm.hpp>
#include <nlohmann/json_fwd.hpp>

namespace ByteForge
{
    struct MeshRendererComponent
    {
        UUID Mesh{ 0 };
        PrimitiveShape Shape = PrimitiveShape::Cube;
        glm::vec4 Color{ 1.0f };
        f32 Shininess = 32.0f;
        f32 Specular = 0.5f;

        static void Write(const MeshRendererComponent& component, nlohmann::json& json);
        static void Read(MeshRendererComponent& component, const nlohmann::json& json);
    };
}
