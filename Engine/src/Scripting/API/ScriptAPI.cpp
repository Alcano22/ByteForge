#include "Engine/Scripting/API/ScriptAPI.h"
#include "Scripting/API/CoreAPI.h"
#include "Scripting/API/PhysicsAPI.h"
#include "Scripting/API/InputAPI.h"
#include "Scripting/API/MathAPI.h"
#include "Scripting/API/LogicAPI.h"
#include "Scripting/API/TimeAPI.h"
#include "Scripting/API/RandomAPI.h"
#include "Scripting/API/StringAPI.h"
#include "Scripting/API/AudioAPI.h"
#include "Scripting/API/ParticleAPI.h"
#include "Scripting/API/WindowAPI.h"
#include "Scripting/API/UIAPI.h"
#include "Scripting/API/CameraAPI.h"
#include "Scripting/API/LightAPI.h"
#include "Scripting/API/MeshAPI.h"
#include "Scripting/API/ColliderAPI.h"

#include <format>
#include <stdexcept>

namespace ByteForge
{
    Scene& ScriptCallContext::RequireScene() const
    {
        if (ActiveScene == nullptr)
            throw ScriptError("No scene is running");

        return *ActiveScene;
    }

    Entity ScriptCallContext::Resolve(const EntityRef entity) const
    {
        Scene& scene = RequireScene();
        if (!entity.IsSet())
            throw ScriptError("Entity reference is not set");

        const Entity resolved = scene.FindEntityByUUID(entity.Id);
        if (!resolved.IsValid())
            throw ScriptError("Entity {} no longer exists", static_cast<u64>(entity.Id));

        return resolved;
    }

    std::string DescribeType(const ScriptParameter& parameter)
    {
        std::string name(ScriptFieldTypeName(parameter.Type));
        if (parameter.Type == ScriptFieldType::Asset)
            name += ':' + std::string(AssetTypeToString(parameter.Asset));
        return name;
    }

    std::string GetSignature(const ScriptFunction& function)
    {
        std::string signature = "(";
        for (usize i = 0; i < function.Parameters.size(); ++i)
        {
            if (i > 0)
                signature += ',';
            signature += DescribeType(function.Parameters[i]);
        }

        signature += ")->";
        signature += function.Result ? DescribeType(*function.Result) : "Void";
        return signature;
    }

    void ValidateArguments(const ScriptFunction& function, const std::span<const ScriptValue> arguments)
    {
        if (arguments.size() != function.Parameters.size())
            throw ScriptError("{} expects {} argument(s), got {}",
                              function.Id, function.Parameters.size(), arguments.size());

        for (usize i = 0; i < arguments.size(); ++i)
        {
            const ScriptParameter& parameter = function.Parameters[i];

            bool matches = GetFieldType(arguments[i]) == parameter.Type;
            if (const auto* asset = std::get_if<AssetRef>(&arguments[i]); matches && asset != nullptr)
                matches = !asset->IsSet() || asset->Type == parameter.Asset;

            if (!matches)
                throw ScriptError("{}: argument '{}' must be {}",
                                  function.Id, parameter.Name, DescribeType(parameter));
        }
    }

    ScriptAPI::ScriptAPI()
    {
        RegisterCoreAPI(*this);
        RegisterPhysicsAPI(*this);
        RegisterAudioAPI(*this);
        RegisterParticleAPI(*this);
        RegisterMathAPI(*this);
        RegisterLogicAPI(*this);
        RegisterStringAPI(*this);
        RegisterTimeAPI(*this);
        RegisterRandomAPI(*this);
        RegisterInputAPI(*this);
        RegisterWindowAPI(*this);
        RegisterUIAPI(*this);
        RegisterCameraAPI(*this);
        RegisterLightAPI(*this);
        RegisterMeshAPI(*this);
        RegisterColliderAPI(*this);
    }

    const ScriptAPI& ScriptAPI::Get()
    {
        static const ScriptAPI instance;
        return instance;
    }

    u32 ScriptAPI::FindIndex(const std::string_view id) const
    {
        const auto it = m_Indices.find(id);
        return it != m_Indices.end() ? it->second : InvalidIndex;
    }

    const ScriptFunction* ScriptAPI::Find(const std::string_view id) const
    {
        const u32 index = FindIndex(id);
        return index != InvalidIndex ? &m_Functions[index] : nullptr;
    }

    const ScriptFunction& ScriptAPI::GetFunction(const u32 index) const
    {
        if (index >= m_Functions.size())
            throw ScriptError("Unknown script function index {}", index);
        return m_Functions[index];
    }

    const ScriptEnum* ScriptAPI::FindEnum(const std::string_view name) const
    {
        const auto it = m_Enums.find(name);
        return it != m_Enums.end() ? it->second : nullptr;
    }

    std::vector<const ScriptEnum*> ScriptAPI::GetEnums() const
    {
        std::vector<const ScriptEnum*> enums;
        enums.reserve(m_Enums.size());
        for (const auto& [name, scriptEnum] : m_Enums)
            enums.push_back(scriptEnum);
        return enums;
    }

    void ScriptAPI::Add(ScriptFunction function)
    {
        const usize dot = function.Id.find('.');
        if (dot == std::string::npos || dot == 0 || dot + 1 == function.Id.size())
            throw LogicError("Script function id '{}' must look like 'Category.Name'", function.Id);

        if (m_Indices.contains(function.Id))
            throw LogicError("Script function '{}' is registered twice", function.Id);

        function.Category = function.Id.substr(0, dot);

        for (const ScriptParameter& parameter : function.Parameters)
        {
            if (parameter.Enum != nullptr)
                m_Enums.try_emplace(parameter.Enum->Name, parameter.Enum);
        }
        if (function.Result && function.Result->Enum != nullptr)
            m_Enums.try_emplace(function.Result->Enum->Name, function.Result->Enum);

        m_Indices.emplace(function.Id, static_cast<u32>(m_Functions.size()));
        m_Functions.push_back(std::move(function));
    }
}
