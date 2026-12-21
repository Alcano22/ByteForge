#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Core/Timestep.h"
#include "Engine/Scene/Entity.h"
#include "Engine/Scripting/ScriptField.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>
#include <filesystem>
#include <optional>
#include <span>

namespace ByteForge
{
    class Scene;

    enum class ContactEvent { SensorEnter, SensorExit, CollisionEnter, CollisionExit, ControllerHit };

    class BYTEFORGE_API ScriptInstance
    {
    public:
        virtual ~ScriptInstance() = default;

        virtual void OnCreate() = 0;
        virtual void OnDestroy() = 0;
        virtual void OnEnable() = 0;
        virtual void OnDisable() = 0;
        virtual void OnUpdate(Timestep ts) = 0;
        virtual void OnFixedUpdate(Timestep ts) = 0;
        virtual void OnLateUpdate(Timestep ts) = 0;
        virtual void OnContact(ContactEvent event, Entity other) = 0;
        virtual bool CallFunction(std::string_view) { return false; }
        virtual void SetScriptId(UUID) {}

        [[nodiscard]] virtual std::optional<ScriptValue> GetField(std::string_view) const { return std::nullopt; }
        virtual bool SetField(std::string_view, const ScriptValue&) { return false; }

        [[nodiscard]] virtual std::optional<ScriptValue> GetPinValue(UUID, std::string_view) const
        {
            return std::nullopt;
        }
    };

    struct ScriptTitle
    {
        std::string Name;
        std::string Qualifier;
    };

    class BYTEFORGE_API ScriptBackend
    {
    public:
        virtual ~ScriptBackend() = default;

        [[nodiscard]] virtual std::string_view GetName() const = 0;
        [[nodiscard]] virtual std::vector<std::string> GetClassNames() const = 0;
        [[nodiscard]] virtual bool HasClass(std::string_view className) const = 0;
        [[nodiscard]] virtual std::span<const ScriptFieldInfo> GetFields(std::string_view) const { return {}; }
        [[nodiscard]] virtual std::vector<std::string> GetFunctions(std::string_view) const { return {}; }
        [[nodiscard]] virtual std::vector<std::string> GetEvents(std::string_view) const { return {}; }
        [[nodiscard]] virtual std::string GetDisplayName(const std::string_view className) const
        {
            return std::string(className);
        }

        [[nodiscard]] virtual std::string GetMenuPath(const std::string_view className) const
        {
            return GetDisplayName(className);
        }

        [[nodiscard]] virtual ScriptTitle GetTitle(const std::string_view className) const
        {
            std::string path = GetMenuPath(className);

            const usize slash = path.rfind('/');
            if (slash == std::string::npos)
                return { .Name = std::move(path) };

            return { .Name = path.substr(slash + 1), .Qualifier = path.substr(0, slash) };
        }

        [[nodiscard]] virtual Scope<ScriptInstance> CreateInstance(std::string_view className, Entity entity) = 0;

        virtual bool LoadModule(const fs::path&) { return false; }
        virtual bool LoadModuleFromMemory(std::span<const std::byte>, std::string_view) { return false; }

        virtual void OnRuntimeStart(Scene&) {}
        virtual void OnRuntimeStop(Scene&) {}

        virtual void OnButtonClicked(Entity) {}
    };
}
