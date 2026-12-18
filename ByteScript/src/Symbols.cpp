#include "ByteScript/Symbols.h"

namespace ByteScript
{
    const FieldSymbol* TypeSymbol::FindField(const std::string_view name) const
    {
        for (const TypeSymbol* type = this; type; type = type->Base)
        {
            for (const FieldSymbol& field : type->Fields)
            {
                if (field.Name == name)
                    return &field;
            }
        }

        return nullptr;
    }

    const FunctionSymbol* TypeSymbol::FindFunction(const std::string_view name) const
    {
        for (const TypeSymbol* type = this; type; type = type->Base)
        {
            for (const std::unique_ptr<FunctionSymbol>& function : type->Functions)
            {
                if (function->Name == name)
                    return function.get();
            }
        }

        return nullptr;
    }

    const SignalSymbol* TypeSymbol::FindSignal(const std::string_view name) const
    {
        for (const TypeSymbol* type = this; type; type = type->Base)
        {
            for (const SignalSymbol& signal : type->Signals)
            {
                if (signal.Name == name)
                    return &signal;
            }
        }

        return nullptr;
    }

    bool TypeSymbol::DerivesFrom(const TypeSymbol& other) const
    {
        for (const TypeSymbol* type = this; type; type = type->Base)
        {
            if (type == &other)
                return true;

            for (const TypeSymbol* trait : type->Traits)
            {
                if (trait == &other)
                    return true;
            }
        }

        return false;
    }

    std::string_view KindName(const TypeSymbolKind kind)
    {
        switch (kind)
        {
            case TypeSymbolKind::Enum:   return "enum";
            case TypeSymbolKind::Struct: return "struct";
            case TypeSymbolKind::Class:  return "class";
            case TypeSymbolKind::Trait:  return "trait";
            case TypeSymbolKind::Script: return "script";
        }

        return "type";
    }
}
