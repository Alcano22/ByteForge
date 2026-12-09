#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Assets/PhysicsMaterial3D.h"

#include <glm/glm.hpp>
#include <nlohmann/json_fwd.hpp>

namespace ByteForge
{
    enum class ColliderAxis : u8 { X, Y, Z };

    struct CapsuleCollider3DComponent
    {
        glm::vec3 Center{ 0.0f };
        f32 Radius = 0.5f;
        f32 Height = 2.0f;
        ColliderAxis Axis = ColliderAxis::Y;
        bool IsSensor = false;

        Ref<PhysicsMaterial3DAsset> Material;

        static void Write(const CapsuleCollider3DComponent& component, nlohmann::json& json);
        static void Read(CapsuleCollider3DComponent& component, const nlohmann::json& json);
    };
}
