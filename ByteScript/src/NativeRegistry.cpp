#include "ByteScript/NativeRegistry.h"

#include <format>

namespace ByteScript
{
    NativeTypeBuilder& NativeTypeBuilder::Field(const std::string_view declaration)
    {
        m_Members.emplace_back(declaration);
        return *this;
    }

    NativeTypeBuilder& NativeTypeBuilder::Method(const std::string_view declaration)
    {
        m_Members.emplace_back(declaration);
        return *this;
    }

    NativeTypeBuilder& NativeRegistry::AddStruct(const std::string_view name)
    {
        m_Types.push_back(std::unique_ptr<NativeTypeBuilder>(new NativeTypeBuilder(std::format("struct {}", name))));
        return *m_Types.back();
    }

    NativeTypeBuilder& NativeRegistry::AddClass(const std::string_view name, const std::string_view base)
    {
        std::string header = std::format("class {}", name);
        if (!base.empty())
            header += std::format(" extends {}", base);

        m_Types.push_back(std::unique_ptr<NativeTypeBuilder>(new NativeTypeBuilder(std::move(header))));
        return *m_Types.back();
    }

    void NativeRegistry::AddEnum(const std::string_view name, const std::initializer_list<std::string_view> members)
    {
        std::string line = std::format("enum {} {{", name);
        for (const std::string_view member : members)
            line += std::format(" {},", member);

        line += " }";
        m_Enums.push_back(std::move(line));
    }

    void NativeRegistry::AddFunction(const std::string_view declaration)
    {
        m_Functions.emplace_back(declaration);
    }

    std::string NativeRegistry::BuildSource() const
    {
        std::string source;

        for (const std::string& line : m_Enums)
            source += line + "\n";

        for (const std::unique_ptr<NativeTypeBuilder>& type : m_Types)
        {
            source += type->m_Header + " {\n";
            for (const std::string& member : type->m_Members)
                source += "    " + member + "\n";
            source += "}\n";
        }

        for (const std::string& function : m_Functions)
            source += function + "\n";

        return source;
    }
}
