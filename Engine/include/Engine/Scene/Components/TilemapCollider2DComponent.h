#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Assets/PhysicsMaterial2D.h"

#include <nlohmann/json_fwd.hpp>

namespace ByteForge
{
    class Physics2DWorld;

    struct TilemapCollider2DComponent
    {
        f32 Density = 1.0f;
        bool IsSensor = false;

        Ref<PhysicsMaterial2DAsset> Material;

        static void Write(const TilemapCollider2DComponent& component, nlohmann::json& json);
        static void Read(TilemapCollider2DComponent& component, const nlohmann::json& json);

    private:
        friend class Physics2DWorld;

        u64 m_BuiltRevision = 0;
    };
}
