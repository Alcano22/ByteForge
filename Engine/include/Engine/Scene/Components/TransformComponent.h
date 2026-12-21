#pragma once

#include "Engine/Core/Core.h"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <nlohmann/json_fwd.hpp>

#include <cmath>

namespace ByteForge
{
    struct BYTEFORGE_API TransformComponent
    {
        glm::vec3 Position{ 0.0f };
        glm::quat Rotation{ 1.0f, 0.0f, 0.0f, 0.0f };
        glm::vec3 Scale{ 1.0f };

        [[nodiscard]] f32 GetRotation2D() const
        {
            const glm::vec3 axis = Rotation * glm::vec3(1.0f, 0.0f, 0.0f);
            return std::atan2(axis.y, axis.x);
        }

        void SetRotation2D(const f32 radians)
        {
            Rotation = glm::angleAxis(radians, glm::vec3(0.0f, 0.0f, 1.0f));
        }

        [[nodiscard]] glm::vec2 GetScale2D() const { return glm::vec2(Scale); }

        [[nodiscard]] glm::mat4 GetMatrix() const
        {
            return glm::translate(glm::mat4(1.0f), Position)
                 * glm::mat4_cast(Rotation)
                 * glm::scale(glm::mat4(1.0f), Scale);
        }

        bool operator==(const TransformComponent&) const = default;

        static void Write(const TransformComponent& component, nlohmann::json& json);
        static void Read(TransformComponent& component, const nlohmann::json& json);
    };
}
