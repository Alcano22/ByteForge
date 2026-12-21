#include "Scripting/CSharp/CSharpScriptBackend.h"
#include "Scripting/CSharp/NativeAPI.h"
#include "Scripting/CSharp/ScriptGlue.h"
#include "Scripting/CSharp/ManagedValue.h"

#include "Engine/Core/Log.h"

#include <format>
#include <stdexcept>
#include <array>
#include <cstddef>
#include <cstring>
#include <set>
#include <type_traits>
#include <variant>
#include <limits>

namespace ByteForge
{
    namespace
    {
        constexpr const char* BootstrapType  = "ByteForge.Interop.Bootstrap, ScriptCore";
        constexpr const char* ScriptHostType = "ByteForge.Interop.ScriptHost, ScriptCore";

        using InitializeFn = i32 (CORECLR_DELEGATE_CALLTYPE*)(const NativeAPI* api);

        using FieldBuffer = std::array<std::byte, ManagedValue::SlotSize>;

        bool IsValidFieldType(const i32 type)
        {
            return type >= 0 && static_cast<usize>(type) < ScriptFieldTypeCount;
        }

        void CollectClassName(const char* name, void* userData)
        {
            try
            {
                static_cast<std::set<std::string, std::less<>>*>(userData)->emplace(name);
            } catch (...) {}
        }

        void CollectField(const char* name, const i32 type, const void* value, void* userData)
        {
            if (!IsValidFieldType(type)) return;

            try
            {
                const auto fieldType = static_cast<ScriptFieldType>(type);
                static_cast<std::vector<ScriptFieldInfo>*>(userData)->push_back({
                    .Name    = name,
                    .Type    = fieldType,
                    .Default = ManagedValue::ReadField(fieldType, value)
                });
            } catch (...) {}
        }

        void CollectName(const char* name, void* userData)
        {
            try
            {
                static_cast<std::vector<std::string>*>(userData)->emplace_back(name);
            } catch (...) {}
        }

        void ReceiveField(const char*, const i32 type, const void* value, void* userData)
        {
            if (!IsValidFieldType(type)) return;

            try
            {
                *static_cast<std::optional<ScriptValue>*>(userData) =
                    ManagedValue::ReadField(static_cast<ScriptFieldType>(type), value);
            } catch (...) {}
        }

        class CSharpScriptInstance final : public ScriptInstance
        {
        public:
            CSharpScriptInstance(const CSharpScriptBackend::ManagedFunctions& functions, void* handle)
                : m_Functions(functions), m_Handle(handle) {}

            ~CSharpScriptInstance() override { m_Functions.DestroyInstance(m_Handle); }

            CSharpScriptInstance(const CSharpScriptInstance&) = delete;
            CSharpScriptInstance& operator=(const CSharpScriptInstance&) = delete;

            void OnCreate() override { Check(m_Functions.OnCreate(m_Handle)); }
            void OnDestroy() override { Check(m_Functions.OnDestroy(m_Handle)); }

            void OnEnable() override { Check(m_Functions.OnEnable(m_Handle)); }
            void OnDisable() override { Check(m_Functions.OnDisable(m_Handle)); }

            void OnUpdate(const Timestep ts) override { Check(m_Functions.OnUpdate(m_Handle, ts.GetSeconds())); }
            void OnFixedUpdate(const Timestep ts) override { Check(m_Functions.OnFixedUpdate(m_Handle, ts.GetSeconds())); }
            void OnLateUpdate(const Timestep ts) override { Check(m_Functions.OnLateUpdate(m_Handle, ts.GetSeconds())); }

            void OnContact(const ContactEvent event, const Entity other) override
            {
                Check(m_Functions.OnContact(m_Handle, static_cast<i32>(event),
                                            static_cast<u64>(other.GetUUID())));
            }

