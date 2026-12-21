#include "Scripting/ScriptRuntime.h"
#include "Engine/Scripting/ScriptEngine.h"
#include "Engine/Core/Log.h"
#include "Engine/Core/Random.h"
#include "Engine/Assets/AssetManager.h"
#include "Engine/Input/Input.h"
#include "Engine/Scene/Components.h"
#include "Engine/Scene/Entity.h"
#include "Engine/Scene/Scene.h"
#include "Engine/UI/GameUI.h"

#include <algorithm>
#include <cstdint>
#include <exception>
#include <utility>

namespace ByteForge
{
    namespace
    {
        void ApplyFields(const ScriptBackend& backend, const std::string& className,
                         ScriptInstance& script, const ScriptEntry& entry)
        {
            for (const ScriptFieldInfo& field : backend.GetFields(className))
            {
                const ScriptValue* stored = entry.FindField(field);
                if (stored == nullptr || !IsCompatible(*stored, field)) continue;

                if (const auto* asset = std::get_if<AssetRef>(stored);
                    asset != nullptr && asset->Type == AssetType::Sprite && asset->IsSet())
                    static_cast<void>(AssetManager::LoadSprite(asset->Handle));

                if (!script.SetField(field.Name, *stored))
                    CORE_WARN("Could not set field '{}' of script '{}'", field.Name, className);
            }
        }
    }

    ScriptRuntime::ScriptRuntime(Scene& scene, entt::registry& registry)
        : m_Scene(scene), m_Registry(registry)
    {
        m_Registry.on_destroy<ScriptComponent>().connect<&ScriptRuntime::OnComponentDestroyed>(*this);
    }

    ScriptRuntime::~ScriptRuntime()
    {
        m_Registry.on_destroy<ScriptComponent>().disconnect<&ScriptRuntime::OnComponentDestroyed>(*this);
    }

    void ScriptRuntime::Start()
    {
        if (m_Running) return;

        m_Running = true;

        m_Scene.GetTime().Reset();
        m_Scene.GetRandom().SetSeed(Random::EntropySeed());

        ScriptEngine::Get().OnRuntimeStart(m_Scene);
        Sync();
    }

    void ScriptRuntime::Stop()
    {
        if (!m_Running) return;

        std::vector<entt::entity> handles;
        handles.reserve(m_Instances.size());
        for (const auto& [handle, instance] : m_Instances)
            handles.push_back(handle);

        for (const entt::entity handle : handles)
            ReleaseAll(handle);

        m_Released.clear();
        ScriptEngine::Get().OnRuntimeStop(m_Scene);
        m_Running = false;

        Input::SetPointerOverUI(false);
    }

    void ScriptRuntime::Update(const Timestep ts)
    {
        SceneTime& time = m_Scene.GetTime();
        time.Advance(ts);
        const Timestep scaled(time.GetDeltaTime());

        Sync();

        for (const Entity button : GameUI::UpdatePointer(m_Scene))
        {
            if (button.IsValid())
                ClickButton(button);
        }

        for (const auto& [handle, entry] : CollectKeys())
        {
            if (IsEnabled(handle, entry))
                Invoke(handle, entry, "OnUpdate", [scaled](ScriptInstance& script) { script.OnUpdate(scaled); });
        }

        m_Released.clear();
    }

    void ScriptRuntime::FixedUpdate(const Timestep ts)
    {
        SceneTime& time = m_Scene.GetTime();
        time.BeginFixedStep(ts.GetSeconds());

        for (const auto& [handle, entry] : CollectKeys())
        {
            if (IsEnabled(handle, entry))
                Invoke(handle, entry, "OnFixedUpdate", [ts](ScriptInstance& script) { script.OnFixedUpdate(ts); });
        }

        time.EndFixedStep();
    }

    void ScriptRuntime::LateUpdate()
    {
        const Timestep scaled(m_Scene.GetTime().GetDeltaTime());

        for (const auto& [handle, entry] : CollectKeys())
        {
            if (IsEnabled(handle, entry))
                Invoke(handle, entry, "OnLateUpdate", [scaled](ScriptInstance& script) { script.OnLateUpdate(scaled); });
        }

        m_Released.clear();
    }

