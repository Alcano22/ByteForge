#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Assets/PhysicsMaterial3D.h"
#include "Engine/Scene/UUID.h"

#include <nlohmann/json_fwd.hpp>

namespace ByteForge
{
    struct MeshCollider3DComponent
    {
        UUID Mesh{ 0 };
        bool IsSensor = false;
        Ref<PhysicsMaterial3DAsset> Material;

        static void Write(const MeshCollider3DComponent& component, nlohmann::json& json);
        static void Read(MeshCollider3DComponent& component, const nlohmann::json& json);
    };
}
