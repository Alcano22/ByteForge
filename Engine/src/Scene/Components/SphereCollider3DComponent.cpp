#include "Engine/Scene/Components/SphereCollider3DComponent.h"
#include "Scene/Components/ComponentJson.h"
#include "Scripting/ScriptValueJson.h"

#include <nlohmann/json.hpp>

namespace ByteForge
{
    using namespace JsonValue;

    void SphereCollider3DComponent::Write(const SphereCollider3DComponent& component, nlohmann::json& json)
    {
        json["center"]   = ToJson(component.Center);
        json["radius"]   = component.Radius;
        json["isSensor"] = component.IsSensor;

        ComponentJson::WritePhysicsMaterial3D(json, component.Material);
    }

    void SphereCollider3DComponent::Read(SphereCollider3DComponent& component, const nlohmann::json& json)
    {
        component.Center   = json.contains("center") ? ToVec3(json.at("center")) : glm::vec3(0.0f);
        component.Radius   = json.value("radius", 0.5f);
        component.IsSensor = json.value("isSensor", false);

        component.Material = ComponentJson::ReadPhysicsMaterial3D(json);
    }
}
