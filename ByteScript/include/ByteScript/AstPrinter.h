#pragma once

#include "ByteScript/Ast.h"
#include "ByteScript/AstDecl.h"

#include <string>

namespace ByteScript
{
    [[nodiscard]] std::string ToSExpression(const Expr& expr);
    [[nodiscard]] std::string ToSExpression(const Stmt& stmt);
    [[nodiscard]] std::string ToSExpression(const FnDecl& function);
    [[nodiscard]] std::string ToSExpression(const ScriptFile& file);

    [[nodiscard]] std::string FormatType(const TypeRef& type);
}
