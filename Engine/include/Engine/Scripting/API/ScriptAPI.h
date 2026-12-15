#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Core/NonCopyable.h"
#include "Engine/Scripting/API/ScriptBinding.h"

#include <cstdint>
#include <limits>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ByteForge
{
    enum class ScriptPurity : u8 { Impure, Pure };

    class BYTEFORGE_API ScriptAPI : NonCopyable
    {
    public:
        template<auto Fn, usize N>
        void Register(std::string id, std::string displayName, const ScriptPurity purity,
                      const char* const (&parameterNames)[N])
        {
            Add(ScriptFunction{
                .Id          = std::move(id),
                .DisplayName = std::move(displayName),
                .Parameters  = Detail::DescribeParameters<Fn>(parameterNames),
                .Result      = Detail::DescribeResult<Fn>(),
                .Pure        = purity == ScriptPurity::Pure,
                .Invoke      = &Detail::Invoke<Fn>
            });
        }

        template<auto Fn>
        void Register(std::string id, std::string displayName, const ScriptPurity purity)
        {
            static_assert(Detail::FunctionTraits<decltype(Fn)>::Arity == 0,
                          "Name the parameters of this script function");

            Add(ScriptFunction{
                .Id          = std::move(id),
                .DisplayName = std::move(displayName),
                .Result      = Detail::DescribeResult<Fn>(),
                .Pure        = purity == ScriptPurity::Pure,
                .Invoke      = &Detail::Invoke<Fn>
            });
        }

        template<auto Fn, usize N>
        void RegisterHidden(std::string id, const ScriptPurity purity, const char* const (&parameterNames)[N])
        {
            std::string displayName = id;
            Add(ScriptFunction{
                .Id          = std::move(id),
                .DisplayName = std::move(displayName),
                .Parameters  = Detail::DescribeParameters<Fn>(parameterNames),
                .Result      = Detail::DescribeResult<Fn>(),
                .Pure        = purity == ScriptPurity::Pure,
                .Invoke      = &Detail::Invoke<Fn>,
                .Hidden      = true
            });
        }

        [[nodiscard]] std::span<const ScriptFunction> GetFunctions() const { return m_Functions; }
        [[nodiscard]] u32 FindIndex(std::string_view id) const;
        [[nodiscard]] const ScriptFunction* Find(std::string_view id) const;

        [[nodiscard]] const ScriptFunction& GetFunction(u32 index) const;

        [[nodiscard]] const ScriptEnum* FindEnum(std::string_view name) const;
        [[nodiscard]] std::vector<const ScriptEnum*> GetEnums() const;

        [[nodiscard]] static const ScriptAPI& Get();

    private:
        ScriptAPI();

        void Add(ScriptFunction function);

    public:
        static constexpr u32 InvalidIndex = std::numeric_limits<u32>::max();

    private:
        std::vector<ScriptFunction> m_Functions;
        std::map<std::string, u32, std::less<>> m_Indices;
        std::map<std::string_view, const ScriptEnum*, std::less<>> m_Enums;
    };
}
