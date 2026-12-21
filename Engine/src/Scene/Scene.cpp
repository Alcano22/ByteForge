#include "Engine/Scene/Scene.h"
#include "Engine/Scene/ScenePhysics.h"
#include "Engine/Scene/Components.h"
#include "Engine/Scene/ComponentRegistry.h"
#include "Engine/Scene/Entity.h"
#include "Engine/Scene/Physics2DWorld.h"
#include "Engine/Scene/SceneSerializer.h"
#include "Engine/Scene/SceneRuntime.h"
#include "Engine/Scene/SceneParticles.h"
#include "Engine/Core/Log.h"
#include "Engine/Math/MathUtils.h"
#include "Engine/Assets/AssetRegistry.h"
#include "Engine/Assets/Prefab.h"
#include "Engine/Scripting/ScriptField.h"

#include <nlohmann/json.hpp>

#include <algorithm>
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
            const auto remapReference = [&remap](EntityRef& reference)
            {
                if (const auto it = remap.find(reference.Id); it != remap.end())
                    reference.Id = it->second;
            };

            const auto remapEvent = [&remapReference](ScriptEvent& event)
            {
                for (ScriptEventCall& call : event.Calls)
                    remapReference(call.Target);
            };

            if (auto* component = root.TryGetComponent<ScriptComponent>())
            {
                for (ScriptEntry& script : component->Scripts)
                {
                    for (auto& [name, value] : script.Fields)
                    {
                        if (auto* reference = std::get_if<EntityRef>(&value))
                            remapReference(*reference);
                    }

                    for (auto& [name, event] : script.Events)
                        remapEvent(event);
                }
            }

            if (auto* button = root.TryGetComponent<ButtonComponent>())
                remapEvent(button->OnClick);

            for (const Entity child : scene.GetChildren(root))
                RemapSubtreeReferences(scene, child, remap);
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
                SafeDivide(unrotated.x, parentWorld.Scale.x, unrotated.x),
                SafeDivide(unrotated.y, parentWorld.Scale.y, unrotated.y),
                SafeDivide(unrotated.z, parentWorld.Scale.z, unrotated.z)
            };
            local.Rotation = glm::normalize(inverse * world.Rotation);
            local.Scale = {
                SafeDivide(world.Scale.x, parentWorld.Scale.x, world.Scale.x),
                SafeDivide(world.Scale.y, parentWorld.Scale.y, world.Scale.y),
                SafeDivide(world.Scale.z, parentWorld.Scale.z, world.Scale.z)
            };
            return local;
        }
    }

    Scene::Scene()
        : m_Physics(MakeScope<ScenePhysics>(*this, m_Registry)),
          m_Particles(MakeScope<SceneParticles>(*this, m_Registry)) {}

    Scene::~Scene() { OnRuntimeStop(); }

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
        return CopySubtrees(std::span<const Entity>(&source, 1)).front();
    }

    std::vector<Entity> Scene::CopySubtrees(const std::span<const Entity> sources)
    {
        std::unordered_map<UUID, UUID> remap;
        std::vector<Entity> copies;
        copies.reserve(sources.size());

        for (const Entity source : sources)
        {
            if (!source.IsValid())
                throw LogicError("Scene::CopySubtrees: a source entity is not valid");

            copies.push_back(CopyEntityTree(source, remap));
        }

        for (const Entity copy : copies)
            RemapEntityReferences(copy, remap);

        return copies;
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
        SetActive(copy, source.IsActiveSelf());
        remap.emplace(source.GetUUID(), copy.GetUUID());

        for (const Entity child : sourceScene.GetChildren(source))
            SetParent(CopyEntityTree(child, remap), copy, false);

        return copy;
    }

    bool Scene::IsActiveInHierarchy(const entt::entity handle) const
    {
        return IsActiveInHierarchy(Entity(handle, const_cast<Scene*>(this)));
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
            if (m_Registry.get<CameraComponent>(handle).Primary && IsActiveInHierarchy(handle))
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
        const bool wasActive = IsActiveInHierarchy(child);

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

        if (IsActiveInHierarchy(child) != wasActive)
            NotifyActiveChanged(child);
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

    void Scene::SetActive(const Entity entity, const bool active)
    {
        if (!entity.IsValid() || entity.m_Scene != this)
            throw LogicError("Scene::SetActive: the entity does not belong to this scene");

        if (IsActiveSelf(entity) == active) return;

        const bool wasActive = IsActiveInHierarchy(entity);

        if (active)
            m_Registry.remove<InactiveComponent>(entity.m_Handle);
        else
            m_Registry.emplace_or_replace<InactiveComponent>(entity.m_Handle);

        if (IsActiveInHierarchy(entity) != wasActive)
            NotifyActiveChanged(entity);
    }

    bool Scene::IsActiveSelf(const Entity entity) const
    {
        return entity.IsValid() && !m_Registry.all_of<InactiveComponent>(entity.m_Handle);
    }

    bool Scene::IsActiveInHierarchy(const Entity entity) const
    {
        if (!entity.IsValid())
            return false;

        if (m_Registry.view<const InactiveComponent>().empty())
            return true;

        for (Entity current = entity; current.IsValid(); current = GetParent(current))
        {
            if (!IsActiveSelf(current))
                return false;
        }

        return true;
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

    TransformComponent Scene::GetRenderTransform(const Entity entity) const
    {
        const TransformComponent local = std::as_const(*m_Physics).GetInterpolation().Apply(
            entity.m_Handle, m_Registry.get<TransformComponent>(entity.m_Handle));

        const Entity parent = GetParent(entity);
        return parent.IsValid() ? ComposeTransforms(GetRenderTransform(parent), local) : local;
    }

    u32 Scene::ToPickingId(const entt::entity handle)
    {
        return static_cast<u32>(entt::to_integral(handle)) + 1u;
    }

    const TransformComponent& Scene::GetCachedRenderTransform(const entt::entity handle, WorldCache& cache) const
    {
        if (const auto it = cache.find(handle); it != cache.end())
            return it->second;

        const TransformComponent local = std::as_const(*m_Physics).GetInterpolation().Apply(
            handle, m_Registry.get<TransformComponent>(handle));
        const Entity parent = GetParent(Entity(handle, const_cast<Scene*>(this)));

        const TransformComponent world = parent.IsValid()
            ? ComposeTransforms(GetCachedRenderTransform(parent.m_Handle, cache), local)
            : local;
        return cache.emplace(handle, world).first->second;
    }

    void Scene::OnUpdateRuntime(const Timestep ts)
    {
        OnRuntimeStart();

        m_Runtime->Update(ts);

        if (const std::optional<UUID> next = m_Runtime->TakePendingSceneLoad())
            LoadSceneAtRuntime(*next);
    }

    void Scene::OnStepRuntime()
    {
        OnUpdateRuntime(Timestep(ScenePhysics::FixedTimestep));
        m_Physics->GetInterpolation().Reset();
    }

    void Scene::OnRuntimeStart()
    {
        if (m_Runtime) return;

        m_Runtime = MakeScope<SceneRuntime>(*this, m_Registry);
        m_Runtime->Start();
    }

    void Scene::OnRuntimeStop()
    {
        if (!m_Runtime) return;

        m_Runtime->Stop();
        m_Runtime.reset();
    }

    void Scene::LoadSceneAtRuntime(const UUID handle)
    {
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

    void Scene::NotifyActiveChanged(const Entity entity)
    {
        m_Physics->OnActiveChanged(entity);
        if (m_Runtime)
            m_Runtime->OnActiveChanged(entity);
    }

    void Scene::Clear()
    {
        OnRuntimeStop();

        m_Registry.clear();
        m_EntityByUUID.clear();
        m_RootOrder.clear();
        m_Environment = {};
        m_Physics->Reset();
        m_Particles->Clear();
    }
}