    void ScriptRuntime::OnActiveChanged(const Entity root)
    {
        if (!m_Running) return;

        std::vector<ScriptKey> keys;
        CollectTree(root, keys);
        UpdateEnabled(keys);
    }

    void ScriptRuntime::DispatchContact(const entt::entity self, const ContactEvent event, const Entity other)
    {
        for (const UUID entry : CollectEntries(self))
        {
            if (!IsEnabled(self, entry)) continue;

            Invoke(self, entry, "OnContact",
                   [event, other](ScriptInstance& script) { script.OnContact(event, other); });
        }
    }

    void ScriptRuntime::ClickButton(const Entity button)
    {
        const std::string name = button.GetTag();

        if (const auto* component = button.TryGetComponent<ButtonComponent>())
            InvokeEvent(component->OnClick, name);

        if (button.IsValid())
            ScriptEngine::Get().OnButtonClicked(button);
    }

    void ScriptRuntime::InvokeEvent(const ScriptEvent& event, const std::string& source)
    {
        const std::vector<ScriptEventCall> calls = event.Calls;
        for (const ScriptEventCall& call : calls)
        {
            if (!call.IsComplete()) continue;

            const Entity target = m_Scene.FindEntityByUUID(call.Target.Id);
            const Instance* instance = target.IsValid() ? FindByClass(target.GetHandle(), call.Script) : nullptr;
            if (instance == nullptr)
            {
                CORE_WARN("Event of '{}': the target of '{}.{}' does not exist", source, call.Script, call.Function);
                continue;
            }

            bool found = true;
            Invoke(target.GetHandle(), instance->EntryId, call.Function.c_str(), [&](ScriptInstance& script)
            {
                found = script.CallFunction(call.Function);
            });

            if (!found)
                CORE_WARN("Event of '{}': '{}' has no function '{}'", source, call.Script, call.Function);
        }
    }

    void ScriptRuntime::InvokeScriptEvent(const UUID entity, const UUID script, const std::string_view event)
    {
        const Entity owner = m_Scene.FindEntityByUUID(entity);
        const auto* component = owner.TryGetComponent<ScriptComponent>();
        const ScriptEntry* entry = component != nullptr ? component->Find(script) : nullptr;
        if (entry == nullptr) return;

        if (const auto it = entry->Events.find(event); it != entry->Events.end())
            InvokeEvent(it->second, owner.GetTag());
    }

    bool ScriptRuntime::AddScript(const Entity entity, const std::string& className)
    {
        if (!m_Running) return false;

        auto& component = entity.HasComponent<ScriptComponent>() ? entity.GetComponent<ScriptComponent>()
                                                                 : entity.AddComponent<ScriptComponent>();

        const ScriptEntry entry = component.Add(className);
        Create(entity.GetHandle(), entry);
        if (FindInstance(entity.GetHandle(), entry.Id) == nullptr)
            return false;

        UpdateEnabled({ ScriptKey{ entity.GetHandle(), entry.Id } });
        return true;
    }

    void ScriptRuntime::RemoveScript(const Entity entity, const UUID entry)
    {
        Release(entity.GetHandle(), entry);

        if (auto* component = entity.TryGetComponent<ScriptComponent>())
        {
            std::erase_if(component->Scripts, [entry](const ScriptEntry& script) { return script.Id == entry; });
            if (component->Scripts.empty())
                entity.RemoveComponent<ScriptComponent>();
        }

        m_Released.clear();
    }

    ScriptInstance* ScriptRuntime::FindInstance(const entt::entity handle, const UUID entry) const
    {
        const Instance* instance = const_cast<ScriptRuntime*>(this)->FindMutable(handle, entry);
        if (instance == nullptr || instance->Failed)
            return nullptr;

        return instance->Script.get();
    }

    ScriptRuntime::Instance* ScriptRuntime::FindMutable(const entt::entity handle, const UUID entry)
    {
        const auto it = m_Instances.find(handle);
        if (it == m_Instances.end())
            return nullptr;

        const auto found = std::ranges::find(it->second, entry, &Instance::EntryId);
        return found != it->second.end() ? &*found : nullptr;
    }

    const ScriptRuntime::Instance* ScriptRuntime::FindByClass(const entt::entity handle,
                                                              const std::string& className) const
    {
        const auto it = m_Instances.find(handle);
        if (it == m_Instances.end())
            return nullptr;

        const auto found = std::ranges::find(it->second, className, &Instance::ClassName);
        return found != it->second.end() ? &*found : nullptr;
    }

