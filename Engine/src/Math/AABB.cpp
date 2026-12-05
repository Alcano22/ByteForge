#include "Engine/Math/AABB.h"

namespace ByteForge
{
    AABB TransformBounds(const AABB& box, const glm::mat4& transform)
    {
        const glm::vec3 center = (box.Min + box.Max) * 0.5f;
        const glm::vec3 extent = (box.Max - box.Min) * 0.5f;

        const glm::vec3 worldCenter = glm::vec3(transform * glm::vec4(center, 1.0f));

        const glm::mat3 linear(transform);
        glm::vec3 worldExtent(0.0f);
        for (glm::length_t column = 0; column < 3; ++column)
            worldExtent += glm::abs(linear[column]) * extent[column];

        return { .Min = worldCenter - worldExtent, .Max = worldCenter + worldExtent };
    }
}
