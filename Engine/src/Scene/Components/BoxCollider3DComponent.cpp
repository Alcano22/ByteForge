#include "Engine/Scene/Components/BoxCollider3DComponent.h"
#include "Scene/Components/ComponentJson.h"
#include "Scripting/ScriptValueJson.h"

#include <nlohmann/json.hpp>

namespace ByteForge
{
    using namespace JsonValue;

    void BoxCollider3DComponent::Write(const BoxCollider3DComponent& component, nlohmann::json& json)
    {
        json["center"]   = ToJson(component.Center);
        json["size"]     = ToJson(component.Size);
        json["isSensor"] = component.IsSensor;

        ComponentJson::WritePhysicsMaterial3D(json, component.Material);
    }

    void BoxCollider3DComponent::Read(BoxCollider3DComponent& component, const nlohmann::json& json)
    {
        component.Center   = json.contains("center") ? ToVec3(json.at("center")) : glm::vec3(0.0f);
        component.Size     = json.contains("size") ? ToVec3(json.at("size")) : glm::vec3(1.0f);
        component.IsSensor = json.value("isSensor", false);

        component.Material = ComponentJson::ReadPhysicsMaterial3D(json);
    }
}
