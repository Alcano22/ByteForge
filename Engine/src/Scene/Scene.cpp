#include "Engine/Scene/Scene.h"
#include "Engine/Scene/Components.h"
#include "Engine/Scene/ComponentRegistry.h"
#include "Engine/Scene/Entity.h"
#include "Engine/Scene/Physics2DWorld.h"
#include "Engine/Scene/Physics3DWorld.h"
#include "Engine/Scene/RaycastHit2D.h"
#include "Engine/Scene/RaycastHit3D.h"
#include "Engine/Scene/SceneSerializer.h"
#include "Engine/Scene/SceneCamera.h"
#include "Engine/Core/Log.h"
#include "Engine/Input/Input.h"
#include "Engine/Assets/AssetRegistry.h"
#include "Engine/Assets/AssetManager.h"
#include "Engine/Assets/Prefab.h"
#include "Engine/Audio/AudioSystem.h"
#include "Engine/Animation/AnimationSystem.h"
#include "Engine/Scripting/ScriptField.h"
#include "Scripting/ScriptRuntime.h"

#include <nlohmann/json.hpp>
#include <glm/gtc/matrix_inverse.hpp>

#include <algorithm>
#include <format>
#include <fstream>
#include <optional>
#include <utility>
#include <unordered_map>
#include <variant>
#include <vector>

namespace ByteForge
{
    namespace
    {
        void RemapSubtreeReferences(const Scene& scene, const Entity root, const std::unordered_map<UUID, UUID>& remap)
        {
            if (auto* component = root.TryGetComponent<ScriptComponent>())
            {
                for (ScriptEntry& script : component->Scripts)
                {
                    for (auto& [name, value] : script.Fields)
                    {
                        auto* reference = std::get_if<EntityRef>(&value);
                        if (reference == nullptr) continue;

                        if (const auto it = remap.find(reference->Id); it != remap.end())
                            reference->Id = it->second;
                    }
                }
            }

            for (const Entity child : scene.GetChildren(root))
                RemapSubtreeReferences(scene, child, remap);
        }

        constexpr f32 MinScaleMagnitude = 1e-6f;

        f32 SafeDivide(const f32 value, const f32 divisor)
        {
            return std::abs(divisor) < MinScaleMagnitude ? value : value / divisor;
        }

        void InsertAtIndex(std::vector<UUID>& list, const UUID id, const i32 index)
        {
            const usize position = index < 0 ? list.size() : std::min(static_cast<usize>(index), list.size());
            list.insert(list.begin() + static_cast<isize>(position), id);
        }

        TransformComponent ComposeTransforms(const TransformComponent& parentWorld, const TransformComponent& local)
        {
            TransformComponent world;
            world.Position = parentWorld.Position + parentWorld.Rotation * (parentWorld.Scale * local.Position);
            world.Rotation = glm::normalize(parentWorld.Rotation * local.Rotation);
            world.Scale = parentWorld.Scale * local.Scale;
            return world;
        }

        TransformComponent MakeLocalTransform(const TransformComponent& parentWorld, const TransformComponent& world)
        {
            const glm::quat inverse = glm::conjugate(parentWorld.Rotation);
            const glm::vec3 unrotated = inverse * (world.Position - parentWorld.Position);

            TransformComponent local;
            local.Position = {
                SafeDivide(unrotated.x, parentWorld.Scale.x),
                SafeDivide(unrotated.y, parentWorld.Scale.y),
                SafeDivide(unrotated.z, parentWorld.Scale.z)
            };
            local.Rotation = glm::normalize(inverse * world.Rotation);
            local.Scale = {
                SafeDivide(world.Scale.x, parentWorld.Scale.x),
                SafeDivide(world.Scale.y, parentWorld.Scale.y),
                SafeDivide(world.Scale.z, parentWorld.Scale.z)
            };
            return local;
        }
    }

    Scene::Scene() { ResetPhysicsWorld(); }

