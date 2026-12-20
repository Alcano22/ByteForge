#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Scene/Components/TransformComponent.h"

#include <entt/entt.hpp>

#include <unordered_map>

namespace ByteForge
{
    class PhysicsInterpolation
    {
    public:
        void BeginStep();
        void Record(entt::entity handle, const TransformComponent& previous, const TransformComponent& current);
        void SetAlpha(f32 alpha);

        void Reset();

        [[nodiscard]] TransformComponent Apply(entt::entity handle, const TransformComponent& local) const;

    private:
        struct Movement
        {
            TransformComponent Previous;
            TransformComponent Current;
        };

        std::unordered_map<entt::entity, Movement> m_Movements;
        f32 m_Alpha = 0.0f;
    };
}
