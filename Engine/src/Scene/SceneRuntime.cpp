#include "Engine/Scene/SceneRuntime.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Scene/ScenePhysics.h"
#include "Engine/Scene/SceneParticles.h"
#include "Engine/Scene/Entity.h"
#include "Engine/Scene/Components.h"
#include "Engine/Scene/Components/ParticleEmitterComponent.h"
#include "Engine/Core/Error.h"
#include "Engine/Input/Input.h"
#include "Engine/Audio/AudioSystem.h"
#include "Engine/Animation/AnimationSystem.h"
#include "Scripting/ScriptRuntime.h"

#include <utility>

namespace ByteForge
{
    SceneRuntime::SceneRuntime(Scene& scene, entt::registry& registry)
        : m_Scene(scene), m_Registry(registry) {}

    SceneRuntime::~SceneRuntime() { Stop(); }

    void SceneRuntime::Start()
    {
        if (m_Scripts) return;

        m_Scene.GetPhysics().EnsureBodiesCreated();

        m_Audio = MakeScope<AudioSystem>(m_Scene);
        m_Audio->Start();
        m_Audio->Update(0.0f);

        SceneParticles& particles = m_Scene.GetParticles();
        particles.Clear();

        m_Scripts = MakeScope<ScriptRuntime>(m_Scene, m_Registry);
        m_Scripts->Start();

        particles.PlayNewEmitters();
    }

    void SceneRuntime::Stop()
    {
        if (!m_Scripts) return;

        m_Scripts->Stop();
        m_Scripts.reset();

        if (m_Audio)
        {
            m_Audio->Stop();
            m_Audio.reset();
        }

        m_PendingDestroy.clear();
        m_PendingSceneLoad.reset();

        Input::ResetGamepadOutput();

        m_Scene.GetParticles().Clear();
    }

    void SceneRuntime::Update(const Timestep ts)
    {
        ScenePhysics& physics = m_Scene.GetPhysics();
        physics.EnsureBodiesCreated();

        m_Scripts->Update(ts);
        DispatchControllerHits();

        const f32 deltaTime = m_Scene.GetTime().GetDeltaTime();
        AnimationSystem::Update(m_Scene, deltaTime);

        physics.Step(deltaTime, [this](const f32 step) { m_Scripts->FixedUpdate(Timestep(step)); });

        m_Scene.GetParticles().PlayNewEmitters();
        m_Scene.GetParticles().Update(deltaTime);

        m_Audio->Update(ts.GetSeconds());

        FlushPendingDestroy();
    }

    void SceneRuntime::OnActiveChanged(const Entity root)
    {
        SyncActiveState(root);
        if (m_Scripts)
            m_Scripts->OnActiveChanged(root);
    }

    void SceneRuntime::QueueDestroyEntity(const UUID uuid) { m_PendingDestroy.push_back(uuid); }

    void SceneRuntime::RequestSceneLoad(const UUID sceneAsset) { m_PendingSceneLoad = sceneAsset; }

    std::optional<UUID> SceneRuntime::TakePendingSceneLoad() { return std::exchange(m_PendingSceneLoad, std::nullopt); }

    void SceneRuntime::PlayClipAtPoint(const UUID clip, const glm::vec3& position, const f32 volume)
    {
        if (!m_Audio)
            throw LogicError("SceneRuntime::PlayClipAtPoint: the runtime has not started");

        m_Audio->PlayClipAtPoint(clip, position, volume);
    }

    void SceneRuntime::ClickButton(const Entity button)
    {
        if (!m_Scripts)
            throw LogicError("SceneRuntime::ClickButton: the runtime has not started");

        m_Scripts->ClickButton(button);
    }

    void SceneRuntime::InvokeScriptEvent(const UUID entity, const UUID script, const std::string_view event)
    {
        if (m_Scripts)
            m_Scripts->InvokeScriptEvent(entity, script, event);
    }

    ScriptInstance* SceneRuntime::FindScriptInstance(const Entity entity, const UUID entry) const
    {
        return m_Scripts ? m_Scripts->FindInstance(entity.GetHandle(), entry) : nullptr;
    }

    void SceneRuntime::DispatchSensorEvent(const Entity self, const Entity other, const bool entered)
    {
        if (entered && (!self.IsActiveInHierarchy() || !other.IsActiveInHierarchy())) return;

        SceneRuntime* runtime = self.GetScene().GetRuntime();
        if (runtime == nullptr || !runtime->m_Scripts) return;

        runtime->m_Scripts->DispatchContact(self.GetHandle(),
            entered ? ContactEvent::SensorEnter : ContactEvent::SensorExit, other);
    }

    void SceneRuntime::DispatchCollisionEvent(const Entity self, const Entity other, const bool entered)
    {
        if (entered && (!self.IsActiveInHierarchy() || !other.IsActiveInHierarchy())) return;

        SceneRuntime* runtime = self.GetScene().GetRuntime();
        if (runtime == nullptr || !runtime->m_Scripts) return;

        runtime->m_Scripts->DispatchContact(
            self.GetHandle(), entered ? ContactEvent::CollisionEnter : ContactEvent::CollisionExit, other);
    }

    void SceneRuntime::SyncActiveState(const Entity entity)
    {
        const bool active = entity.IsActiveInHierarchy();

        if (const auto* emitter = entity.TryGetComponent<ParticleEmitterComponent>())
        {
            if (!active)
                m_Scene.GetParticles().Stop(entity);
            else if (emitter->PlayOnStart)
                m_Scene.GetParticles().Play(entity);
        }

        if (auto* source = entity.TryGetComponent<AudioSourceComponent>(); source != nullptr && !active)
            AudioSystem::Suspend(*source);

        if (auto* animator = entity.TryGetComponent<AnimatorComponent>(); animator != nullptr && active)
            AnimationSystem::Restart(*animator);

        for (const Entity child : entity.GetChildren())
            SyncActiveState(child);
    }

    void SceneRuntime::DispatchControllerHits()
    {
        if (!m_Scripts) return;

        std::vector<entt::entity> controllers;
        for (const entt::entity handle : m_Registry.view<CharacterController3DComponent>())
            controllers.push_back(handle);

        for (const entt::entity handle : controllers)
        {
            auto* controller = m_Registry.try_get<CharacterController3DComponent>(handle);
            if (controller == nullptr || controller->m_PendingHits.empty()) continue;

            const std::vector<ControllerHit3D> hits = std::exchange(controller->m_PendingHits, {});
            for (const ControllerHit3D& hit : hits)
            {
                const Entity other = m_Scene.FindEntityByUUID(hit.Collider);
                if (!other.IsValid()) continue;

                controller = m_Registry.valid(handle) ? m_Registry.try_get<CharacterController3DComponent>(handle)
                                                      : nullptr;
                if (controller == nullptr || !m_Scripts) break;

                controller->m_CurrentHit = hit;
                m_Scripts->DispatchContact(handle, ContactEvent::ControllerHit, other);
            }
        }
    }

    void SceneRuntime::FlushPendingDestroy()
    {
        const std::vector<UUID> pending = std::exchange(m_PendingDestroy, {});
        for (const UUID uuid : pending)
        {
            if (const Entity entity = m_Scene.FindEntityByUUID(uuid); entity.IsValid())
                m_Scene.DestroyEntity(entity);
        }
    }
}
