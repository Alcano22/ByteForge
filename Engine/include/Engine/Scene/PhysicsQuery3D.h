#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Scene/UUID.h"
#include "Engine/Scene/PhysicsLayers.h"
#include "Engine/Scene/Components/CapsuleCollider3DComponent.h"

#include <glm/glm.hpp>

#include <variant>

namespace ByteForge
{
    struct QueryFilter3D
    {
        u32 LayerMask = PhysicsLayers::AllLayers;
        UUID Ignore{ 0 };
        bool HitTriggers = false;
    };

    struct SphereQuery3D
    {
        f32 Radius = 0.5f;
    };

    struct BoxQuery3D
    {
        glm::vec3 HalfExtents{ 0.5f };
    };

    struct CapsuleQuery3D
    {
        f32 Radius = 0.5f;
        f32 Height = 2.0f;
        ColliderAxis Axis = ColliderAxis::Y;
    };

    using QueryShape3D = std::variant<SphereQuery3D, BoxQuery3D, CapsuleQuery3D>;
}
