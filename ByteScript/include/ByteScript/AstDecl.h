#pragma once

#include "ByteScript/Ast.h"
#include "ByteScript/AstStmt.h"
#include "ByteScript/Core/Types.h"
#include "ByteScript/SourceLocation.h"

#include <optional>
#include <string_view>
#include <vector>

namespace ByteScript
{
    struct Parameter
    {
        SourceLocation Location;
        std::string_view Name;
        TypeRef Type;
        ExprPtr Default;
    };

    struct FnDecl
    {
        SourceLocation Location;
        std::vector<Annotation> Annotations;
        ModifierSet Modifiers;
        std::string_view Name;
        bool IsConstructor = false;
        std::vector<Parameter> Parameters;
        std::optional<TypeRef> ReturnType;
        StmtPtr Body;
    };

    struct SignalDecl
    {
        SourceLocation Location;
        std::string_view Name;
        std::vector<Parameter> Parameters;
    };

    struct EnumDecl
    {
        SourceLocation Location;
        std::string_view Name;
        std::vector<std::string_view> Members;
    };

    struct MemberList
    {
        std::vector<VarDecl> Fields;
        std::vector<SignalDecl> Signals;
        std::vector<FnDecl> Functions;
    };

    enum class TypeKind : u8
    {
        Class,
        Struct,
        Trait
    };

    struct TypeDecl
    {
        SourceLocation Location;
        TypeKind Kind = TypeKind::Class;
        std::string_view Name;
        std::optional<std::string_view> Base;
        std::vector<std::string_view> Interfaces;
        MemberList Members;
    };

    struct ScriptFile
    {
        std::optional<std::string_view> Extends;
        MemberList Members;
        std::vector<EnumDecl> Enums;
        std::vector<TypeDecl> Types;

        [[nodiscard]] bool IsScript() const
        {
            return Extends.has_value() || !Members.Fields.empty() ||
                   !Members.Signals.empty() || !Members.Functions.empty();
        }
    };
}
