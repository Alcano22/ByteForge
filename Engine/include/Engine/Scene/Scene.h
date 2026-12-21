#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Core/NonCopyable.h"
#include "Engine/Core/Random.h"
#include "Engine/Core/Timestep.h"
#include "Engine/Renderer/Environment.h"
#include "Engine/Scene/UUID.h"
#include "Engine/Scene/SceneTime.h"

#include <entt/entt.hpp>

#include <span>
#include <string>
#include <tuple>
#include <unordered_map>
#include <vector>

namespace ByteForge
{
    class Entity;
    struct TransformComponent;
    class InputActionSystem;
    class ScenePhysics;
    class SceneRuntime;
    class SceneParticles;

    class BYTEFORGE_API Scene : NonCopyable
    {
    public:
        Scene();
        ~Scene();

        Entity CreateEntity(const std::string& name = std::string());
        Entity CreateEntityWithUUID(UUID uuid, const std::string& name = std::string());

        void DestroyEntity(Entity entity);

        Entity DuplicateEntity(Entity source);
        Entity CopySubtree(Entity source);
        std::vector<Entity> CopySubtrees(std::span<const Entity> sources);

        void RemapEntityReferences(Entity root, const std::unordered_map<UUID, UUID>& remap) const;

        [[nodiscard]] Entity FindEntityByUUID(UUID uuid) const;
        [[nodiscard]] Entity FindEntityByPickingId(u32 pickingId);
        [[nodiscard]] static u32 ToPickingId(entt::entity handle);
        [[nodiscard]] Entity GetPrimaryCamera();

        void SetParent(Entity child, Entity parent, bool keepWorldTransform = true, i32 index = -1);
        [[nodiscard]] Entity GetParent(Entity entity) const;
        [[nodiscard]] std::vector<Entity> GetChildren(Entity entity) const;
        [[nodiscard]] std::vector<Entity> GetRootEntities() const;
        [[nodiscard]] bool IsDescendantOf(Entity entity, Entity ancestor) const;

        [[nodiscard]] i32 GetSiblingIndex(Entity entity) const;

        void SetActive(Entity entity, bool active);
        [[nodiscard]] bool IsActiveSelf(Entity entity) const;
        [[nodiscard]] bool IsActiveInHierarchy(Entity entity) const;
        [[nodiscard]] bool IsActiveInHierarchy(entt::entity handle) const;

        [[nodiscard]] TransformComponent GetWorldTransform(Entity entity) const;
        void SetWorldTransform(Entity entity, const TransformComponent& world);

        [[nodiscard]] TransformComponent GetRenderTransform(Entity entity) const;

        using WorldCache = std::unordered_map<entt::entity, TransformComponent>;
        [[nodiscard]] const TransformComponent& GetCachedRenderTransform(entt::entity handle, WorldCache& cache) const;

        [[nodiscard]] const entt::registry& GetRegistry() const { return m_Registry; }

        void OnUpdateRuntime(Timestep ts);
        void OnStepRuntime();

        [[nodiscard]] EnvironmentSettings& GetEnvironment() { return m_Environment; }
        [[nodiscard]] const EnvironmentSettings& GetEnvironment() const { return m_Environment; }

        void OnRuntimeStart();
        void OnRuntimeStop();

        [[nodiscard]] InputActionSystem* GetInputActions() const { return m_InputActions; }
        void SetInputActions(InputActionSystem* actions) { m_InputActions = actions; }

        [[nodiscard]] SceneTime& GetTime() { return m_Time; }
        [[nodiscard]] const SceneTime& GetTime() const { return m_Time; }
        [[nodiscard]] Random& GetRandom() { return m_Random; }

        [[nodiscard]] ScenePhysics& GetPhysics() { return *m_Physics; }
        [[nodiscard]] const ScenePhysics& GetPhysics() const { return *m_Physics; }

        [[nodiscard]] SceneParticles& GetParticles() const { return *m_Particles; }

        [[nodiscard]] bool IsRunning() const { return m_Runtime != nullptr; }

        [[nodiscard]] SceneRuntime* GetRuntime() { return m_Runtime.get(); }
        [[nodiscard]] const SceneRuntime* GetRuntime() const { return m_Runtime.get(); }

        template<typename... Components, typename Func>
        void Each(Func func)
        {
            for (const auto handle : m_Registry.view<Components...>())
            {
                std::apply(func, std::tuple<Entity, Components&...>(
                    Entity(handle, this), m_Registry.get<Components>(handle)...));
            }
        }

        void Clear();

    private:
        void LoadSceneAtRuntime(UUID handle);

        void NotifyActiveChanged(Entity entity);

        [[nodiscard]] Entity CopyEntityTree(Entity source, std::unordered_map<UUID, UUID>& remap);

    private:
        friend class Entity;

        entt::registry m_Registry;
        std::unordered_map<UUID, entt::entity> m_EntityByUUID;

        std::vector<UUID> m_RootOrder;

        EnvironmentSettings m_Environment;

        Scope<ScenePhysics> m_Physics;
        Scope<SceneParticles> m_Particles;
        Scope<SceneRuntime> m_Runtime;

        InputActionSystem* m_InputActions = nullptr;

        SceneTime m_Time;
        Random m_Random;
    };
}
