#include "Engine/Scene/PhysicsInterpolation.h"

#include <algorithm>

namespace ByteForge
{
    void PhysicsInterpolation::BeginStep() { m_Movements.clear(); }

    void PhysicsInterpolation::Record(const entt::entity handle, const TransformComponent& previous,
                                      const TransformComponent& current)
    {
        m_Movements.insert_or_assign(handle, Movement{ .Previous = previous, .Current = current });
    }

    void PhysicsInterpolation::SetAlpha(const f32 alpha) { m_Alpha = std::clamp(alpha, 0.0f, 1.0f); }

    void PhysicsInterpolation::Reset()
    {
        m_Movements.clear();
        m_Alpha = 0.0f;
    }

    TransformComponent PhysicsInterpolation::Apply(const entt::entity handle, const TransformComponent& local) const
    {
        const auto it = m_Movements.find(handle);
        if (it == m_Movements.end()) return local;

        const auto& [previous, current] = it->second;

        TransformComponent result = local;
        if (local.Position == current.Position)
            result.Position = glm::mix(previous.Position, current.Position, m_Alpha);
        if (local.Rotation == current.Rotation)
            result.Rotation = glm::slerp(previous.Rotation, current.Rotation, m_Alpha);
        return result;
    }
}
