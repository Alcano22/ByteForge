#include "Engine/Scene/Components/MeshRendererComponent.h"
#include "Engine/Core/Log.h"
#include "Scripting/ScriptValueJson.h"

#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json.hpp>

#include <optional>
#include <string>

namespace ByteForge
{
    using namespace JsonValue;

    void MeshRendererComponent::Write(const MeshRendererComponent& component, nlohmann::json& json)
    {
        if (component.Mesh.IsSet())
            json["mesh"] = static_cast<u64>(component.Mesh);
        json["shape"] = std::string(magic_enum::enum_name(component.Shape));
        json["color"] = ToJson(component.Color);
    }

    void MeshRendererComponent::Read(MeshRendererComponent& component, const nlohmann::json& json)
    {
        const MeshRendererComponent defaults;

        component.Mesh = UUID(json.value("mesh", u64{ 0 }));

        component.Shape = defaults.Shape;
        if (const auto shape = json.find("shape"); shape != json.end() && shape->is_string())
        {
            const std::string name = shape->get<std::string>();
            if (const std::optional<PrimitiveShape> parsed = magic_enum::enum_cast<PrimitiveShape>(name))
                component.Shape = *parsed;
            else
                CORE_WARN("MeshRenderer: unknown shape '{}', using {}", name, magic_enum::enum_name(defaults.Shape));
        }

        component.Color = json.contains("color") ? ToVec4(json.at("color")) : defaults.Color;
    }
}