    Scene::~Scene()
    {
        OnRuntimeStop();

        m_Registry.on_destroy<Rigidbody2DComponent>()
                  .disconnect<&Physics2DWorld::OnRigidbodyDestroyed>(*m_PhysicsWorld);
        if (m_Physics3DWorld)
        {
            m_Registry.on_destroy<Rigidbody3DComponent>()
                      .disconnect<&Physics3DWorld::OnRigidbodyDestroyed>(*m_Physics3DWorld);
            m_Registry.on_destroy<CharacterController3DComponent>()
                      .disconnect<&Physics3DWorld::OnCharacterDestroyed>(*m_Physics3DWorld);
        }
    }

    Entity Scene::CreateEntity(const std::string& name) { return CreateEntityWithUUID(UUID(), name); }

    Entity Scene::CreateEntityWithUUID(const UUID uuid, const std::string& name)
    {
        if (m_EntityByUUID.contains(uuid))
        {
            throw Error("Scene::CreateEntityWithUUID: an entity with UUID {} already exists",
                        static_cast<u64>(uuid));
        }

        const Entity entity(m_Registry.create(), this);
        entity.AddComponent<UUIDComponent>(UUIDComponent{ uuid });
        entity.AddComponent<TransformComponent>();
        entity.AddComponent<RelationshipComponent>();
        entity.AddComponent<TagComponent>(name.empty() ? std::string("Entity") : name);

        m_EntityByUUID.emplace(uuid, entity.m_Handle);

        m_RootOrder.push_back(uuid);
        return entity;
    }

    void Scene::DestroyEntity(const Entity entity)
    {
        for (const Entity child : GetChildren(entity))
            DestroyEntity(child);

        if (const Entity parent = GetParent(entity); parent.IsValid())
            std::erase(m_Registry.get<RelationshipComponent>(parent.m_Handle).Children, entity.GetUUID());

        if (const auto* id = m_Registry.try_get<UUIDComponent>(entity.m_Handle))
        {
            m_EntityByUUID.erase(id->ID);

            std::erase(m_RootOrder, id->ID);
        }

        m_Registry.destroy(entity.m_Handle);
    }

    void Scene::QueueDestroyEntity(const UUID uuid) { m_PendingDestroy.push_back(uuid); }

    void Scene::FlushPendingDestroy()
    {
        const std::vector<UUID> pending = std::exchange(m_PendingDestroy, {});
        for (const UUID uuid : pending)
        {
            if (const Entity entity = FindEntityByUUID(uuid); entity.IsValid())
                DestroyEntity(entity);
        }
    }

    Entity Scene::DuplicateEntity(const Entity source)
    {
        if (!source.IsValid() || source.m_Scene != this)
            throw LogicError("Scene::DuplicateEntity: the entity does not belong to this scene");

        const Entity copy = CopySubtree(source);
        if (const Entity parent = GetParent(source); parent.IsValid())
            SetParent(copy, parent, false);

        return copy;
    }

    Entity Scene::CopySubtree(const Entity source)
    {
        if (!source.IsValid())
            throw LogicError("Scene::CopySubtree: the source entity is not valid");

        std::unordered_map<UUID, UUID> remap;
        const Entity copy = CopyEntityTree(source, remap);

        RemapEntityReferences(copy, remap);
        return copy;
    }

    void Scene::RemapEntityReferences(const Entity root, const std::unordered_map<UUID, UUID>& remap) const
    {
        RemapSubtreeReferences(*this, root, remap);
    }

    Entity Scene::CopyEntityTree(const Entity source, std::unordered_map<UUID, UUID>& remap)
    {
        const Scene& sourceScene = *source.m_Scene;

        const Entity copy = CreateEntity(source.GetTag());
        ComponentRegistry::CopyAll(source, copy);
        remap.emplace(source.GetUUID(), copy.GetUUID());

        for (const Entity child : sourceScene.GetChildren(source))
            SetParent(CopyEntityTree(child, remap), copy, false);

        return copy;
    }

