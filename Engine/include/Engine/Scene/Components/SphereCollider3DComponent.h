#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Assets/PhysicsMaterial3D.h"

#include <glm/glm.hpp>
#include <nlohmann/json_fwd.hpp>

namespace ByteForge
{
    struct SphereCollider3DComponent
    {
        glm::vec3 Center{ 0.0f };
        f32 Radius = 0.5f;
        bool IsSensor = false;

        Ref<PhysicsMaterial3DAsset> Material;

        static void Write(const SphereCollider3DComponent& component, nlohmann::json& json);
        static void Read(SphereCollider3DComponent& component, const nlohmann::json& json);
    };
}
