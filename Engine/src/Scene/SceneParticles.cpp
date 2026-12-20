#include "Engine/Scene/SceneParticles.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Scene/Entity.h"
#include "Scene/ParticleEmission.h"
#include "Engine/Scene/Components/TransformComponent.h"
#include "Engine/Scene/Components/ParticleEmitterComponent.h"
#include "Engine/Core/Random.h"
#include "Engine/Assets/AssetManager.h"
#include "Engine/Assets/ParticleSystem.h"
#include "Engine/Renderer/Renderer.h"
#include "Renderer/ParticleSimulation.h"

#include <algorithm>

namespace ByteForge
{
    struct SceneParticles::Emitter
    {
        UUID System{ 0 };
        u32 Seed = 0;
        EmissionState Emission;

        f32 PendingDelta = 0.0f;
        u32 PendingEmit = 0;

        Scope<ParticleSimulation> Simulation;
    };

    SceneParticles::SceneParticles(Scene& scene, entt::registry& registry)
        : m_Scene(scene), m_Registry(registry) {}

    SceneParticles::~SceneParticles() = default;

    void SceneParticles::Play(const Entity entity)
    {
        const auto* component = entity.TryGetComponent<ParticleEmitterComponent>();
        if (component == nullptr) return;

        m_Known.insert(entity.GetHandle());
        if (!component->System.IsSet() || !entity.IsActiveInHierarchy()) return;

        auto emitter = MakeScope<Emitter>();
        emitter->System = component->System;
        emitter->Seed = component->Seed != 0 ? component->Seed : static_cast<u32>(Random::EntropySeed());

        m_Emitters.insert_or_assign(entity.GetHandle(), std::move(emitter));
    }

    void SceneParticles::Stop(const Entity entity)
    {
        m_Known.insert(entity.GetHandle());
        m_Emitters.erase(entity.GetHandle());
    }

    void SceneParticles::StopEmitting(const Entity entity)
    {
        m_Known.insert(entity.GetHandle());

        if (const auto it = m_Emitters.find(entity.GetHandle()); it != m_Emitters.end())
            it->second->Emission.Emitting = false;
    }

    void SceneParticles::PlayNewEmitters()
    {
        std::erase_if(m_Known, [this](const entt::entity handle)
        {
            return !m_Registry.valid(handle) || !m_Registry.all_of<ParticleEmitterComponent>(handle);
        });

        for (const auto handle : m_Registry.view<ParticleEmitterComponent>())
        {
            if (m_Known.insert(handle).second && m_Registry.get<ParticleEmitterComponent>(handle).PlayOnStart)
                Play(Entity(handle, &m_Scene));
        }
    }

    bool SceneParticles::IsPlaying(const Entity entity) const { return m_Emitters.contains(entity.GetHandle()); }

    bool SceneParticles::IsEmitting(const Entity entity) const
    {
        const auto it = m_Emitters.find(entity.GetHandle());
        return it != m_Emitters.end() && it->second->Emission.Emitting;
    }

    const ParticleSimulation* SceneParticles::GetSimulation(const entt::entity handle) const
    {
        const auto it = m_Emitters.find(handle);
        return it != m_Emitters.end() ? it->second->Simulation.get() : nullptr;
    }

    void SceneParticles::RemoveStale()
    {
        std::erase_if(m_Emitters, [&](const auto& entry)
        {
            const auto& [handle, emitter] = entry;
            if (!m_Registry.valid(handle))
                return true;

            const auto* component = m_Registry.try_get<ParticleEmitterComponent>(handle);
            return component == nullptr || component->System != emitter->System;
        });
    }

    void SceneParticles::Update(const f32 dt)
    {
        RemoveStale();

        for (auto& [handle, emitter] : m_Emitters)
        {
            const Ref<ParticleSystemAsset> system = AssetManager::Load<ParticleSystemAsset>(emitter->System);
            if (!system)
                continue;

            const ParticleSystemData& data = system->GetData();
            const u32 spawned = AdvanceEmission(emitter->Emission, data, dt);

            emitter->PendingDelta += dt;
            emitter->PendingEmit = std::min(emitter->PendingEmit + spawned, data.MaxParticles);
        }
    }

    void SceneParticles::Dispatch()
    {
        if (Renderer::IsFrameSkipped()) return;

        const u64 frame = Renderer::GetFrameNumber();
        if (frame == m_LastDispatchFrame) return;
        m_LastDispatchFrame = frame;

        RemoveStale();

        for (auto& [handle, emitter] : m_Emitters)
        {
            const Ref<ParticleSystemAsset> system = AssetManager::Load<ParticleSystemAsset>(emitter->System);
            if (!system) continue;

            const ParticleSystemData& data = system->GetData();

            if (!emitter->Simulation || emitter->Simulation->GetCapacity() != data.MaxParticles)
                emitter->Simulation = MakeScope<ParticleSimulation>(data.MaxParticles, emitter->Seed);

            const glm::mat4 world = m_Scene.GetRenderTransform(Entity(handle, &m_Scene)).GetMatrix();
            emitter->Simulation->Dispatch(data, world, emitter->PendingDelta, emitter->PendingEmit);

            emitter->PendingDelta = 0.0f;
            emitter->PendingEmit = 0;
        }
    }

    void SceneParticles::Clear()
    {
        m_Emitters.clear();
        m_Known.clear();
    }
}
