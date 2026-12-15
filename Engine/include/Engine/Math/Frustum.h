#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Math/AABB.h"

#include <glm/glm.hpp>

#include <array>
#include <span>

namespace ByteForge
{
    class BYTEFORGE_API Frustum
    {
    public:
        [[nodiscard]] static Frustum FromViewProjection(const glm::mat4& viewProjection);

        [[nodiscard]] bool Intersects(const AABB& box) const;

        [[nodiscard]] std::span<const glm::vec4, 6> GetPlanes() const { return m_Planes; }

    private:
        std::array<glm::vec4, 6> m_Planes{};
    };
}
