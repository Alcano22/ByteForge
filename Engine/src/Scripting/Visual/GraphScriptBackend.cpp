#include "Scripting/Visual/GraphScriptBackend.h"
#include "Scripting/Visual/GraphCompiler.h"
#include "Scripting/Visual/GraphScriptInstance.h"

#include "Engine/Assets/AssetRegistry.h"
#include "Engine/Core/Log.h"
#include "Engine/Scripting/Visual/GraphDebugger.h"
#include "Engine/Scripting/Visual/ScriptGraphSerializer.h"

#include <filesystem>
#include <format>
#include <stdexcept>
#include <utility>

namespace ByteForge
{
    std::vector<std::string> GraphScriptBackend::GetClassNames() const
    {
        Refresh(false);

        std::vector<std::string> names;
        names.reserve(m_Classes.size());
        for (const auto& [name, graphClass] : m_Classes)
            names.push_back(name);
        return names;
    }

    bool GraphScriptBackend::HasClass(const std::string_view className) const
    {
        return Find(className) != nullptr;
    }

    std::span<const ScriptFieldInfo> GraphScriptBackend::GetFields(const std::string_view className) const
    {
        const GraphClass* graphClass = Find(className);
        return graphClass != nullptr && graphClass->Program
             ? std::span<const ScriptFieldInfo>(graphClass->Program->Fields)
             : std::span<const ScriptFieldInfo>{};
    }

    std::vector<std::string> GraphScriptBackend::GetFunctions(const std::string_view className) const
    {
        const GraphClass* graphClass = Find(className);
        if (graphClass == nullptr || !graphClass->Program)
            return {};

        std::vector<std::string> names;
        for (const auto& [name, instruction] : graphClass->Program->Functions)
            names.push_back(name);
        return names;
    }

    std::string GraphScriptBackend::GetDisplayName(const std::string_view className) const
    {
        const GraphClass* graphClass = Find(className);
        return graphClass != nullptr ? graphClass->DisplayName : std::string(className);
    }

    Scope<ScriptInstance> GraphScriptBackend::CreateInstance(const std::string_view className, const Entity entity)
    {
        const GraphClass* graphClass = Find(className);
        if (graphClass == nullptr)
            throw Error("Script graph '{}' does not exist", className);

        if (!graphClass->Program)
            throw Error("Script graph '{}' has errors: {}",
                        graphClass->DisplayName, graphClass->Error);

        return MakeScope<GraphScriptInstance>(graphClass->Program, entity);
    }

    void GraphScriptBackend::OnRuntimeStart(Scene&)
    {
        GraphDebugger::ClearErrors();
        Refresh(true);
    }

    void GraphScriptBackend::Refresh(const bool force) const
    {
        const u64 revision = AssetRegistry::GetRevision();
        if (!force && revision == m_Revision) return;
        m_Revision = revision;

        m_Classes.clear();
        for (const AssetMetadata& metadata : AssetRegistry::GetAssetsOfType(AssetType::ScriptGraph))
        {
            GraphClass graphClass{
                .DisplayName = ToGenericUtf8(fs::path(metadata.Path).replace_extension())
            };

            if (auto data = AssetRegistry::ReadJson(metadata.Handle); !data)
                graphClass.Error = std::format("cannot load: {}", data.error());
            else if (auto graph = DeserializeScriptGraph(*data); !graph)
                graphClass.Error = std::format("cannot load: {}", graph.error());
            else if (auto program = CompileScriptGraph(*graph); !program)
                graphClass.Error = program.error();
            else
            {
                program->Graph = metadata.Handle;
                graphClass.Program = MakeRef<const GraphProgram>(std::move(*program));
            }

            if (!graphClass.Error.empty())
                CORE_WARN("Script graph '{}': {}", graphClass.DisplayName, graphClass.Error);

            m_Classes.insert_or_assign(ScriptGraphClassName(metadata.Handle), std::move(graphClass));
        }
    }

    const GraphScriptBackend::GraphClass* GraphScriptBackend::Find(const std::string_view className) const
    {
        Refresh(false);

        const auto it = m_Classes.find(className);
        return it != m_Classes.end() ? &it->second : nullptr;
    }
}
