#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Assets/PhysicsMaterial3D.h"

#include <glm/glm.hpp>
#include <nlohmann/json_fwd.hpp>

namespace ByteForge
{
    struct BoxCollider3DComponent
    {
        glm::vec3 Center{ 0.0f };
        glm::vec3 Size{ 1.0f };
        bool IsSensor = false;

        Ref<PhysicsMaterial3DAsset> Material;

        static void Write(const BoxCollider3DComponent& component, nlohmann::json& json);
        static void Read(BoxCollider3DComponent& component, const nlohmann::json& json);
    };
}
