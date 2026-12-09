#include "Engine/Scene/Components/CapsuleCollider3DComponent.h"
#include "Scene/Components/ComponentJson.h"
#include "Scripting/ScriptValueJson.h"

#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json.hpp>

#include <string>

namespace ByteForge
{
    using namespace JsonValue;

    void CapsuleCollider3DComponent::Write(const CapsuleCollider3DComponent& component, nlohmann::json& json)
    {
        json["center"]   = ToJson(component.Center);
        json["radius"]   = component.Radius;
        json["height"]   = component.Height;
        json["axis"]     = std::string(magic_enum::enum_name(component.Axis));
        json["isSensor"] = component.IsSensor;

        ComponentJson::WritePhysicsMaterial3D(json, component.Material);
    }

    void CapsuleCollider3DComponent::Read(CapsuleCollider3DComponent& component, const nlohmann::json& json)
    {
        component.Center   = json.contains("center") ? ToVec3(json.at("center")) : glm::vec3(0.0f);
        component.Radius   = json.value("radius", 0.5f);
        component.Height   = json.value("height", 2.0f);
        component.Axis     = magic_enum::enum_cast<ColliderAxis>(json.value("axis", std::string("Y")))
                                 .value_or(ColliderAxis::Y);
        component.IsSensor = json.value("isSensor", false);

        component.Material = ComponentJson::ReadPhysicsMaterial3D(json);
    }
}
