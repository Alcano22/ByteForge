#pragma once

#include "Engine/Scripting/ScriptBackend.h"
#include "Scripting/CSharp/DotNetHost.h"
#include "Scripting/CSharp/ManagedTypeName.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <map>
#include <span>
#include <vector>

namespace ByteForge
{
    class CSharpScriptBackend : public ScriptBackend
    {
    public:
        struct ManagedFunctions
        {
            using FieldSink = void (*)(const char* name, i32 type, const void* value, void* userData);

            void (CORECLR_DELEGATE_CALLTYPE* GetClassNames)(void (*sink)(const char*, void*), void* userData) = nullptr;
            void (CORECLR_DELEGATE_CALLTYPE* GetClassFields)(const char* className, FieldSink sink, void* userData) = nullptr;
            void (CORECLR_DELEGATE_CALLTYPE* GetClassFunctions)(const char* className, void (*sink)(const char*, void*), void* userData) = nullptr;
            void (CORECLR_DELEGATE_CALLTYPE* GetClassEvents)(const char* className, void (*sink)(const char*, void*), void* userData) = nullptr;
            i32 (CORECLR_DELEGATE_CALLTYPE* BindEvents)(void* instance, u64 script) = nullptr;
            i32 (CORECLR_DELEGATE_CALLTYPE* GetField)(void* instance, const char* name, FieldSink sink, void* userData) = nullptr;
            i32 (CORECLR_DELEGATE_CALLTYPE* SetField)(void* instance, const char* name, i32 type, const void* value) = nullptr;
            void* (CORECLR_DELEGATE_CALLTYPE* CreateInstance)(const char* className, u64 entity) = nullptr;
            void (CORECLR_DELEGATE_CALLTYPE* DestroyInstance)(void* instance) = nullptr;
            i32 (CORECLR_DELEGATE_CALLTYPE* LoadGameAssembly)(const char* path) = nullptr;
            i32 (CORECLR_DELEGATE_CALLTYPE* LoadGameAssemblyFromMemory)(const void* data, i64 size) = nullptr;
            i32 (CORECLR_DELEGATE_CALLTYPE* OnCreate)(void* instance) = nullptr;
            i32 (CORECLR_DELEGATE_CALLTYPE* OnDestroy)(void* instance) = nullptr;
            i32 (CORECLR_DELEGATE_CALLTYPE* OnEnable)(void* instance) = nullptr;
            i32 (CORECLR_DELEGATE_CALLTYPE* OnDisable)(void* instance) = nullptr;
            i32 (CORECLR_DELEGATE_CALLTYPE* OnUpdate)(void* instance, f32 deltaTime) = nullptr;
            i32 (CORECLR_DELEGATE_CALLTYPE* OnFixedUpdate)(void* instance, f32 deltaTime) = nullptr;
            i32 (CORECLR_DELEGATE_CALLTYPE* OnLateUpdate)(void* instance, f32 deltaTime) = nullptr;
            i32 (CORECLR_DELEGATE_CALLTYPE* OnContact)(void* instance, i32 event, u64 other) = nullptr;
            i32 (CORECLR_DELEGATE_CALLTYPE* CallFunction)(void* instance, const char* name) = nullptr;
            void (CORECLR_DELEGATE_CALLTYPE* ButtonClicked)(u64 entity) = nullptr;
            void (CORECLR_DELEGATE_CALLTYPE* RuntimeStopped)() = nullptr;
        };

        CSharpScriptBackend(const DotNetInstallation& dotnet, const fs::path& scriptCoreDirectory);

        [[nodiscard]] std::string_view GetName() const override { return "C#"; }
        [[nodiscard]] std::vector<std::string> GetClassNames() const override;
        [[nodiscard]] bool HasClass(std::string_view className) const override;

        [[nodiscard]] std::string GetMenuPath(const std::string_view className) const override
        {
            return ManagedMenuPath(className);
        }

        [[nodiscard]] ScriptTitle GetTitle(std::string_view className) const override;

        [[nodiscard]] std::span<const ScriptFieldInfo> GetFields(std::string_view className) const override;
        [[nodiscard]] std::vector<std::string> GetFunctions(std::string_view className) const override;
        [[nodiscard]] std::vector<std::string> GetEvents(std::string_view className) const override;

        [[nodiscard]] Scope<ScriptInstance> CreateInstance(std::string_view className, Entity entity) override;

        bool LoadModule(const fs::path& path) override;
        bool LoadModuleFromMemory(std::span<const std::byte> data, std::string_view name) override;

        void OnRuntimeStart(Scene& scene) override;
        void OnRuntimeStop(Scene& scene) override;

        void OnButtonClicked(Entity button) override;

    private:
        void RefreshClasses();

    private:
        struct ClassInfo
        {
            std::vector<ScriptFieldInfo> Fields;
            std::vector<std::string> Functions;
            std::vector<std::string> Events;
        };

        DotNetHost m_Host;
        ManagedFunctions m_Functions;
        std::map<std::string, ClassInfo, std::less<>> m_Classes;
    };
}
