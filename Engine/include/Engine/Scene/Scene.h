#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Core/NonCopyable.h"
#include "Engine/Core/Random.h"
#include "Engine/Core/Timestep.h"
#include "Engine/Renderer/Camera.h"
#include "Engine/Renderer/Environment.h"
#include "Engine/Scene/UUID.h"
#include "Engine/Scene/PhysicsLayers.h"
#include "Engine/Scene/PhysicsQuery3D.h"
#include "Engine/Scene/SceneTime.h"

#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <tuple>
#include <unordered_map>
#include <vector>

namespace ByteForge
{
    class Entity;
    class Physics2DWorld;
    class Physics3DWorld;
    struct RaycastHit2D;
    struct RaycastHit3D;
    struct TransformComponent;
    class ScriptRuntime;
    class ScriptInstance;
    class InputActionSystem;
    struct MeshRendererComponent;
    class AudioSystem;

    class BYTEFORGE_API Scene : NonCopyable
    {
    public:
        Scene();
        ~Scene();

        Entity CreateEntity(const std::string& name = std::string());
        Entity CreateEntityWithUUID(UUID uuid, const std::string& name = std::string());

        void DestroyEntity(Entity entity);
        void QueueDestroyEntity(UUID uuid);

        Entity DuplicateEntity(Entity source);
        Entity CopySubtree(Entity source);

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

        [[nodiscard]] TransformComponent GetWorldTransform(Entity entity) const;
        void SetWorldTransform(Entity entity, const TransformComponent& world);

        using WorldCache = std::unordered_map<entt::entity, TransformComponent>;
        [[nodiscard]] const TransformComponent& GetCachedWorldTransform(entt::entity handle, WorldCache& cache) const;

        [[nodiscard]] const entt::registry& GetRegistry() const { return m_Registry; }

        void OnUpdateRuntime(Timestep ts);
        void OnStepRuntime();

        [[nodiscard]] EnvironmentSettings& GetEnvironment() { return m_Environment; }
        [[nodiscard]] const EnvironmentSettings& GetEnvironment() const { return m_Environment; }

        void OnRuntimeStart();
        void OnRuntimeStop();

        void RequestSceneLoad(UUID sceneAsset);

        [[nodiscard]] InputActionSystem* GetInputActions() const { return m_InputActions; }
        void SetInputActions(InputActionSystem* actions) { m_InputActions = actions; }

        [[nodiscard]] SceneTime& GetTime() { return m_Time; }
        [[nodiscard]] const SceneTime& GetTime() const { return m_Time; }
        [[nodiscard]] Random& GetRandom() { return m_Random; }

        void EnsureRuntimeBody(Entity entity);
        void SyncRuntimeBodies(Entity root);
        void RebuildRuntimeBody(Entity entity);

        void MoveCharacter3D(Entity entity, const glm::vec3& displacement);

        void PlayClipAtPoint(UUID clip, const glm::vec3& position, f32 volume = 1.0f);

        [[nodiscard]] ScriptInstance* FindScriptInstance(Entity entity, UUID entry) const;

        [[nodiscard]] bool IsRunning() const { return m_ScriptRuntime != nullptr; }

        [[nodiscard]] RaycastHit2D Raycast2D(const glm::vec2& origin, const glm::vec2& direction,
                                             f32 maxDistance, u32 layerMask = PhysicsLayers::AllLayers) const;

        [[nodiscard]] RaycastHit3D Raycast3D(const glm::vec3& origin, const glm::vec3& direction, f32 maxDistance,
                                             const QueryFilter3D& filter = {}) const;
        [[nodiscard]] std::vector<RaycastHit3D> RaycastAll3D(const glm::vec3& origin, const glm::vec3& direction,
                                                             f32 maxDistance, const QueryFilter3D& filter = {}) const;
        [[nodiscard]] RaycastHit3D ShapeCast3D(const QueryShape3D& shape, const glm::vec3& origin,
                                               const glm::quat& rotation, const glm::vec3& direction, f32 maxDistance,
                                               const QueryFilter3D& filter = {}) const;
        [[nodiscard]] std::vector<Entity> Overlap3D(const QueryShape3D& shape, const glm::vec3& position,
                                                    const glm::quat& rotation, const QueryFilter3D& filter = {}) const;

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
        void ResetPhysicsWorld();
        Physics3DWorld* UsePhysics3D();

        void FlushPendingDestroy();
        void ApplyPendingSceneLoad();

        void DispatchControllerHits();

        [[nodiscard]] Entity CopyEntityTree(Entity source, std::unordered_map<UUID, UUID>& remap);

        static void DispatchSensorEvent(Entity self, Entity other, bool entered);
        static void DispatchCollisionEvent(Entity self, Entity other, bool entered);

    private:
        friend class Entity;
        friend class Physics2DWorld;
        friend class Physics3DWorld;
        friend class ScriptRuntime;

        entt::registry m_Registry;
        std::unordered_map<UUID, entt::entity> m_EntityByUUID;

        std::vector<UUID> m_RootOrder;

        EnvironmentSettings m_Environment;

        std::vector<UUID> m_PendingDestroy;
        std::optional<UUID> m_PendingSceneLoad;
        Scope<Physics2DWorld> m_PhysicsWorld;
        Scope<Physics3DWorld> m_Physics3DWorld;
        Scope<ScriptRuntime> m_ScriptRuntime;
        Scope<AudioSystem> m_AudioSystem;

        InputActionSystem* m_InputActions = nullptr;

        SceneTime m_Time;
        Random m_Random;
    };
}
