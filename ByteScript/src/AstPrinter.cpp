#include "ByteScript/AstPrinter.h"

#include <format>

namespace ByteScript
{
    namespace
    {
        std::string_view OperatorText(const UnaryOp op)
        {
            switch (op)
            {
                case UnaryOp::Negate: return "neg";
                case UnaryOp::Not:    return "!";
                case UnaryOp::BitNot: return "~";
            }

            return "?";
        }

        std::string_view OperatorText(const BinaryOp op)
        {
            switch (op)
            {
                case BinaryOp::Add:          return "+";
                case BinaryOp::Subtract:     return "-";
                case BinaryOp::Multiply:     return "*";
                case BinaryOp::Divide:       return "/";
                case BinaryOp::Remainder:    return "%";
                case BinaryOp::ShiftLeft:    return "<<";
                case BinaryOp::ShiftRight:   return ">>";
                case BinaryOp::BitAnd:       return "&";
                case BinaryOp::BitXor:       return "^";
                case BinaryOp::BitOr:        return "|";
                case BinaryOp::Coalesce:     return "??";
                case BinaryOp::Less:         return "<";
                case BinaryOp::LessEqual:    return "<=";
                case BinaryOp::Greater:      return ">";
                case BinaryOp::GreaterEqual: return ">=";
                case BinaryOp::Equal:        return "==";
                case BinaryOp::NotEqual:     return "!=";
                case BinaryOp::And:          return "&&";
                case BinaryOp::Or:           return "||";
            }

            return "?";
        }
    }

    std::string FormatType(const TypeRef& type)
    {
        std::string result(type.Name);

        if (!type.Arguments.empty())
        {
            result += '<';
            for (usize i = 0; i < type.Arguments.size(); i++)
            {
                if (i > 0)
                    result += ',';
                result += FormatType(type.Arguments[i]);
            }
            result += '>';
        }

        if (type.IsOptional)
            result += '?';

        return result;
    }

    std::string ToSExpression(const Expr& expr)
    {
        switch (expr.Kind)
        {
            case ExprKind::Literal:
                return std::string(As<LiteralExpr>(expr).Text);

            case ExprKind::Identifier:
                return std::string(As<IdentifierExpr>(expr).Name);

            case ExprKind::This:
                return "this";

            case ExprKind::Unary:
            {
                const auto& unary = As<UnaryExpr>(expr);
                return std::format("({} {})", OperatorText(unary.Op), ToSExpression(*unary.Operand));
            }

            case ExprKind::Binary:
            {
                const auto& binary = As<BinaryExpr>(expr);
                return std::format("({} {} {})", OperatorText(binary.Op), ToSExpression(*binary.Left), ToSExpression(*binary.Right));
            }

            case ExprKind::Range:
            {
                const auto& range = As<RangeExpr>(expr);
                return std::format("({} {} {})", range.IsInclusive ? "..=" : "..", ToSExpression(*range.Start), ToSExpression(*range.End));
            }

            case ExprKind::Cast:
            {
                const auto& cast = As<CastExpr>(expr);
                return std::format("(as {} {})", ToSExpression(*cast.Operand), FormatType(cast.Type));
            }

            case ExprKind::Member:
            {
                const auto& member = As<MemberExpr>(expr);
                return std::format("({} {} {})", member.IsOptional ? "?." : ".", ToSExpression(*member.Object), member.Name);
            }

            case ExprKind::Call:
            {
                const auto& call = As<CallExpr>(expr);

                std::string result = "(call";
                if (!call.TypeArguments.empty())
                {
                    result += '<';
                    for (usize i = 0; i < call.TypeArguments.size(); i++)
                    {
                        if (i > 0)
                            result += ',';
                        result += FormatType(call.TypeArguments[i]);
                    }
                    result += '>';
                }

                result += ' ';
                result += ToSExpression(*call.Callee);

                for (const Argument& argument : call.Arguments)
                {
                    result += ' ';
                    if (!argument.Name.empty())
                    {
                        result += argument.Name;
                        result += '=';
                    }
                    result += ToSExpression(*argument.Value);
                }

                result += ')';
                return result;
            }

            case ExprKind::Index:
            {
                const auto& index = As<IndexExpr>(expr);
                return std::format("([] {} {})", ToSExpression(*index.Object), ToSExpression(*index.Index));
            }

            case ExprKind::Lambda:
            {
                const auto& lambda = As<LambdaExpr>(expr);

                std::string result = "(lambda (";
                for (usize i = 0; i < lambda.Parameters.size(); i++)
                {
                    if (i > 0)
                        result += ' ';

                    result += lambda.Parameters[i].Name;
                    if (lambda.Parameters[i].Type)
                    {
                        result += ':';
                        result += FormatType(*lambda.Parameters[i].Type);
                    }
                }

                result += ") ";
                result += ToSExpression(*lambda.Body);
                result += ')';
                return result;
            }

            case ExprKind::List:
            {
                const auto& list = As<ListExpr>(expr);

                std::string result = "(list";
                for (const ExprPtr& element : list.Elements)
                {
                    result += ' ';
                    result += ToSExpression(*element);
                }

                result += ')';
                return result;
            }

            case ExprKind::InterpolatedString:
            {
                const auto& interpolated = As<InterpolatedStringExpr>(expr);

                std::string result = "(str";
                for (usize i = 0; i < interpolated.Texts.size(); i++)
                {
                    if (!interpolated.Texts[i].empty())
                        result += std::format(" \"{}\"", interpolated.Texts[i]);

                    if (i < interpolated.Parts.size())
                    {
                        result += ' ';
                        result += ToSExpression(*interpolated.Parts[i]);
                    }
                }

                result += ')';
                return result;
            }
        }

        return "?";
    }
}
