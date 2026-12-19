#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Core/NonCopyable.h"

#include <entt/entt.hpp>

#include <limits>
#include <unordered_map>
#include <unordered_set>

namespace ByteForge
{
    class Entity;
    class Scene;
    class ParticleSimulation;

    class BYTEFORGE_API SceneParticles : NonCopyable
    {
    public:
        explicit SceneParticles(Scene& scene, entt::registry& registry);
        ~SceneParticles();

        void Play(Entity entity);
        void Stop(Entity entity);
        void StopEmitting(Entity entity);
        void PlayNewEmitters();

        [[nodiscard]] bool IsPlaying(Entity entity) const;
        [[nodiscard]] bool IsEmitting(Entity entity) const;

        [[nodiscard]] const ParticleSimulation* GetSimulation(entt::entity handle) const;

        void Update(f32 dt);
        void Dispatch();

        void Clear();

    private:
        void RemoveStale();

    private:
        struct Emitter;

        Scene& m_Scene;
        entt::registry& m_Registry;
        std::unordered_map<entt::entity, Scope<Emitter>> m_Emitters;
        std::unordered_set<entt::entity> m_Known;

        u64 m_LastDispatchFrame = std::numeric_limits<u64>::max();
    };
}
