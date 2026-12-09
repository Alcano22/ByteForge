#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Scene/ColliderGeometry.h"
#include "Engine/Scene/Components/BoxCollider3DComponent.h"
#include "Engine/Scene/Components/CapsuleCollider3DComponent.h"
#include "Engine/Scene/Components/SphereCollider3DComponent.h"
#include "Engine/Scene/Components/CharacterController3DComponent.h"

#include <glm/glm.hpp>

#include <algorithm>

namespace ByteForge
{
    struct BoxGeometry3D
    {
        glm::vec3 Center{ 0.0f };
        glm::vec3 HalfExtents{ 0.5f };
    };

    struct SphereGeometry3D
    {
        glm::vec3 Center{ 0.0f };
        f32 Radius = 0.5f;
    };

    struct CapsuleGeometry3D
    {
        glm::vec3 Center{ 0.0f };
        f32 Radius = 0.5f;
        f32 HalfHeight = 0.5f;
        ColliderAxis Axis = ColliderAxis::Y;
    };

    [[nodiscard]] inline glm::vec3 GetAxisVector(const ColliderAxis axis)
    {
        switch (axis)
        {
            case ColliderAxis::X: return { 1.0f, 0.0f, 0.0f };
            case ColliderAxis::Y: return { 0.0f, 1.0f, 0.0f };
            case ColliderAxis::Z: return { 0.0f, 0.0f, 1.0f };
        }
        return { 0.0f, 1.0f, 0.0f };
    }

    [[nodiscard]] inline BoxGeometry3D GetColliderGeometry(const BoxCollider3DComponent& collider,
                                                           const glm::vec3& scale)
    {
        return {
            .Center      = collider.Center * scale,
            .HalfExtents = glm::max(glm::abs(collider.Size * scale) * 0.5f, glm::vec3(MinColliderExtent))
        };
    }

    [[nodiscard]] inline SphereGeometry3D GetColliderGeometry(const SphereCollider3DComponent& collider,
                                                              const glm::vec3& scale)
    {
        const glm::vec3 size = glm::abs(scale);
        return {
            .Center = collider.Center * scale,
            .Radius = std::max(std::abs(collider.Radius) * std::max({ size.x, size.y, size.z }), MinColliderExtent)
        };
    }

    [[nodiscard]] inline CapsuleGeometry3D GetColliderGeometry(const CapsuleCollider3DComponent& collider,
                                                               const glm::vec3& scale)
    {
        const glm::vec3 size = glm::abs(scale);
        const auto index = static_cast<glm::length_t>(collider.Axis);
        const f32 along = size[index];
        const f32 across = std::max(size[(index + 1) % 3], size[(index + 2) % 3]);

        const f32 radius = std::max(std::abs(collider.Radius) * across, MinColliderExtent);
        return {
            .Center     = collider.Center * scale,
            .Radius     = radius,
            .HalfHeight = std::max(std::abs(collider.Height) * along * 0.5f - radius, 0.0f),
            .Axis       = collider.Axis
        };
    }

    struct CharacterGeometry3D
    {
        glm::vec3 Center{ 0.0f };
        f32 Radius = 0.5f;
        f32 HalfHeight = 0.5f;
    };

    [[nodiscard]] inline CharacterGeometry3D GetControllerGeometry(const CharacterController3DComponent& controller,
                                                                   const glm::vec3& scale)
    {
        const glm::vec3 size = glm::abs(scale);
        const f32 radius = std::max(std::abs(controller.Radius) * std::max(size.x, size.z), MinColliderExtent);
        return {
            .Center     = controller.Center * scale,
            .Radius     = radius,
            .HalfHeight = std::max(std::abs(controller.Height) * size.y * 0.5f - radius, 0.0f)
        };
    }
}
