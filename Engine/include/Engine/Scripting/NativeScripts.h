#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Scene/ScriptableEntity.h"

#include <functional>
#include <initializer_list>
#include <map>
#include <string>
#include <type_traits>
#include <utility>

namespace ByteForge
{
    class BYTEFORGE_API NativeScripts
    {
    public:
        using Factory = std::function<Scope<ScriptableEntity>()>;
        using Functions = std::map<std::string, std::function<void(ScriptableEntity&)>, std::less<>>;

        template<typename T>
        static void Register(std::string className,
                             const std::initializer_list<std::pair<std::string, void (T::*)()>> functions = {})
        {
            static_assert(std::is_base_of_v<ScriptableEntity, T>,
                          "NativeScripts::Register: T must derive from ScriptableEntity");
            static_assert(std::is_default_constructible_v<T>,
                          "NativeScripts::Register: T must be default-constructible");

            Functions callable;
            for (const auto& [name, method] : functions)
            {
                const auto function = method;
                callable.emplace(name, [function](ScriptableEntity& script)
                {
                    (static_cast<T&>(script).*function)();
                });
            }

            RegisterFactory(std::move(className), [] { return Scope<ScriptableEntity>(MakeScope<T>()); },
                            std::move(callable));
        }

        static void RegisterFactory(std::string className, Factory factory, Functions functions = {});
    };
}