    std::vector<ScriptRuntime::ScriptKey> ScriptRuntime::CollectKeys() const
    {
        std::vector<ScriptKey> keys;

        const entt::registry& registry = m_Registry;
        for (const auto handle : registry.view<ScriptComponent>())
        {
            for (const ScriptEntry& entry : registry.get<ScriptComponent>(handle).Scripts)
                keys.push_back({ handle, entry.Id });
        }

        return keys;
    }

    std::vector<UUID> ScriptRuntime::CollectEntries(const entt::entity handle) const
    {
        const entt::registry& registry = m_Registry;
        if (!registry.valid(handle))
            return {};

        const auto* component = registry.try_get<ScriptComponent>(handle);
        if (component == nullptr)
            return {};

        std::vector<UUID> entries;
        entries.reserve(component->Scripts.size());
        for (const ScriptEntry& entry : component->Scripts)
            entries.push_back(entry.Id);

        return entries;
    }

    void ScriptRuntime::Sync()
    {
        entt::registry& registry = m_Registry;

        std::vector<ScriptKey> stale;
        for (const auto& [handle, instances] : m_Instances)
        {
            const auto* component = registry.valid(handle) ? registry.try_get<ScriptComponent>(handle) : nullptr;

            for (const Instance& instance : instances)
            {
                const ScriptEntry* entry = component != nullptr ? component->Find(instance.EntryId) : nullptr;
                if (entry == nullptr || entry->ClassName != instance.ClassName)
                    stale.push_back({ handle, instance.EntryId });
            }
        }

        for (const auto& [handle, entry] : stale)
            Release(handle, entry);

        std::vector<ScriptKey> created;

        for (const auto& [handle, entryId] : CollectKeys())
        {
            if (!registry.valid(handle) || FindMutable(handle, entryId) != nullptr) continue;

            const auto* component = registry.try_get<ScriptComponent>(handle);
            const ScriptEntry* entry = component != nullptr ? component->Find(entryId) : nullptr;

            if (entry == nullptr || entry->ClassName.empty()) continue;

            Create(handle, *entry);
            created.push_back({ handle, entryId });
        }

        for (const auto& [handle, entryId] : created)
            ApplyStoredFields(handle, entryId);

        UpdateEnabled(created);
    }

    void ScriptRuntime::Create(const entt::entity handle, const ScriptEntry& entry)
    {
        const Entity entity(handle, &m_Scene);

        const std::string className = entry.ClassName;
        const UUID entryId = entry.Id;

        Instance instance{ .EntryId = entryId, .EntityId = entity.GetUUID(), .ClassName = className };

        ScriptBackend* backend = ScriptEngine::Get().FindBackend(className);
        if (backend == nullptr)
        {
            instance.Failed = true;
            CORE_WARN("Script class '{}' on '{}' does not exist", className, entity.GetTag());
        } else
        {
            try
            {
                instance.Script = backend->CreateInstance(className, entity);
                instance.Script->SetScriptId(entryId);
            } catch (const std::exception& e)
            {
                instance.Failed = true;
                CORE_ERROR("Could not create script '{}' on '{}': {}", className, entity.GetTag(), e.what());
            }
        }

        m_Instances[handle].push_back(std::move(instance));
    }

    void ScriptRuntime::ApplyStoredFields(const entt::entity handle, const UUID entryId)
    {
        Instance* instance = FindMutable(handle, entryId);
        if (instance == nullptr || instance->Failed || !instance->Script) return;

        const entt::registry& registry = m_Registry;
        const auto* component = registry.valid(handle) ? registry.try_get<ScriptComponent>(handle) : nullptr;
        const ScriptEntry* entry = component != nullptr ? component->Find(entryId) : nullptr;
        if (entry == nullptr) return;

        ScriptBackend* backend = ScriptEngine::Get().FindBackend(instance->ClassName);
        if (backend == nullptr) return;

        try
        {
            ApplyFields(*backend, instance->ClassName, *instance->Script, *entry);
        } catch (const std::exception& e)
        {
            instance->Failed = true;
            CORE_ERROR("Could not apply the fields of script '{}' on entity {}: {}",
                       instance->ClassName, static_cast<u64>(instance->EntityId), e.what());
        }
    }

