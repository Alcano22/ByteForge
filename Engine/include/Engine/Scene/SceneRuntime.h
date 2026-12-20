#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Core/NonCopyable.h"
#include "Engine/Core/Timestep.h"
#include "Engine/Scene/UUID.h"

#include <entt/entt.hpp>
#include <glm/glm.hpp>

#include <optional>
#include <string_view>
#include <vector>

namespace ByteForge
{
    class Scene;
    class Entity;
    class AudioSystem;
    class ScriptRuntime;
    class ScriptInstance;

    class BYTEFORGE_API SceneRuntime : NonCopyable
    {
    public:
        SceneRuntime(Scene& scene, entt::registry& registry);
        ~SceneRuntime();

        void Start();
        void Stop();

        void Update(Timestep ts);

        void OnActiveChanged(Entity root);

        void QueueDestroyEntity(UUID uuid);

        void RequestSceneLoad(UUID sceneAsset);
        [[nodiscard]] std::optional<UUID> TakePendingSceneLoad();

        void PlayClipAtPoint(UUID clip, const glm::vec3& position, f32 volume = 1.0f);

        void ClickButton(Entity button);
        void InvokeScriptEvent(UUID entity, UUID script, std::string_view event);

        [[nodiscard]] ScriptInstance* FindScriptInstance(Entity entity, UUID entry) const;

        static void DispatchSensorEvent(Entity self, Entity other, bool entered);
        static void DispatchCollisionEvent(Entity self, Entity other, bool entered);

    private:
        void SyncActiveState(Entity entity);

        void DispatchControllerHits();
        void FlushPendingDestroy();

    private:
        Scene& m_Scene;
        entt::registry& m_Registry;

        Scope<AudioSystem> m_Audio;
        Scope<ScriptRuntime> m_Scripts;

        std::vector<UUID> m_PendingDestroy;
        std::optional<UUID> m_PendingSceneLoad;
    };
}
