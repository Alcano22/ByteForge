#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Core/NonCopyable.h"
#include "Engine/Scripting/ScriptBackend.h"

#include <string>
#include <string_view>
#include <vector>

namespace ByteForge
{
    class Scene;

    struct ScriptClassInfo
    {
        std::string Name;
        std::string DisplayName;
        std::string Backend;
        std::string MenuPath;
    };

    class BYTEFORGE_API ScriptEngine : NonCopyable
    {
    public:
        ScriptEngine();
        ~ScriptEngine();

        void RegisterBackend(Scope<ScriptBackend> backend);

        [[nodiscard]] ScriptBackend* FindBackend(std::string_view className) const;
        [[nodiscard]] ScriptBackend* FindBackendByName(std::string_view name) const;

        [[nodiscard]] std::string GetDisplayName(std::string_view className) const;
        [[nodiscard]] ScriptTitle GetTitle(std::string_view className) const;
        [[nodiscard]] std::vector<ScriptClassInfo> GetClasses() const;
        [[nodiscard]] std::span<const ScriptFieldInfo> GetFields(std::string_view className) const;
        [[nodiscard]] std::vector<std::string> GetFunctions(std::string_view className) const;
        [[nodiscard]] std::vector<std::string> GetEvents(std::string_view className) const;

        void OnRuntimeStart(Scene& scene) const;
        void OnRuntimeStop(Scene& scene) const;

        void OnButtonClicked(Entity button) const;

        [[nodiscard]] static ScriptEngine& Get();

    private:
        void TryRegisterCSharpBackend();

    private:
        std::vector<Scope<ScriptBackend>> m_Backends;

        static ScriptEngine* s_Instance;
    };
}