    Entity Scene::FindEntityByUUID(const UUID uuid) const
    {
        const auto it = m_EntityByUUID.find(uuid);
        return it != m_EntityByUUID.end() ? Entity(it->second, const_cast<Scene*>(this)) : Entity{};
    }

    Entity Scene::FindEntityByPickingId(const u32 pickingId)
    {
        if (pickingId == 0)
            return {};

        const auto handle = static_cast<entt::entity>(pickingId - 1);
        return m_Registry.valid(handle) ? Entity(handle, this) : Entity{};
    }

    Entity Scene::GetPrimaryCamera()
    {
        for (const auto handle : m_Registry.view<CameraComponent>())
        {
            if (m_Registry.get<CameraComponent>(handle).Primary)
                return Entity(handle, this);
        }

        return {};
    }

    void Scene::SetParent(const Entity child, const Entity parent, const bool keepWorldTransform, const i32 index)
    {
        if (!child.IsValid() || child.m_Scene != this)
            throw LogicError("Scene::SetParent: the child does not belong to this scene");

        if (parent.IsValid())
        {
            if (parent.m_Scene != this)
                throw LogicError("Scene::SetParent: the parent does not belong to this scene");

            if (parent == child || IsDescendantOf(parent, child))
                throw LogicError("Scene::SetParent: the new parent is the entity itself or one of its descendants");
        }

        const TransformComponent world = GetWorldTransform(child);
        const UUID childId = child.GetUUID();

        if (const Entity oldParent = GetParent(child); oldParent.IsValid())
            std::erase(m_Registry.get<RelationshipComponent>(oldParent.m_Handle).Children, childId);
        else
            std::erase(m_RootOrder, childId);

        m_Registry.get<RelationshipComponent>(child.m_Handle).Parent = parent.IsValid() ? parent.GetUUID() : UUID(0);

        if (parent.IsValid())
            InsertAtIndex(m_Registry.get<RelationshipComponent>(parent.m_Handle).Children, childId, index);
        else
            InsertAtIndex(m_RootOrder, childId, index);

        if (keepWorldTransform)
            SetWorldTransform(child, world);
    }

    Entity Scene::GetParent(const Entity entity) const
    {
        const auto* relationship = m_Registry.try_get<RelationshipComponent>(entity.m_Handle);
        if (relationship == nullptr || !relationship->Parent.IsSet())
            return {};

        return FindEntityByUUID(relationship->Parent);
    }

    std::vector<Entity> Scene::GetChildren(const Entity entity) const
    {
        std::vector<Entity> children;

        const auto* relationship = m_Registry.try_get<RelationshipComponent>(entity.m_Handle);
        if (relationship == nullptr)
            return children;

        children.reserve(relationship->Children.size());
        for (const UUID id : relationship->Children)
        {
            if (const Entity child = FindEntityByUUID(id); child.IsValid())
                children.push_back(child);
        }

        return children;
    }

    std::vector<Entity> Scene::GetRootEntities() const
    {
        std::vector<Entity> roots;
        roots.reserve(m_RootOrder.size());

        for (const UUID id : m_RootOrder)
        {
            if (const Entity root = FindEntityByUUID(id); root.IsValid())
                roots.push_back(root);
        }

        return roots;
    }

    bool Scene::IsDescendantOf(const Entity entity, const Entity ancestor) const
    {
        for (Entity current = GetParent(entity); current.IsValid(); current = GetParent(current))
        {
            if (current == ancestor)
                return true;
        }

        return false;
    }

    i32 Scene::GetSiblingIndex(const Entity entity) const
    {
        if (!entity.IsValid())
            return -1;

        const Entity parent = GetParent(entity);
        const std::vector<UUID>& siblings = parent.IsValid()
                                          ? m_Registry.get<RelationshipComponent>(parent.m_Handle).Children
                                          : m_RootOrder;

        const auto it = std::ranges::find(siblings, entity.GetUUID());
        return it != siblings.end() ? static_cast<i32>(it - siblings.begin()) : -1;
    }

