#include "Engine/Scene/Components/Light3DComponent.h"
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

    namespace
    {
        f32 ReadNonNegative(const nlohmann::json& json, const char* key, const f32 fallback)
        {
            const f32 value = json.value(key, fallback);
            return std::isfinite(value) ? std::max(value, 0.0f) : fallback;
        }

        f32 ReadAngle(const nlohmann::json& json, const char* key, const f32 fallback)
        {
            return std::min(ReadNonNegative(json, key, fallback), Light3D::MaxSpotAngle);
        }
    }

    void Light3DComponent::Write(const Light3DComponent& component, nlohmann::json& json)
    {
        json["type"]             = std::string(magic_enum::enum_name(component.Type));
        json["color"]            = ToJson(component.Color);
        json["intensity"]        = component.Intensity;
        json["range"]            = component.Range;
        json["innerAngle"]       = component.InnerAngle;
        json["outerAngle"]       = component.OuterAngle;
        json["castShadows"]      = component.CastShadows;
        json["shadowStrength"]   = component.ShadowStrength;
        json["shadowDepthBias"]  = component.ShadowDepthBias;
        json["shadowNormalBias"] = component.ShadowNormalBias;
    }

    void Light3DComponent::Read(Light3DComponent& component, const nlohmann::json& json)
    {
        constexpr Light3DComponent defaults;

        component.Type = defaults.Type;
        if (const auto type = json.find("type"); type != json.end() && type->is_string())
        {
            const std::string name = type->get<std::string>();
            if (const std::optional<Light3DType> parsed = magic_enum::enum_cast<Light3DType>(name))
                component.Type = *parsed;
            else
                CORE_WARN("Light3D: unknown light type '{}', using {}", name, magic_enum::enum_name(defaults.Type));
        }

        component.Color     = json.contains("color") ? ToVec3(json.at("color")) : defaults.Color;
        component.Intensity = ReadNonNegative(json, "intensity", defaults.Intensity);
        component.Range     = ReadNonNegative(json, "range", defaults.Range);

        component.OuterAngle = ReadAngle(json, "outerAngle", defaults.OuterAngle);
        component.InnerAngle = std::min(ReadAngle(json, "innerAngle", defaults.InnerAngle), component.OuterAngle);

        component.CastShadows      = json.value("castShadows", defaults.CastShadows);
        component.ShadowStrength   = std::min(ReadNonNegative(json, "shadowStrength", defaults.ShadowStrength), 1.0f);
        component.ShadowDepthBias  = ReadNonNegative(json, "shadowDepthBias", defaults.ShadowDepthBias);
        component.ShadowNormalBias = ReadNonNegative(json, "shadowNormalBias", defaults.ShadowNormalBias);
    }
}
