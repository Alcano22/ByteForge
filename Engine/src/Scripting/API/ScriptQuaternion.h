#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Scripting/API/ScriptCall.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cmath>

namespace ByteForge
{
    [[nodiscard]] inline glm::vec4 ToScriptQuaternion(const glm::quat& rotation)
    {
        return { rotation.x, rotation.y, rotation.z, rotation.w };
    }

    [[nodiscard]] inline glm::quat FromScriptQuaternion(const glm::vec4& value)
    {
        const f32 length = glm::length(value);
        if (!std::isfinite(length) || !(length > 1e-6f))
        {
            throw ScriptError("A rotation must be a non-zero quaternion, got ({}, {}, {}, {})",
                              value.x, value.y, value.z, value.w);
        }
        return glm::quat(value.w, value.x, value.y, value.z) / length;
    }
}
