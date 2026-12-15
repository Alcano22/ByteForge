#pragma once

#include "Engine/Scene/Components.h"
#include "Engine/Scene/Entity.h"

namespace ByteForge
{
    [[nodiscard]] inline bool HasCollider3D(const Entity entity)
    {
        return entity.HasComponent<BoxCollider3DComponent>() ||
               entity.HasComponent<SphereCollider3DComponent>() ||
               entity.HasComponent<CapsuleCollider3DComponent>() ||
               entity.HasComponent<ConvexHullCollider3DComponent>() ||
               entity.HasComponent<MeshCollider3DComponent>();
    }

    [[nodiscard]] inline Entity FindRigidbody3DOwner(const Entity entity)
    {
        for (Entity current = entity; current.IsValid(); current = current.GetParent())
        {
            if (current.HasComponent<Rigidbody3DComponent>())
                return current;
        }
        return {};
    }

    [[nodiscard]] inline bool HasBodyCollider3D(const Entity body)
    {
        if (HasCollider3D(body))
            return true;

        for (const Entity child : body.GetChildren())
        {
            if (!child.HasComponent<Rigidbody3DComponent>() && HasBodyCollider3D(child))
                return true;
        }
        return false;
    }
}