            bool CallFunction(const std::string_view name) override
            {
                constexpr i32 NotFound = 2;

                const std::string functionName(name);
                const i32 result = m_Functions.CallFunction(m_Handle, functionName.c_str());
                if (result == NotFound)
                    return false;

                Check(result);
                return true;
            }

            void SetScriptId(const UUID id) override { Check(m_Functions.BindEvents(m_Handle, static_cast<u64>(id))); }

            std::optional<ScriptValue> GetField(const std::string_view name) const override
            {
                const std::string fieldName(name);
                std::optional<ScriptValue> result;

                if (m_Functions.GetField(m_Handle, fieldName.c_str(), &ReceiveField, &result) != 0)
                    return std::nullopt;

                return result;
            }

            bool SetField(const std::string_view name, const ScriptValue& value) override
            {
                const std::string fieldName(name);
                alignas(16) FieldBuffer buffer{};
                ManagedValue::Write(value, buffer.data());

                return m_Functions.SetField(m_Handle, fieldName.c_str(),
                                            static_cast<i32>(GetFieldType(value)), buffer.data()) == 0;
            }

        private:
            static void Check(const i32 result)
            {
                if (result != 0)
                    throw Error(ScriptGlue::TakeManagedException());
            }

        private:
            const CSharpScriptBackend::ManagedFunctions& m_Functions;
            void* m_Handle;
        };
    }

    CSharpScriptBackend::CSharpScriptBackend(const DotNetInstallation& dotnet, const fs::path& scriptCoreDirectory)
        : m_Host(dotnet, scriptCoreDirectory / "ScriptCore.runtimeconfig.json")
    {
        const fs::path assembly = scriptCoreDirectory / "ScriptCore.dll";

        const auto resolve = [&]<typename Fn>(Fn& target, const char* type, const char* method)
        {
            target = m_Host.GetFunction<Fn>(assembly, type, method);
        };

        InitializeFn initialize = nullptr;
        resolve(initialize, BootstrapType, "Initialize");

        resolve(m_Functions.GetClassNames,              ScriptHostType, "GetClassNames");
        resolve(m_Functions.GetClassFields,             ScriptHostType, "GetClassFields");
        resolve(m_Functions.GetClassFunctions,          ScriptHostType, "GetClassFunctions");
        resolve(m_Functions.GetClassEvents,             ScriptHostType, "GetClassEvents");
        resolve(m_Functions.BindEvents,                 ScriptHostType, "BindEvents");
        resolve(m_Functions.GetField,                   ScriptHostType, "GetField");
        resolve(m_Functions.SetField,                   ScriptHostType, "SetField");
        resolve(m_Functions.CreateInstance,             ScriptHostType, "CreateInstance");
        resolve(m_Functions.DestroyInstance,            ScriptHostType, "DestroyInstance");
        resolve(m_Functions.LoadGameAssembly,           ScriptHostType, "LoadGameAssembly");
        resolve(m_Functions.LoadGameAssemblyFromMemory, ScriptHostType, "LoadGameAssemblyFromMemory");
        resolve(m_Functions.OnCreate,                   ScriptHostType, "OnCreate");
        resolve(m_Functions.OnDestroy,                  ScriptHostType, "OnDestroy");
        resolve(m_Functions.OnEnable,                   ScriptHostType, "OnEnable");
        resolve(m_Functions.OnDisable,                  ScriptHostType, "OnDisable");
        resolve(m_Functions.OnUpdate,                   ScriptHostType, "OnUpdate");
        resolve(m_Functions.OnFixedUpdate,              ScriptHostType, "OnFixedUpdate");
        resolve(m_Functions.OnLateUpdate,               ScriptHostType, "OnLateUpdate");
        resolve(m_Functions.OnContact,                  ScriptHostType, "OnContact");
        resolve(m_Functions.CallFunction,               ScriptHostType, "CallFunction");
        resolve(m_Functions.ButtonClicked,              ScriptHostType, "ButtonClicked");
        resolve(m_Functions.RuntimeStopped,             ScriptHostType, "RuntimeStopped");

        const NativeAPI api = ScriptGlue::CreateNativeAPI();
        if (const i32 result = initialize(&api); result != 0)
            throw Error("ScriptCore initialization failed (code {})", result);

        RefreshClasses();
    }

