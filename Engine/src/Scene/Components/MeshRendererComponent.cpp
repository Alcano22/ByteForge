#include "Engine/Scene/Components/MeshRendererComponent.h"
#include "Engine/Core/Log.h"
#include "Scripting/ScriptValueJson.h"

#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>

namespace ByteForge
{
    using namespace JsonValue;

    void MeshRendererComponent::SetMaterial(const usize slot, const UUID material)
    {
        if (slot >= Materials.size())
        {
            if (!material.IsSet()) return;

            Materials.resize(slot + 1, UUID{ 0 });
        }

        Materials[slot] = material;
        while (!Materials.empty() && !Materials.back().IsSet())
            Materials.pop_back();
    }

    void MeshRendererComponent::Write(const MeshRendererComponent& component, nlohmann::json& json)
    {
        if (component.Mesh.IsSet())
            json["mesh"] = static_cast<u64>(component.Mesh);
        json["shape"] = std::string(magic_enum::enum_name(component.Shape));

        if (!component.Materials.empty())
        {
            nlohmann::json materials = nlohmann::json::array();
            for (const UUID material : component.Materials)
                materials.push_back(static_cast<u64>(material));
            json["materials"] = std::move(materials);
        }

        json["color"] = ToJson(component.Color);
        json["castShadows"] = component.CastShadows;
        json["receiveShadows"] = component.ReceiveShadows;
    }

    void MeshRendererComponent::Read(MeshRendererComponent& component, const nlohmann::json& json)
    {
        constexpr MeshRendererComponent defaults{};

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

        component.Materials.clear();
        if (const auto materials = json.find("materials"); materials != json.end() && materials->is_array())
        {
            for (usize slot = 0; slot < materials->size(); ++slot)
            {
                const nlohmann::json& value = (*materials)[slot];
                component.SetMaterial(slot, UUID(value.is_number_unsigned() ? value.get<u64>() : u64{ 0 }));
            }
        } else
            component.SetMaterial(0, UUID(json.value("material", u64{ 0 })));

        component.Color = json.contains("color") ? ToVec4(json.at("color")) : defaults.Color;
        component.CastShadows = json.value("castShadows", defaults.CastShadows);
        component.ReceiveShadows = json.value("receiveShadows", defaults.ReceiveShadows);
    }
}
