#pragma once

#include "ByteScript/Core/Types.h"

#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace ByteScript
{
    struct TypeSymbol;

    enum class TypeCategory : u8
    {
        Error,
        Void,
        Bool,
        Integer,
        Float,
        String,
        Null,
        Optional,
        List,
        Function,
        Range,
        Signal,
        Meta,
        Named
    };

    struct Type
    {
        TypeCategory Category = TypeCategory::Error;
        std::string Name;
        u8 Bits = 0;
        bool IsSigned = false;
        const Type* Element = nullptr;
        std::vector<const Type*> Parameters;
        const Type* Return = nullptr;
        TypeSymbol* Symbol = nullptr;

        [[nodiscard]] bool IsError() const { return Category == TypeCategory::Error; }
        [[nodiscard]] bool IsNumeric() const { return Category == TypeCategory::Integer ||
                                                      Category == TypeCategory::Float; }
    };

    class TypeTable
    {
    public:
        TypeTable();

        TypeTable(const TypeTable&) = delete;
        TypeTable& operator=(const TypeTable&) = delete;

        [[nodiscard]] const Type* Error() const { return m_Error; }
        [[nodiscard]] const Type* Void() const { return m_Void; }
        [[nodiscard]] const Type* Null() const { return m_Null; }
        [[nodiscard]] const Type* Bool() const { return m_Bool; }
        [[nodiscard]] const Type* String() const { return m_String; }

        [[nodiscard]] const Type* FindBuiltin(std::string_view name) const;

        const Type* GetOptional(const Type* element);
        const Type* GetList(const Type* element);
        const Type* GetFunction(const std::vector<const Type*>& parameters, const Type* returnType);
        const Type* GetRange(const Type* element);
        const Type* GetSignal(const std::vector<const Type*>& parameters);
        const Type* GetMeta(const Type* type);
        const Type* CreateNamed(std::string name, TypeSymbol* symbol);

    private:
        const Type* Add(Type type);
        void AddNumber(TypeCategory category, std::string name, u8 bits, bool isSigned);

    private:
        std::vector<std::unique_ptr<Type>> m_Types;
        std::unordered_map<std::string_view, const Type*> m_Builtins;
        std::map<const Type*, const Type*> m_Optionals;
        std::map<const Type*, const Type*> m_Lists;
        std::map<std::pair<std::vector<const Type*>, const Type*>, const Type*> m_Functions;
        std::map<const Type*, const Type*> m_Ranges;
        std::map<const Type*, const Type*> m_Metas;
        std::map<std::vector<const Type*>, const Type*> m_Signals;

        const Type* m_Error = nullptr;
        const Type* m_Void = nullptr;
        const Type* m_Null = nullptr;
        const Type* m_Bool = nullptr;
        const Type* m_String = nullptr;
    };
}
