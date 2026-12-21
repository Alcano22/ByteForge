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
#include "Engine/Scripting/ComponentReference.h"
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

        m_PendingRemovals.clear();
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

        m_Scripts->LateUpdate();

        m_Scene.GetParticles().PlayNewEmitters();
        m_Scene.GetParticles().Update(deltaTime);

        m_Audio->Update(ts.GetSeconds());

        FlushPendingRemovals();
        FlushPendingDestroy();
    }

    void SceneRuntime::OnActiveChanged(const Entity root)
    {
        SyncActiveState(root);
        if (m_Scripts)
            m_Scripts->OnActiveChanged(root);
    }

    void SceneRuntime::QueueDestroyEntity(const UUID uuid) { m_PendingDestroy.push_back(uuid); }

    bool SceneRuntime::AddComponent(const Entity entity, const std::string& type)
    {
        if (!IsBuiltInComponent(type))
            return m_Scripts && m_Scripts->AddScript(entity, type);

        const UUID id = entity.GetUUID();
        std::erase_if(m_PendingRemovals, [&](const PendingRemoval& removal)
        {
            return removal.Entity == id && removal.Type == type;
        });
        return AddBuiltInComponent(entity, type);
    }

    bool SceneRuntime::QueueRemoveComponent(const Entity entity, const std::string& type)
    {
        if (!IsRemovableComponent(type))
            return false;

        m_PendingRemovals.push_back({ .Entity = entity.GetUUID(), .Type = type });
        return true;
    }

    void SceneRuntime::QueueRemoveScript(const UUID entity, const UUID script)
    {
        m_PendingRemovals.push_back({ .Entity = entity, .Script = script });
    }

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

    void SceneRuntime::FlushPendingRemovals()
    {
        const std::vector<PendingRemoval> pending = std::exchange(m_PendingRemovals, {});
        for (const PendingRemoval& removal : pending)
        {
            const Entity entity = m_Scene.FindEntityByUUID(removal.Entity);
            if (!entity.IsValid()) continue;

            if (removal.Script.IsSet())
                m_Scripts->RemoveScript(entity, removal.Script);
            else
                RemoveBuiltInComponent(entity, removal.Type);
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
