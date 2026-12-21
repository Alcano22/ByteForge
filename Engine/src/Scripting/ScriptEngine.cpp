#include "Engine/Scripting/ScriptEngine.h"
#include "Engine/Core/DotNetLocator.h"
#include "Engine/Core/RuntimePaths.h"
#include "Engine/Core/Log.h"
#include "Scripting/NativeScriptBackend.h"
#include "Scripting/CSharp/CSharpScriptBackend.h"
#include "Scripting/Visual/GraphScriptBackend.h"

#include <algorithm>
#include <exception>
#include <stdexcept>
#include <utility>
#include <filesystem>
#include <optional>

namespace ByteForge
{
    ScriptEngine* ScriptEngine::s_Instance = nullptr;

    ScriptEngine::ScriptEngine()
    {
        if (s_Instance != nullptr)
            throw LogicError("ScriptEngine: only one instance may exist");

        s_Instance = this;
        RegisterBackend(MakeScope<NativeScriptBackend>());
        RegisterBackend(MakeScope<GraphScriptBackend>());
        TryRegisterCSharpBackend();
    }

    ScriptEngine::~ScriptEngine()
    {
        m_Backends.clear();
        s_Instance = nullptr;
    }

    ScriptEngine& ScriptEngine::Get()
    {
        if (s_Instance == nullptr)
            throw LogicError("ScriptEngine: no instance exists, it is created by the Application");

        return *s_Instance;
    }

    void ScriptEngine::RegisterBackend(Scope<ScriptBackend> backend)
    {
        if (!backend)
            throw LogicError("ScriptEngine::RegisterBackend: the backend must not be null");

        CORE_DEBUG("Script backend '{}' registered", backend->GetName());
        m_Backends.push_back(std::move(backend));
    }

    ScriptBackend* ScriptEngine::FindBackend(const std::string_view className) const
    {
        for (const auto& backend : m_Backends)
        {
            if (backend->HasClass(className))
                return backend.get();
        }
        return nullptr;
    }

    ScriptBackend* ScriptEngine::FindBackendByName(const std::string_view name) const
    {
        for (const auto& backend : m_Backends)
        {
            if (backend->GetName() == name)
                return backend.get();
        }
        return nullptr;
    }

    std::string ScriptEngine::GetDisplayName(const std::string_view className) const
    {
        const ScriptBackend* backend = FindBackend(className);
        return backend != nullptr ? backend->GetDisplayName(className) : std::string(className);
    }

    ScriptTitle ScriptEngine::GetTitle(const std::string_view className) const
    {
        const ScriptBackend* backend = FindBackend(className);
        return backend != nullptr ? backend->GetTitle(className) : ScriptTitle{ .Name = std::string(className) };
    }

    std::vector<ScriptClassInfo> ScriptEngine::GetClasses() const
    {
        std::vector<ScriptClassInfo> classes;
        for (const auto& backend : m_Backends)
        {
            for (std::string& name : backend->GetClassNames())
            {
                std::string displayName = backend->GetDisplayName(name);
                std::string menuPath = backend->GetMenuPath(name);

                classes.push_back({ .Name = std::move(name), .DisplayName = std::move(displayName),
                                    .Backend = std::string(backend->GetName()),
                                    .MenuPath = std::move(menuPath) });
            }
        }

        std::ranges::sort(classes, {}, &ScriptClassInfo::DisplayName);
        return classes;
    }

    std::span<const ScriptFieldInfo> ScriptEngine::GetFields(const std::string_view className) const
    {
        const ScriptBackend* backend = FindBackend(className);
        return backend != nullptr ? backend->GetFields(className) : std::span<const ScriptFieldInfo>{};
    }

    std::vector<std::string> ScriptEngine::GetFunctions(const std::string_view className) const
    {
        const ScriptBackend* backend = FindBackend(className);
        return backend != nullptr ? backend->GetFunctions(className) : std::vector<std::string>{};
    }

    std::vector<std::string> ScriptEngine::GetEvents(const std::string_view className) const
    {
        const ScriptBackend* backend = FindBackend(className);
        return backend != nullptr ? backend->GetEvents(className) : std::vector<std::string>{};
    }

    void ScriptEngine::OnRuntimeStart(Scene& scene) const
    {
        for (const auto& backend : m_Backends)
        {
            try
            {
                backend->OnRuntimeStart(scene);
            } catch (const std::exception& e)
            {
                CORE_ERROR("Script backend '{}' failed to start: {}", backend->GetName(), e.what());
            }
        }
    }

    void ScriptEngine::OnRuntimeStop(Scene& scene) const
    {
        for (const auto& backend : m_Backends)
        {
            try
            {
                backend->OnRuntimeStop(scene);
            } catch (const std::exception& e)
            {
                CORE_ERROR("Script backend '{}' failed to stop: {}", backend->GetName(), e.what());
            }
        }
    }

    void ScriptEngine::OnButtonClicked(const Entity button) const
    {
        for (const auto& backend : m_Backends)
            backend->OnButtonClicked(button);
    }

    void ScriptEngine::TryRegisterCSharpBackend()
    {
        const fs::path directory = RuntimePaths::GetDataDirectory() / "ScriptCore";

        std::error_code error;
        if (!fs::is_regular_file(directory / "ScriptCore.dll", error))
        {
            CORE_WARN("C# scripting unavailable: no ScriptCore in '{}'", ToUtf8(directory));
            return;
        }

        const std::optional<DotNetInstallation> dotnet = DotNetLocator::Find(DotNetComponent::Runtime);
        if (!dotnet)
        {
            CORE_WARN("C# scripting unavailable: no .NET {} runtime found", DotNetMajorVersion);
            return;
        }

        try
        {
            RegisterBackend(MakeScope<CSharpScriptBackend>(*dotnet, directory));
        } catch (const std::exception& e)
        {
            CORE_ERROR("C# scripting unavailable: {}", e.what());
        }
    }
}
