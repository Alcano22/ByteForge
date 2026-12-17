#pragma once

#include "ByteScript/Ast.h"

#include <string>

namespace ByteScript
{
    [[nodiscard]] std::string ToSExpression(const Expr& expr);

    [[nodiscard]] std::string FormatType(const TypeRef& type);
}
