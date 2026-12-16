#include "Editor/Viewport/ParticleSystemPreview.h"

#include <Engine/Assets/AssetManager.h>
#include <Engine/Assets/ParticleSystem.h>
#include <Engine/Scene/Components/ParticleEmitterComponent.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/SceneParticles.h>

namespace ByteForge
{
    namespace
    {
        constexpr f32 RestartDelaySeconds = 0.5f;

        bool HasSystem(const Entity entity)
        {
            const auto* emitter = entity.TryGetComponent<ParticleEmitterComponent>();
            return emitter != nullptr && emitter->System.IsSet();
        }
    }

    void ParticleSystemPreview::Update(Scene* scene, const Entity selected, const bool editing, const f32 dt)
    {
        const bool previewable = editing && scene != nullptr && selected.IsValid() && HasSystem(selected);
        const UUID target = previewable ? selected.GetUUID() : UUID(0);

        if (scene != m_Scene || target != m_Target)
        {
            if (editing && scene != nullptr && scene == m_Scene && m_Target.IsSet())
            {
                if (const Entity previous = scene->FindEntityByUUID(m_Target))
                    scene->GetParticles().Stop(previous);
            }

            m_Scene = scene;
            m_Target = target;
            m_Paused = false;
            m_Stopped = false;
            m_Time = 0.0f;

            if (previewable)
                scene->GetParticles().Play(selected);
            return;
        }

        if (!previewable || !IsRunning()) return;

        SceneParticles& particles = scene->GetParticles();

        if (!particles.IsPlaying(selected))
        {
            particles.Play(selected);
            m_Time = 0.0f;
        }

        const auto& emitter = selected.GetComponent<ParticleEmitterComponent>();
        if (const Ref<ParticleSystemAsset> system = AssetManager::Load<ParticleSystemAsset>(emitter.System))
        {
            const ParticleSystemData& data = system->GetData();
            if (!data.Looping && m_Time > data.Duration + data.Lifetime.Max + RestartDelaySeconds)
            {
                particles.Play(selected);
                m_Time = 0.0f;
            }
        }

        particles.Update(dt);
        m_Time += dt;
    }

    bool ParticleSystemPreview::IsPreviewing(const Entity entity) const
    {
        return m_Target.IsSet() && entity.IsValid() && entity.GetUUID() == m_Target;
    }

    void ParticleSystemPreview::TogglePause()
    {
        if (m_Stopped)
        {
            Restart();
            return;
        }

        m_Paused = !m_Paused;
    }

    void ParticleSystemPreview::Restart()
    {
        const Entity target = GetTarget();
        if (!target) return;

        m_Scene->GetParticles().Play(target);
        m_Paused = false;
        m_Stopped = false;
        m_Time = 0.0f;
    }

    void ParticleSystemPreview::Stop()
    {
        const Entity target = GetTarget();
        if (!target) return;

        m_Scene->GetParticles().Stop(target);
        m_Stopped = true;
        m_Time = 0.0f;
    }

    Entity ParticleSystemPreview::GetTarget() const
    {
        return m_Scene != nullptr && m_Target.IsSet() ? m_Scene->FindEntityByUUID(m_Target) : Entity{};
    }
}
