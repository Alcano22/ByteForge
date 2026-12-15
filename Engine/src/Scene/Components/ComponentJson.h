#pragma once

#include "Engine/Assets/AssetManager.h"
#include "Engine/Assets/PhysicsMaterial2D.h"

#include <nlohmann/json.hpp>

namespace ByteForge::ComponentJson
{
    inline void WritePhysicsMaterial2D(nlohmann::json& json, const Ref<PhysicsMaterial2DAsset>& material)
    {
        if (material && material->IsFileBacked())
            json["material"] = static_cast<u64>(material->GetHandle());
    }

    inline Ref<PhysicsMaterial2DAsset> ReadPhysicsMaterial2D(const nlohmann::json& json)
    {
        if (!json.contains("material"))
            return nullptr;

        return AssetManager::Load<PhysicsMaterial2DAsset>(UUID(json.at("material").get<u64>()));
    }

    inline void WritePhysicsMaterial3D(nlohmann::json& json, const Ref<PhysicsMaterial3DAsset>& material)
    {
        if (material && material->IsFileBacked())
            json["material"] = static_cast<u64>(material->GetHandle());
    }

    inline Ref<PhysicsMaterial3DAsset> ReadPhysicsMaterial3D(const nlohmann::json& json)
    {
        if (!json.contains("material"))
            return nullptr;

        return AssetManager::Load<PhysicsMaterial3DAsset>(UUID(json.at("material").get<u64>()));
    }
}
