#include "Engine/Scene/Components/TilemapCollider2DComponent.h"
#include "Scene/Components/ComponentJson.h"

#include <nlohmann/json.hpp>

namespace ByteForge
{
    void TilemapCollider2DComponent::Write(const TilemapCollider2DComponent& component, nlohmann::json& json)
    {
        json["density"]  = component.Density;
        json["isSensor"] = component.IsSensor;
        ComponentJson::WritePhysicsMaterial2D(json, component.Material);
    }

    void TilemapCollider2DComponent::Read(TilemapCollider2DComponent& component, const nlohmann::json& json)
    {
        component.Density  = json.value("density", 1.0f);
        component.IsSensor = json.value("isSensor", false);
        component.Material = ComponentJson::ReadPhysicsMaterial2D(json);
    }
}
