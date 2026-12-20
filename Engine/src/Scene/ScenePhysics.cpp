#include "Engine/Scene/ScenePhysics.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Scene/Entity.h"
#include "Engine/Scene/Components.h"
#include "Engine/Scene/Physics2DWorld.h"
#include "Engine/Scene/Physics3DWorld.h"
#include "Engine/Scene/Collider3DQueries.h"

namespace ByteForge
{
    ScenePhysics::ScenePhysics(Scene& scene, entt::registry& registry)
        : m_Scene(scene), m_Registry(registry)
    {
        Reset();
    }

    ScenePhysics::~ScenePhysics()
    {
        Release2D();
        Release3D();
    }

    void ScenePhysics::Reset()
    {
        Release2D();
        Release3D();

        m_Accumulator = 0.0f;
        m_Interpolation.Reset();

        m_World2D = MakeScope<Physics2DWorld>();
        m_Registry.on_destroy<Rigidbody2DComponent>().connect<&Physics2DWorld::OnRigidbodyDestroyed>(*m_World2D);
    }

    void ScenePhysics::EnsureBodiesCreated()
    {
        m_World2D->EnsureBodiesCreated(m_Scene);
        if (Physics3DWorld* world = Use3D())
            world->EnsureBodiesCreated(m_Scene);
    }

    void ScenePhysics::Step(const f32 ts, const std::function<void(f32)>& onFixedStep)
    {
        m_Accumulator += ts;

        i32 steps = 0;
        while (m_Accumulator >= FixedTimestep && steps < MaxStepsPerFrame)
        {
            m_Interpolation.BeginStep();
            if (onFixedStep)
                RunFixedStep(onFixedStep);

            m_World2D->Step(FixedTimestep, m_Scene);
            if (m_World3D)
                m_World3D->Step(FixedTimestep, m_Scene);

            m_Accumulator -= FixedTimestep;
            ++steps;
        }

        if (m_Accumulator >= FixedTimestep)
            m_Accumulator = 0.0f;

        m_Interpolation.SetAlpha(m_Accumulator / FixedTimestep);
    }

    void ScenePhysics::RunFixedStep(const std::function<void(f32)>& onFixedStep)
    {
        std::vector<std::pair<Entity, TransformComponent>> before;
        const auto remember = [&before](const Entity entity)
        {
            before.emplace_back(entity, entity.GetComponent<TransformComponent>());
        };

        m_Scene.Each<CharacterController3DComponent>(
            [&remember](const Entity entity, const CharacterController3DComponent&) { remember(entity); });
        m_Scene.Each<Rigidbody3DComponent>([&remember](const Entity entity, const Rigidbody3DComponent& rigidbody)
        {
            if (rigidbody.Type == Rigidbody3DComponent::BodyType::Kinematic)
                remember(entity);
        });

        onFixedStep(FixedTimestep);

        for (const auto& [entity, previous] : before)
        {
            if (!entity.IsValid()) continue;

            const auto& current = entity.GetComponent<TransformComponent>();
            if (current != previous)
                m_Interpolation.Record(entity.GetHandle(), previous, current);
        }
    }

    void ScenePhysics::EnsureRuntimeBody(const Entity entity)
    {
        m_World2D->EnsureBodyCreated(entity);

        if (entity.HasComponent<Rigidbody3DComponent>() || entity.HasComponent<CharacterController3DComponent>())
        {
            if (Physics3DWorld* world = Use3D())
                world->EnsureBodyCreated(entity);
        }
    }

    void ScenePhysics::SyncRuntimeBodies(const Entity root)
    {
        const TransformComponent world = root.GetWorldTransform();

        if (const auto* rigidbody = root.TryGetComponent<Rigidbody2DComponent>();
            rigidbody != nullptr && rigidbody->HasRuntimeBody())
        {
            rigidbody->Teleport({ world.Position.x, world.Position.y }, world.GetRotation2D());
        }

        if (const auto* rigidbody = root.TryGetComponent<Rigidbody3DComponent>();
            rigidbody != nullptr && rigidbody->HasRuntimeBody())
        {
            rigidbody->Teleport(world.Position, world.Rotation);
        }

        if (m_World3D && root.HasComponent<CharacterController3DComponent>())
            m_World3D->TeleportCharacter(root, world.Position);

        for (const Entity child : m_Scene.GetChildren(root))
            SyncRuntimeBodies(child);
    }

    void ScenePhysics::RebuildRuntimeBody(const Entity entity)
    {
        m_World2D->RebuildBody(entity);
        if (m_World3D)
        {
            m_World3D->RebuildBody(entity);
            m_World3D->RebuildCharacter(entity);
        }
    }