    TransformComponent Scene::GetWorldTransform(const Entity entity) const
    {
        const auto& local = m_Registry.get<TransformComponent>(entity.m_Handle);

        const Entity parent = GetParent(entity);
        if (!parent.IsValid())
            return local;

        return ComposeTransforms(GetWorldTransform(parent), local);
    }

    void Scene::SetWorldTransform(const Entity entity, const TransformComponent& world)
    {
        auto& local = m_Registry.get<TransformComponent>(entity.m_Handle);

        const Entity parent = GetParent(entity);
        local = parent.IsValid() ? MakeLocalTransform(GetWorldTransform(parent), world) : world;
    }

    void Scene::ResetPhysicsWorld()
    {
        auto destroyed = m_Registry.on_destroy<Rigidbody2DComponent>();
        if (m_PhysicsWorld)
            destroyed.disconnect<&Physics2DWorld::OnRigidbodyDestroyed>(*m_PhysicsWorld);

        m_PhysicsWorld = MakeScope<Physics2DWorld>();
        destroyed.connect<&Physics2DWorld::OnRigidbodyDestroyed>(*m_PhysicsWorld);

        if (m_Physics3DWorld)
        {
            m_Registry.on_destroy<Rigidbody3DComponent>()
                      .disconnect<&Physics3DWorld::OnRigidbodyDestroyed>(*m_Physics3DWorld);
            m_Registry.on_destroy<CharacterController3DComponent>()
                      .disconnect<&Physics3DWorld::OnCharacterDestroyed>(*m_Physics3DWorld);
            m_Physics3DWorld.reset();
        }
    }

    Physics3DWorld* Scene::UsePhysics3D()
    {
        if (!m_Physics3DWorld)
        {
            if (m_Registry.view<Rigidbody3DComponent>().empty() &&
                m_Registry.view<CharacterController3DComponent>().empty())
                return nullptr;

            m_Physics3DWorld = MakeScope<Physics3DWorld>();
            m_Registry.on_destroy<Rigidbody3DComponent>()
                      .connect<&Physics3DWorld::OnRigidbodyDestroyed>(*m_Physics3DWorld);
            m_Registry.on_destroy<CharacterController3DComponent>()
                      .connect<&Physics3DWorld::OnCharacterDestroyed>(*m_Physics3DWorld);
        }
        return m_Physics3DWorld.get();
    }

    u32 Scene::ToPickingId(const entt::entity handle)
    {
        return static_cast<u32>(entt::to_integral(handle)) + 1u;
    }

    const TransformComponent& Scene::GetCachedWorldTransform(const entt::entity handle, WorldCache& cache) const
    {
        if (const auto it = cache.find(handle); it != cache.end())
            return it->second;

        const auto& local = m_Registry.get<TransformComponent>(handle);
        const Entity parent = GetParent(Entity(handle, const_cast<Scene*>(this)));

        const TransformComponent world = parent.IsValid()
            ? ComposeTransforms(GetCachedWorldTransform(parent.m_Handle, cache), local)
            : local;
        return cache.emplace(handle, world).first->second;
    }

    void Scene::OnUpdateRuntime(const Timestep ts)
    {
        OnRuntimeStart();

        m_PhysicsWorld->EnsureBodiesCreated(*this);
        if (Physics3DWorld* physics = UsePhysics3D())
            physics->EnsureBodiesCreated(*this);

        m_ScriptRuntime->Update(ts);
        DispatchControllerHits();
        AnimationSystem::Update(*this, ts.GetSeconds());
        m_PhysicsWorld->Step(ts.GetSeconds(), *this);
        if (m_Physics3DWorld)
            m_Physics3DWorld->Step(ts.GetSeconds(), *this);

        m_AudioSystem->Update(ts.GetSeconds());

        FlushPendingDestroy();
        ApplyPendingSceneLoad();
    }

