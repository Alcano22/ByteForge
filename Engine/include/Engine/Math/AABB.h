#pragma once

#include "Engine/Core/Core.h"

#include <glm/glm.hpp>

namespace ByteForge
{
    struct AABB
    {
        glm::vec3 Min{ 0.0f };
        glm::vec3 Max{ 0.0f };
    };

    [[nodiscard]] BYTEFORGE_API AABB TransformBounds(const AABB& box, const glm::mat4& transform);
}