    void ScenePhysics::OnCollidersChanged(const Entity entity)
    {
        const auto* body2D = entity.TryGetComponent<Rigidbody2DComponent>();
        const Entity owner3D = FindRigidbody3DOwner(entity);

        const bool built = (body2D != nullptr && body2D->HasRuntimeBody()) ||
                           (owner3D.IsValid() && owner3D.GetComponent<Rigidbody3DComponent>().HasRuntimeBody());

        if (built || m_Scene.IsRunning())
            RebuildRuntimeBody(entity);
    }

    void ScenePhysics::OnActiveChanged(const Entity root)
    {
        if (m_World3D)
            m_World3D->RebuildParentBody(root);

        SyncActiveState(root);
    }

    void ScenePhysics::MoveCharacter3D(const Entity entity, const glm::vec3& displacement)
    {
        EnsureRuntimeBody(entity);
        if (!m_World3D || m_Scene.GetTime().GetTimeScale() <= 0.0f) return;

        const f32 dt = m_Scene.GetTime().GetDeltaTime();
        m_World3D->MoveCharacter(entity, displacement, dt > 0.0f ? dt : ScenePhysics::FixedTimestep);
    }

    RaycastHit2D ScenePhysics::Raycast2D(const glm::vec2& origin, const glm::vec2& direction,
                                         const f32 maxDistance, const u32 layerMask) const
    {
        return m_World2D->Raycast2D(origin, direction, maxDistance, m_Scene, layerMask);
    }

    RaycastHit3D ScenePhysics::Raycast3D(const glm::vec3& origin, const glm::vec3& direction,
                                         const f32 maxDistance, const QueryFilter3D& filter) const
    {
        return m_World3D ? m_World3D->Raycast(origin, direction, maxDistance, m_Scene, filter) : RaycastHit3D{};
    }

    std::vector<RaycastHit3D> ScenePhysics::RaycastAll3D(const glm::vec3& origin, const glm::vec3& direction,
                                                         const f32 maxDistance, const QueryFilter3D& filter) const
    {
        return m_World3D ? m_World3D->RaycastAll(origin, direction, maxDistance, m_Scene, filter)
                         : std::vector<RaycastHit3D>{};
    }

    RaycastHit3D ScenePhysics::ShapeCast3D(const QueryShape3D& shape, const glm::vec3& origin,
                                           const glm::quat& rotation, const glm::vec3& direction,
                                           const f32 maxDistance, const QueryFilter3D& filter) const
    {
        return m_World3D ? m_World3D->ShapeCast(shape, origin, rotation, direction, maxDistance, m_Scene, filter)
                         : RaycastHit3D{};
    }

    std::vector<Entity> ScenePhysics::Overlap3D(const QueryShape3D& shape, const glm::vec3& position,
                                                const glm::quat& rotation, const QueryFilter3D& filter) const
    {
        return m_World3D ? m_World3D->Overlap(shape, position, rotation, m_Scene, filter) : std::vector<Entity>{};
    }

    void ScenePhysics::SyncActiveState(const Entity entity)
    {
        m_World2D->SyncActiveState(entity);

        if (!entity.IsActiveInHierarchy())
        {
            if (m_World3D)
                m_World3D->ReleaseInactive(entity);
        } else if (m_Scene.IsRunning())
            EnsureRuntimeBody(entity);

        for (const Entity child : m_Scene.GetChildren(entity))
            SyncActiveState(child);
    }

    Physics3DWorld* ScenePhysics::Use3D()
    {
        if (m_World3D) return m_World3D.get();

        if (m_Registry.view<Rigidbody3DComponent>().empty() &&
            m_Registry.view<CharacterController3DComponent>().empty())
            return nullptr;

        m_World3D = MakeScope<Physics3DWorld>();
        m_Registry.on_destroy<Rigidbody3DComponent>().connect<&Physics3DWorld::OnRigidbodyDestroyed>(*m_World3D);
        m_Registry.on_destroy<CharacterController3DComponent>()
                  .connect<&Physics3DWorld::OnCharacterDestroyed>(*m_World3D);
        return m_World3D.get();
    }

    void ScenePhysics::Release2D()
    {
        if (!m_World2D) return;

        m_Registry.on_destroy<Rigidbody2DComponent>().disconnect<&Physics2DWorld::OnRigidbodyDestroyed>(*m_World2D);
        m_World2D.reset();
    }

    void ScenePhysics::Release3D()
    {
        if (!m_World3D) return;

        m_Registry.on_destroy<Rigidbody3DComponent>().disconnect<&Physics3DWorld::OnRigidbodyDestroyed>(*m_World3D);
        m_Registry.on_destroy<CharacterController3DComponent>()
                  .disconnect<&Physics3DWorld::OnCharacterDestroyed>(*m_World3D);
        m_World3D.reset();
    }
}
