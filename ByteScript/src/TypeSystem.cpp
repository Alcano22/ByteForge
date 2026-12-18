#include "ByteScript/TypeSystem.h"

#include <format>
#include <initializer_list>

namespace ByteScript
{
    TypeTable::TypeTable()
    {
        m_Error  = Add({ .Category = TypeCategory::Error,  .Name = "<error>" });
        m_Void   = Add({ .Category = TypeCategory::Void,   .Name = "void"    });
        m_Null   = Add({ .Category = TypeCategory::Null,   .Name = "null"    });
        m_Bool   = Add({ .Category = TypeCategory::Bool,   .Name = "bool"    });
        m_String = Add({ .Category = TypeCategory::String, .Name = "String"  });

        m_Builtins.emplace(m_Bool->Name, m_Bool);
        m_Builtins.emplace(m_String->Name, m_String);

        for (const u8 bits : std::initializer_list<u8>{ 8, 16, 32, 64 })
        {
            AddNumber(TypeCategory::Integer, std::format("i{}", bits), bits, true);
            AddNumber(TypeCategory::Integer, std::format("u{}", bits), bits, false);
        }

        AddNumber(TypeCategory::Float, "f32", 32, true);
        AddNumber(TypeCategory::Float, "f64", 64, true);
    }

    const Type* TypeTable::Add(Type type)
    {
        m_Types.push_back(std::make_unique<Type>(std::move(type)));
        return m_Types.back().get();
    }

    void TypeTable::AddNumber(const TypeCategory category, std::string name, const u8 bits, const bool isSigned)
    {
        const Type* type = Add({ .Category = category, .Name = std::move(name), .Bits = bits, .IsSigned = isSigned });
        m_Builtins.emplace(type->Name, type);
    }

    const Type* TypeTable::FindBuiltin(const std::string_view name) const
    {
        const auto it = m_Builtins.find(name);
        return it != m_Builtins.end() ? it->second : nullptr;
    }

    const Type* TypeTable::GetOptional(const Type* element)
    {
        if (element->Category == TypeCategory::Optional || element->Category == TypeCategory::Null || element->IsError())
            return element;

        if (const auto it = m_Optionals.find(element); it != m_Optionals.end())
            return it->second;

        const Type* type = Add({ .Category = TypeCategory::Optional, .Name = element->Name + "?", .Element = element });
        m_Optionals.emplace(element, type);
        return type;
    }

    const Type* TypeTable::GetList(const Type* element)
    {
        if (const auto it = m_Lists.find(element); it != m_Lists.end())
            return it->second;

        const Type* type = Add({ .Category = TypeCategory::List,
                                 .Name = std::format("List<{}>", element->Name), .Element = element });
        m_Lists.emplace(element, type);
        return type;
    }

    const Type* TypeTable::GetFunction(const std::vector<const Type*>& parameters, const Type* returnType)
    {
        auto key = std::make_pair(parameters, returnType);
        if (const auto it = m_Functions.find(key); it != m_Functions.end())
            return it->second;

        std::string name = "fn(";
        for (usize i = 0; i < parameters.size(); i++)
        {
            if (i > 0)
                name += ", ";
            name += parameters[i]->Name;
        }
        name += ") -> " + returnType->Name;

        const Type* type = Add({ .Category = TypeCategory::Function, .Name = std::move(name),
                                 .Parameters = parameters, .Return = returnType });
        m_Functions.emplace(std::move(key), type);
        return type;
    }

    const Type* TypeTable::GetRange(const Type* element)
    {
        if (const auto it = m_Ranges.find(element); it != m_Ranges.end())
            return it->second;

        const Type* type = Add({ .Category = TypeCategory::Range, .Name = std::format("Range<{}>", element->Name),
                                 .Element = element });
        m_Ranges.emplace(element, type);
        return type;
    }

    const Type* TypeTable::GetSignal(const std::vector<const Type*>& parameters)
    {
        if (const auto it = m_Signals.find(parameters); it != m_Signals.end())
            return it->second;

        std::string name = "signal(";
        for (usize i = 0; i < parameters.size(); i++)
        {
            if (i > 0)
                name += ", ";
            name += parameters[i]->Name;
        }
        name += ')';

        const Type* type = Add({ .Category = TypeCategory::Signal, .Name = std::move(name), .Parameters = parameters });
        m_Signals.emplace(parameters, type);
        return type;
    }

    const Type* TypeTable::GetMeta(const Type* type)
    {
        if (const auto it = m_Metas.find(type); it != m_Metas.end())
            return it->second;

        const Type* meta = Add({ .Category = TypeCategory::Meta, .Name = "type " + type->Name,
                                 .Element = type, .Symbol = type->Symbol });
        m_Metas.emplace(type, meta);
        return meta;
    }

    const Type* TypeTable::CreateNamed(std::string name, TypeSymbol* symbol)
    {
        return Add({ .Category = TypeCategory::Named, .Name = std::move(name), .Symbol = symbol });
    }
}
