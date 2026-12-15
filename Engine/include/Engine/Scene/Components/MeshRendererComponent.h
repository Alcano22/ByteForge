#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Scene/UUID.h"
#include "Engine/Renderer/MeshPrimitives.h"

#include <glm/glm.hpp>
#include <nlohmann/json_fwd.hpp>

#include <vector>

namespace ByteForge
{
    struct BYTEFORGE_API MeshRendererComponent
    {
        UUID Mesh{ 0 };
        PrimitiveShape Shape = PrimitiveShape::Cube;
        std::vector<UUID> Materials;
        glm::vec4 Color{ 1.0f };
        bool CastShadows = true;
        bool ReceiveShadows = true;

        [[nodiscard]] UUID GetMaterial(const usize slot) const
        {
            return slot < Materials.size() ? Materials[slot] : UUID{ 0 };
        }
        void SetMaterial(usize slot, UUID material);

        static void Write(const MeshRendererComponent& component, nlohmann::json& json);
        static void Read(MeshRendererComponent& component, const nlohmann::json& json);
    };
}
