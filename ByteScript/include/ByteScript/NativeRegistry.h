#pragma once

#include <initializer_list>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace ByteScript
{
    class NativeTypeBuilder
    {
    public:
        NativeTypeBuilder& Field(std::string_view declaration);
        NativeTypeBuilder& Method(std::string_view declaration);

    private:
        explicit NativeTypeBuilder(std::string header)
            : m_Header(std::move(header)) {}

    private:
        friend class NativeRegistry;

        std::string m_Header;
        std::vector<std::string> m_Members;
    };

    class NativeRegistry
    {
    public:
        NativeTypeBuilder& AddStruct(std::string_view name);
        NativeTypeBuilder& AddClass(std::string_view name, std::string_view base = {});
        void AddEnum(std::string_view name, std::initializer_list<std::string_view> members);
        void AddFunction(std::string_view declaration);

        [[nodiscard]] std::string_view GetDefaultScriptBase() const { return m_DefaultScriptBase; }
        void SetDefaultScriptBase(const std::string_view name) { m_DefaultScriptBase = name; }

        [[nodiscard]] std::string BuildSource() const;

    private:
        std::vector<std::unique_ptr<NativeTypeBuilder>> m_Types;
        std::vector<std::string> m_Enums;
        std::vector<std::string> m_Functions;
        std::string m_DefaultScriptBase;
    };
}
