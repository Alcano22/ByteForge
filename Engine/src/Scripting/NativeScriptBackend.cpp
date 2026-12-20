#include "Scripting/NativeScriptBackend.h"
#include "Scripting/NativeScriptRegistry.h"

#include "Engine/Scene/ScriptableEntity.h"

#include <format>
#include <stdexcept>
#include <string>
#include <utility>

namespace ByteForge
{
    class NativeScriptInstance final : public ScriptInstance
    {
    public:
        NativeScriptInstance(Scope<ScriptableEntity> script, NativeScripts::Functions functions, const Entity entity)
            : m_Script(std::move(script)), m_Functions(std::move(functions))
        {
            m_Script->m_Entity = entity;
        }

        void OnCreate() override { m_Script->OnCreate(); }
        void OnDestroy() override { m_Script->OnDestroy(); }

        void OnEnable() override { m_Script->OnEnable(); }
        void OnDisable() override { m_Script->OnDisable(); }

        void OnUpdate(const Timestep ts) override { m_Script->OnUpdate(ts); }
        void OnFixedUpdate(const Timestep ts) override { m_Script->OnFixedUpdate(ts); }

        void OnContact(const ContactEvent event, const Entity other) override
        {
            switch (event)
            {
                case ContactEvent::SensorEnter:    m_Script->OnSensorEnter(other);    break;
                case ContactEvent::SensorExit:     m_Script->OnSensorExit(other);     break;
                case ContactEvent::CollisionEnter: m_Script->OnCollisionEnter(other); break;
                case ContactEvent::CollisionExit:  m_Script->OnCollisionExit(other);  break;
                case ContactEvent::ControllerHit:  m_Script->OnControllerHit(other);  break;
            }
        }

        void OnUIEvent(const UIEvent event) override
        {
            switch (event)
            {
                case UIEvent::Click: m_Script->OnClick(); break;
            }
        }

        bool CallFunction(const std::string_view name) override
        {
            const auto it = m_Functions.find(name);
            if (it == m_Functions.end())
                return false;

            it->second(*m_Script);
            return true;
        }

    private:
        Scope<ScriptableEntity> m_Script;
        NativeScripts::Functions m_Functions;
    };

    std::vector<std::string> NativeScriptBackend::GetClassNames() const
    {
        std::vector<std::string> names;
        for (const auto& [name, factory] : GetNativeScriptFactories())
            names.push_back(name);
        return names;
    }

    bool NativeScriptBackend::HasClass(const std::string_view className) const
    {
        return GetNativeScriptFactories().contains(className);
    }

    std::vector<std::string> NativeScriptBackend::GetFunctions(const std::string_view className) const
    {
        const NativeScriptFactories& factories = GetNativeScriptFactories();
        const auto it = factories.find(className);
        if (it == factories.end())
            return {};

        std::vector<std::string> names;
        for (const auto& [name, function] : it->second.Callable)
            names.push_back(name);
        return names;
    }

    Scope<ScriptInstance> NativeScriptBackend::CreateInstance(const std::string_view className, const Entity entity)
    {
        const NativeScriptFactories& factories = GetNativeScriptFactories();
        const auto it = factories.find(className);
        if (it == factories.end())
            throw Error("Native script '{}' is not registered", className);

        const NativeScriptClass& scriptClass = it->second;
        Scope<ScriptableEntity> script = scriptClass.Create();
        if (!script)
            throw LogicError("The factory of native script '{}' returned null", className);

        return MakeScope<NativeScriptInstance>(std::move(script), scriptClass.Callable, entity);
    }
}