    void ScriptRuntime::Release(const entt::entity handle, const UUID entry)
    {
        if (FindMutable(handle, entry) == nullptr) return;

        Disable(handle, entry);
        if (const Instance* instance = FindMutable(handle, entry); instance != nullptr && instance->Created)
            Invoke(handle, entry, "OnDestroy", [](ScriptInstance& script) { script.OnDestroy(); });

        const auto it = m_Instances.find(handle);
        if (it == m_Instances.end()) return;

        std::vector<Instance>& instances = it->second;
        const auto found = std::ranges::find(instances, entry, &Instance::EntryId);
        if (found == instances.end()) return;

        m_Released.push_back(std::move(*found));
        instances.erase(found);

        if (instances.empty())
            m_Instances.erase(it);
    }

    void ScriptRuntime::ReleaseAll(const entt::entity handle)
    {
        const auto it = m_Instances.find(handle);
        if (it == m_Instances.end()) return;

        std::vector<UUID> entries;
        entries.reserve(it->second.size());
        for (const Instance& instance : it->second)
            entries.push_back(instance.EntryId);

        for (auto entry = entries.rbegin(); entry != entries.rend(); ++entry)
            Release(handle, *entry);
    }

    void ScriptRuntime::UpdateEnabled(const std::vector<ScriptKey>& keys)
    {
        for (const auto& [handle, entry] : keys)
        {
            if (!IsActive(handle))
                Disable(handle, entry);
        }

        for (const auto& [handle, entry] : keys)
        {
            Instance* instance = FindMutable(handle, entry);
            if (instance == nullptr || instance->Created || !IsActive(handle)) continue;

            instance->Created = true;
            Invoke(handle, entry, "OnCreate", [](ScriptInstance& script) { script.OnCreate(); });
        }

        for (const auto& [handle, entry] : keys)
        {
            Instance* instance = FindMutable(handle, entry);
            if (instance == nullptr || !instance->Created || instance->Enabled || !IsActive(handle)) continue;

            instance->Enabled = true;
            Invoke(handle, entry, "OnEnable", [](ScriptInstance& script) { script.OnEnable(); });
        }
    }

    void ScriptRuntime::Disable(const entt::entity handle, const UUID entry)
    {
        Instance* instance = FindMutable(handle, entry);
        if (instance == nullptr || !instance->Enabled) return;

        instance->Enabled = false;
        Invoke(handle, entry, "OnDisable", [](ScriptInstance& script) { script.OnDisable(); });
    }

    bool ScriptRuntime::IsActive(const entt::entity handle) const
    {
        return m_Registry.valid(handle) && m_Scene.IsActiveInHierarchy(handle);
    }

    bool ScriptRuntime::IsEnabled(const entt::entity handle, const UUID entry)
    {
        const Instance* instance = FindMutable(handle, entry);
        return instance != nullptr && instance->Enabled;
    }

    void ScriptRuntime::CollectTree(const Entity root, std::vector<ScriptKey>& keys) const
    {
        for (const UUID entry : CollectEntries(root.GetHandle()))
            keys.push_back({ root.GetHandle(), entry });

        for (const Entity child : root.GetChildren())
            CollectTree(child, keys);
    }

    void ScriptRuntime::OnComponentDestroyed(entt::registry&, const entt::entity handle)
    {
        if (m_Running)
            ReleaseAll(handle);
    }

    template<typename Fn>
    void ScriptRuntime::Invoke(const entt::entity handle, const UUID entry, const char* callback, Fn&& call)
    {
        const Instance* instance = FindMutable(handle, entry);
        if (instance == nullptr || instance->Failed || !instance->Script) return;

        ScriptInstance& script = *instance->Script;

        try
        {
            call(script);
        } catch (const std::exception& e)
        {
            Instance* failed = FindMutable(handle, entry);
            if (failed == nullptr)
            {
                CORE_ERROR("A released script failed in {}: {}", callback, e.what());
                return;
            }

            failed->Failed = true;
            CORE_ERROR("Script '{}' on entity {} failed in {}: {} (disabled until the next play)",
                       failed->ClassName, static_cast<u64>(failed->EntityId), callback, e.what());
        }
    }
}
