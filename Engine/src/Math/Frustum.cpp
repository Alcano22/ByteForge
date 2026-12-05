#include "Engine/Math/Frustum.h"

#include <cmath>

namespace ByteForge
{
    Frustum Frustum::FromViewProjection(const glm::mat4& viewProjection)
    {
        const auto row = [&viewProjection](const glm::length_t index)
        {
            return glm::vec4(viewProjection[0][index], viewProjection[1][index],
                             viewProjection[2][index], viewProjection[3][index]);
        };

        const glm::vec4 x = row(0);
        const glm::vec4 y = row(1);
        const glm::vec4 z = row(2);
        const glm::vec4 w = row(3);

        Frustum frustum;
        frustum.m_Planes = {
            w + x,
            w - x,
            w + y,
            w - y,
            z,
            w - z
        };

        for (glm::vec4& plane : frustum.m_Planes)
        {
            const f32 length = glm::length(glm::vec3(plane));
            if (length > 0.0f)
                plane /= length;
        }

        return frustum;
    }

    bool Frustum::Intersects(const AABB& box) const
    {
        for (const glm::vec4& plane : m_Planes)
        {
            const glm::vec3 corner(plane.x >= 0.0f ? box.Max.x : box.Min.x,
                                   plane.y >= 0.0f ? box.Max.y : box.Min.y,
                                   plane.z >= 0.0f ? box.Max.z : box.Min.z);

            if (glm::dot(glm::vec3(plane), corner) + plane.w < 0.0f)
                return false;
        }

        return true;
    }
}