    void Scene::OnStepRuntime()
    {
        OnUpdateRuntime(Timestep(Physics2DWorld::FixedTimestep));
    }

    void Scene::OnRuntimeStart()
    {
        if (m_ScriptRuntime) return;

        m_PhysicsWorld->EnsureBodiesCreated(*this);
        if (Physics3DWorld* physics = UsePhysics3D())
            physics->EnsureBodiesCreated(*this);

        m_AudioSystem = MakeScope<AudioSystem>(*this);
        m_AudioSystem->Start();
        m_AudioSystem->Update(0.0f);

        m_ScriptRuntime = MakeScope<ScriptRuntime>(*this);
        m_ScriptRuntime->Start();
    }

    void Scene::OnRuntimeStop()
    {
        if (!m_ScriptRuntime) return;

        m_ScriptRuntime->Stop();
        m_ScriptRuntime.reset();

        if (m_AudioSystem)
        {
            m_AudioSystem->Stop();
            m_AudioSystem.reset();
        }

        Input::ResetGamepadOutput();
    }

    void Scene::RequestSceneLoad(const UUID sceneAsset) { m_PendingSceneLoad = sceneAsset; }

    void Scene::ApplyPendingSceneLoad()
    {
        if (!m_PendingSceneLoad) return;

        const UUID handle = *m_PendingSceneLoad;
        m_PendingSceneLoad.reset();

        AssetMetadata metadata;
        if (!AssetRegistry::TryGetMetadata(handle, metadata) || metadata.Type != AssetType::Scene)
        {
            CORE_ERROR("Cannot load scene {}: it is not a scene asset", static_cast<u64>(handle));
            return;
        }

        const std::string name = ToGenericUtf8(metadata.Path);

        const Result<nlohmann::json> data = AssetRegistry::ReadJson(handle);
        if (!data)
        {
            CORE_ERROR("Cannot load scene '{}': {}", name, data.error());
            return;
        }
        if (!data->is_object() || !data->contains("entities"))
        {
            CORE_ERROR("Cannot load scene '{}': the file is not a valid scene", name);
            return;
        }

        OnRuntimeStop();

        try
        {
            SceneSerializer::Deserialize(*this, *data);
            Prefab::SyncAllInstances(*this);
        } catch (const std::exception& e)
        {
            CORE_ERROR("Scene '{}' could not be loaded completely: {}", name, e.what());
        }

        OnRuntimeStart();
        CORE_INFO("Loaded scene '{}'", name);
    }

    void Scene::EnsureRuntimeBody(const Entity entity)
    {
        if (m_PhysicsWorld)
            m_PhysicsWorld->EnsureBodyCreated(entity);

        if (entity.HasComponent<Rigidbody3DComponent>() || entity.HasComponent<CharacterController3DComponent>())
        {
            if (Physics3DWorld* physics = UsePhysics3D())
                physics->EnsureBodyCreated(entity);
        }
    }

    void Scene::SyncRuntimeBodies(const Entity root)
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

        if (m_Physics3DWorld && root.HasComponent<CharacterController3DComponent>())
            m_Physics3DWorld->TeleportCharacter(root, world.Position);

