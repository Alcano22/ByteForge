#include "Engine/Scene/Components/ConvexHullCollider3DComponent.h"
#include "Scene/Components/ComponentJson.h"

#include <nlohmann/json.hpp>

namespace ByteForge
{
    void ConvexHullCollider3DComponent::Write(const ConvexHullCollider3DComponent& component, nlohmann::json& json)
    {
        json["mesh"]     = static_cast<u64>(component.Mesh);
        json["isSensor"] = component.IsSensor;

        ComponentJson::WritePhysicsMaterial3D(json, component.Material);
    }

    void ConvexHullCollider3DComponent::Read(ConvexHullCollider3DComponent& component, const nlohmann::json& json)
    {
        component.Mesh     = UUID(json.value("mesh", u64{ 0 }));
        component.IsSensor = json.value("isSensor", false);

        component.Material = ComponentJson::ReadPhysicsMaterial3D(json);
    }
}
