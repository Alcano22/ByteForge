#include "Engine/Scene/Components/CharacterController3DComponent.h"
#include "Scripting/ScriptValueJson.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>

namespace ByteForge
{
    using namespace JsonValue;

    namespace
    {
        f32 ReadFinite(const nlohmann::json& json, const char* key, const f32 fallback, const f32 min)
        {
            const f32 value = json.value(key, fallback);
            return std::isfinite(value) ? std::max(value, min) : fallback;
        }
    }

    void CharacterController3DComponent::Write(const CharacterController3DComponent& component, nlohmann::json& json)
    {
        json["center"]        = ToJson(component.Center);
        json["radius"]        = component.Radius;
        json["height"]        = component.Height;
        json["slopeLimit"]    = component.SlopeLimit;
        json["stepOffset"]    = component.StepOffset;
        json["skinWidth"]     = component.SkinWidth;
        json["mass"]          = component.Mass;
        json["pushStrength"]  = component.PushStrength;
        json["layer"]         = component.Layer;
        json["collisionMask"] = component.CollisionMask;
    }

    void CharacterController3DComponent::Read(CharacterController3DComponent& component, const nlohmann::json& json)
    {
        constexpr CharacterController3DComponent defaults;

        component.Center        = json.contains("center") ? ToVec3(json.at("center")) : glm::vec3(0.0f);
        component.Radius        = ReadFinite(json, "radius", defaults.Radius, 0.0f);
        component.Height        = ReadFinite(json, "height", defaults.Height, 0.0f);
        component.SlopeLimit    = std::min(ReadFinite(json, "slopeLimit", defaults.SlopeLimit, 0.0f), 89.0f);
        component.StepOffset    = ReadFinite(json, "stepOffset", defaults.StepOffset, 0.0f);
        component.SkinWidth     = ReadFinite(json, "skinWidth", defaults.SkinWidth, 0.001f);
        component.Mass          = ReadFinite(json, "mass", defaults.Mass, MinMass);
        component.PushStrength  = ReadFinite(json, "pushStrength", defaults.PushStrength, 0.0f);
        component.Layer         = std::min(json.value("layer", PhysicsLayers::DefaultLayer), PhysicsLayers::Count - 1);
        component.CollisionMask = json.value("collisionMask", PhysicsLayers::AllLayers);
    }
}
