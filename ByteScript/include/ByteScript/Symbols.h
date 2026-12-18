#pragma once

#include "ByteScript/AstDecl.h"
#include "ByteScript/Core/Types.h"
#include "ByteScript/SourceLocation.h"
#include "ByteScript/TypeSystem.h"

#include <memory>
#include <string_view>
#include <vector>

namespace ByteScript
{
    struct SourceFile;
    struct TypeSymbol;

    struct ParameterSymbol
    {
        std::string_view Name;
        const Type* ParameterType = nullptr;
        bool HasDefault = false;
    };

    struct FieldSymbol
    {
        std::string_view Name;
        SourceLocation Location;
        const VarDecl* Syntax = nullptr;
        const Type* FieldType = nullptr;
        bool IsMutable = true;
        bool IsPrivate = false;
        bool IsStatic = false;
        bool IsWeak = false;
        bool IsExported = false;
    };

    struct FunctionSymbol
    {
        std::string_view Name;
        SourceLocation Location;
        const FnDecl* Syntax = nullptr;
        TypeSymbol* Owner = nullptr;
        std::vector<ParameterSymbol> Parameters;
        const Type* ReturnType = nullptr;
        bool IsConstructor = false;
        bool IsStatic = false;
        bool IsPrivate = false;
        bool IsVirtual = false;
        bool IsOverride = false;
        bool IsNative = false;
    };

    struct SignalSymbol
    {
        std::string_view Name;
        SourceLocation Location;
        std::vector<ParameterSymbol> Parameters;
    };

    enum class TypeSymbolKind : u8
    {
        Enum, Struct, Class, Trait, Script
    };

    struct TypeSymbol
    {
        std::string_view Name;
        TypeSymbolKind Kind = TypeSymbolKind::Class;
        SourceLocation Location;
        SourceFile* File = nullptr;
        const Type* SelfType = nullptr;
        bool IsNative = false;

        const TypeDecl* SyntaxType = nullptr;
        const EnumDecl* SyntaxEnum = nullptr;
        const ScriptFile* SyntaxScript = nullptr;

        TypeSymbol* Base = nullptr;
        std::vector<TypeSymbol*> Traits;
        std::vector<std::string_view> EnumMembers;
        std::vector<FieldSymbol> Fields;
        std::vector<std::unique_ptr<FunctionSymbol>> Functions;
        std::vector<SignalSymbol> Signals;

        [[nodiscard]] const FieldSymbol* FindField(std::string_view name) const;
        [[nodiscard]] const FunctionSymbol* FindFunction(std::string_view name) const;
        [[nodiscard]] const SignalSymbol* FindSignal(std::string_view name) const;

        [[nodiscard]] bool DerivesFrom(const TypeSymbol& other) const;
    };

    [[nodiscard]] std::string_view KindName(TypeSymbolKind kind);
}