    void CSharpScriptBackend::RefreshClasses()
    {
        std::set<std::string, std::less<>> names;
        m_Functions.GetClassNames(&CollectClassName, &names);

        m_Classes.clear();
        for (const std::string& name : names)
        {
            ClassInfo& info = m_Classes[name];
            m_Functions.GetClassFields(name.c_str(), &CollectField, &info.Fields);
            m_Functions.GetClassFunctions(name.c_str(), &CollectName, &info.Functions);
            m_Functions.GetClassEvents(name.c_str(), &CollectName, &info.Events);
        }
    }

    std::vector<std::string> CSharpScriptBackend::GetClassNames() const
    {
        std::vector<std::string> names;
        names.reserve(m_Classes.size());
        for (const auto& [name, info] : m_Classes)
            names.push_back(name);
        return names;
    }

    bool CSharpScriptBackend::HasClass(const std::string_view className) const
    {
        return m_Classes.contains(className);
    }

    ScriptTitle CSharpScriptBackend::GetTitle(const std::string_view className) const
    {
        return ManagedTitle(className);
    }

    std::span<const ScriptFieldInfo> CSharpScriptBackend::GetFields(const std::string_view className) const
    {
        const auto it = m_Classes.find(className);
        return it != m_Classes.end() ? std::span<const ScriptFieldInfo>(it->second.Fields)
                                     : std::span<const ScriptFieldInfo>{};
    }

    std::vector<std::string> CSharpScriptBackend::GetFunctions(const std::string_view className) const
    {
        const auto it = m_Classes.find(className);
        return it != m_Classes.end() ? it->second.Functions : std::vector<std::string>{};
    }

    std::vector<std::string> CSharpScriptBackend::GetEvents(const std::string_view className) const
    {
        const auto it = m_Classes.find(className);
        return it != m_Classes.end() ? it->second.Events : std::vector<std::string>{};
    }

    Scope<ScriptInstance> CSharpScriptBackend::CreateInstance(const std::string_view className, const Entity entity)
    {
        const std::string name(className);

        void* handle = m_Functions.CreateInstance(name.c_str(), static_cast<u64>(entity.GetUUID()));
        if (handle == nullptr)
            throw Error(ScriptGlue::TakeManagedException());

        return MakeScope<CSharpScriptInstance>(m_Functions, handle);
    }

    bool CSharpScriptBackend::LoadModule(const fs::path& path)
    {
        const std::u8string file = path.u8string();

        if (m_Functions.LoadGameAssembly(reinterpret_cast<const char*>(file.c_str())) != 0)
        {
            CORE_ERROR("Could not load C# assembly '{}': {}", ToUtf8(path), ScriptGlue::TakeManagedException());
            return false;
        }

        RefreshClasses();
        return true;
    }

    bool CSharpScriptBackend::LoadModuleFromMemory(const std::span<const std::byte> data, const std::string_view name)
    {
        if (m_Functions.LoadGameAssemblyFromMemory(data.data(), static_cast<i64>(data.size())) != 0)
        {
            CORE_ERROR("Could not load C# assembly '{}': {}", name, ScriptGlue::TakeManagedException());
            return false;
        }

        RefreshClasses();
        return true;
    }

    void CSharpScriptBackend::OnRuntimeStart(Scene& scene) { ScriptGlue::SetScene(&scene); }

    void CSharpScriptBackend::OnRuntimeStop(Scene&)
    {
        m_Functions.RuntimeStopped();
        ScriptGlue::SetScene(nullptr);
    }

    void CSharpScriptBackend::OnButtonClicked(const Entity button)
    {
        m_Functions.ButtonClicked(static_cast<u64>(button.GetUUID()));
    }
}