        for (const Entity child : GetChildren(root))
            SyncRuntimeBodies(child);
    }

    void Scene::RebuildRuntimeBody(const Entity entity)
    {
        if (m_PhysicsWorld)
            m_PhysicsWorld->RebuildBody(entity);
        if (m_Physics3DWorld)
        {
            m_Physics3DWorld->RebuildBody(entity);
            m_Physics3DWorld->RebuildCharacter(entity);
        }
    }

    void Scene::MoveCharacter3D(const Entity entity, const glm::vec3& displacement)
    {
        EnsureRuntimeBody(entity);
        if (m_Physics3DWorld)
        {
            const f32 dt = m_Time.GetDeltaTime();
            m_Physics3DWorld->MoveCharacter(entity, displacement, dt > 0.0f ? dt : Physics3DWorld::FixedTimestep);
        }
    }

    void Scene::PlayClipAtPoint(const UUID clip, const glm::vec3& position, const f32 volume)
    {
        if (!m_AudioSystem)
            throw LogicError("Scene::PlayClipAtPoint: the scene is not running");

        m_AudioSystem->PlayClipAtPoint(clip, position, volume);
    }

    void Scene::DispatchControllerHits()
    {
        if (!m_ScriptRuntime) return;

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
                const Entity other = FindEntityByUUID(hit.Collider);
                if (!other.IsValid()) continue;

                controller = m_Registry.valid(handle) ? m_Registry.try_get<CharacterController3DComponent>(handle)
                                                      : nullptr;
                if (controller == nullptr || !m_ScriptRuntime) break;

                controller->m_CurrentHit = hit;
                m_ScriptRuntime->DispatchContact(handle, ContactEvent::ControllerHit, other);
            }
        }
    }

    ScriptInstance* Scene::FindScriptInstance(const Entity entity, const UUID entry) const
    {
        return m_ScriptRuntime ? m_ScriptRuntime->FindInstance(entity.m_Handle, entry) : nullptr;
    }

    void Scene::Clear()
    {
        OnRuntimeStop();

        m_PendingDestroy.clear();
        m_Registry.clear();
        m_EntityByUUID.clear();
        m_RootOrder.clear();
        m_Environment = {};
        ResetPhysicsWorld();
    }

    void Scene::DispatchSensorEvent(const Entity self, const Entity other, const bool entered)
    {
        Scene& scene = self.GetScene();
        if (scene.m_ScriptRuntime)
        {
            scene.m_ScriptRuntime->DispatchContact(self.m_Handle,
                entered ? ContactEvent::SensorEnter : ContactEvent::SensorExit, other);
        }
    }

    void Scene::DispatchCollisionEvent(const Entity self, const Entity other, const bool entered)
    {
        Scene& scene = self.GetScene();
        if (scene.m_ScriptRuntime)
        {
            scene.m_ScriptRuntime->DispatchContact(self.m_Handle,
                entered ? ContactEvent::CollisionEnter : ContactEvent::CollisionExit, other);
        }
    }

    RaycastHit2D Scene::Raycast2D(const glm::vec2& origin, const glm::vec2& direction,
                                  const f32 maxDistance, const u32 layerMask) const
    {
        return m_PhysicsWorld->Raycast2D(origin, direction, maxDistance, *this, layerMask);
    }

    RaycastHit3D Scene::Raycast3D(const glm::vec3& origin, const glm::vec3& direction,
                                  const f32 maxDistance, const QueryFilter3D& filter) const
    {
        return m_Physics3DWorld ? m_Physics3DWorld->Raycast(origin, direction, maxDistance, *this, filter)
                                : RaycastHit3D{};
    }

    std::vector<RaycastHit3D> Scene::RaycastAll3D(const glm::vec3& origin, const glm::vec3& direction,
                                                  const f32 maxDistance, const QueryFilter3D& filter) const
    {
        return m_Physics3DWorld ? m_Physics3DWorld->RaycastAll(origin, direction, maxDistance, *this, filter)
                                : std::vector<RaycastHit3D>{};
    }

    RaycastHit3D Scene::ShapeCast3D(const QueryShape3D& shape, const glm::vec3& origin, const glm::quat& rotation,
                                    const glm::vec3& direction, const f32 maxDistance,
                                    const QueryFilter3D& filter) const
    {
        return m_Physics3DWorld
             ? m_Physics3DWorld->ShapeCast(shape, origin, rotation, direction, maxDistance, *this, filter)
             : RaycastHit3D{};
    }

    std::vector<Entity> Scene::Overlap3D(const QueryShape3D& shape, const glm::vec3& position,
                                         const glm::quat& rotation, const QueryFilter3D& filter) const
    {
        return m_Physics3DWorld ? m_Physics3DWorld->Overlap(shape, position, rotation, *this, filter)
                                : std::vector<Entity>{};
    }
}
