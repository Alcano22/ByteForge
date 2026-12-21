#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Core/Timestep.h"
#include "Engine/Scene/UUID.h"
#include "Engine/Scripting/ScriptBackend.h"
#include "Engine/Scripting/ScriptEvent.h"

#include <entt/entt.hpp>

#include <string>
#include <unordered_map>
#include <vector>

namespace ByteForge
{
    class Scene;

    class ScriptRuntime
    {
    public:
        explicit ScriptRuntime(Scene& scene, entt::registry& registry);
        ~ScriptRuntime();

        ScriptRuntime(const ScriptRuntime&) = delete;
        ScriptRuntime& operator=(const ScriptRuntime&) = delete;

        void Start();
        void Stop();

        void Update(Timestep ts);
        void FixedUpdate(Timestep ts);
        void LateUpdate();

        void OnActiveChanged(Entity root);

        void DispatchContact(entt::entity self, ContactEvent event, Entity other);

        void ClickButton(Entity button);
        void InvokeEvent(const ScriptEvent& event, const std::string& source);
        void InvokeScriptEvent(UUID entity, UUID script, std::string_view event);

        bool AddScript(Entity entity, const std::string& className);
        void RemoveScript(Entity entity, UUID entry);

        [[nodiscard]] ScriptInstance* FindInstance(entt::entity handle, UUID entry) const;

    private:
        struct Instance
        {
            UUID EntryId;
            UUID EntityId;
            std::string ClassName;
            Scope<ScriptInstance> Script;
            bool Failed = false;
            bool Created = false;
            bool Enabled = false;
        };

        struct ScriptKey
        {
            entt::entity Handle;
            UUID Entry;
        };

        void Sync();

        void Create(entt::entity handle, const ScriptEntry& entry);
        void ApplyStoredFields(entt::entity handle, UUID entryId);
        void Release(entt::entity handle, UUID entry);
        void ReleaseAll(entt::entity handle);

        void UpdateEnabled(const std::vector<ScriptKey>& keys);
        void Disable(entt::entity handle, UUID entry);
        [[nodiscard]] bool IsActive(entt::entity handle) const;
        [[nodiscard]] bool IsEnabled(entt::entity handle, UUID entry);
        void CollectTree(Entity root, std::vector<ScriptKey>& keys) const;

        [[nodiscard]] Instance* FindMutable(entt::entity handle, UUID entry);
        [[nodiscard]] const Instance* FindByClass(entt::entity handle, const std::string& className) const;
        [[nodiscard]] std::vector<ScriptKey> CollectKeys() const;
        [[nodiscard]] std::vector<UUID> CollectEntries(entt::entity handle) const;

        void OnComponentDestroyed(entt::registry& registry, entt::entity handle);

        template<typename Fn>
        void Invoke(entt::entity handle, UUID entry, const char* callback, Fn&& call);

    private:
        Scene& m_Scene;
        entt::registry& m_Registry;
        std::unordered_map<entt::entity, std::vector<Instance>> m_Instances;

        std::vector<Instance> m_Released;

        bool m_Running = false;
    };
}
