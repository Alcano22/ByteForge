#include "Engine/Scene/Components/TransformComponent.h"
#include "Scripting/ScriptValueJson.h"

#include <nlohmann/json.hpp>

#include <cmath>

namespace ByteForge
{
    using namespace JsonValue;

    namespace
    {
        glm::quat ReadRotation(const nlohmann::json& json)
        {
            if (json.is_number())
                return glm::angleAxis(json.get<f32>(), glm::vec3(0.0f, 0.0f, 1.0f));

            const glm::quat rotation(json.at(3).get<f32>(), json.at(0).get<f32>(),
                                     json.at(1).get<f32>(), json.at(2).get<f32>());

            const f32 length = glm::length(rotation);
            if (length < 1e-6f)
                return { 1.0f, 0.0f, 0.0f, 0.0f };

            return std::abs(length - 1.0f) > 1e-4f ? rotation / length : rotation;
        }

        glm::vec3 ReadScale(const nlohmann::json& json)
        {
            return json.size() == 2 ? glm::vec3(ToVec2(json), 1.0f) : ToVec3(json);
        }
    }

    void TransformComponent::Write(const TransformComponent& component, nlohmann::json& json)
    {
        json["position"] = ToJson(component.Position);
        json["rotation"] = { component.Rotation.x, component.Rotation.y, component.Rotation.z, component.Rotation.w };
        json["scale"]    = ToJson(component.Scale);
    }

    void TransformComponent::Read(TransformComponent& component, const nlohmann::json& json)
    {
        component.Position = ToVec3(json.at("position"));
        component.Rotation = ReadRotation(json.at("rotation"));
        component.Scale    = ReadScale(json.at("scale"));
    }
}
