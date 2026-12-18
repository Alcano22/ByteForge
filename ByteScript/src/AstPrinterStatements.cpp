#include "ByteScript/AstPrinter.h"

#include <format>
#include <string>
#include <vector>

namespace ByteScript
{
    namespace
    {
        std::string Join(const std::vector<std::string>& parts, const std::string_view separator)
        {
            std::string result;
            for (usize i = 0; i < parts.size(); i++)
            {
                if (i > 0)
                    result += separator;
                result += parts[i];
            }

            return result;
        }

        std::string_view AssignText(const AssignOp op)
        {
            switch (op)
            {
                case AssignOp::Assign:    return "=";
                case AssignOp::Add:       return "+=";
                case AssignOp::Subtract:  return "-=";
                case AssignOp::Multiply:  return "*=";
                case AssignOp::Divide:    return "/=";
                case AssignOp::Remainder: return "%=";
            }

            return "?";
        }

        std::string Prefix(const std::vector<Annotation>& annotations, const ModifierSet& modifiers)
        {
            std::string result;

            for (const Annotation& annotation : annotations)
            {
                result += '@';
                result += annotation.Name;

                if (!annotation.Arguments.empty())
                {
                    result += '(';
                    for (usize i = 0; i < annotation.Arguments.size(); i++)
                    {
                        if (i > 0)
                            result += ' ';
                        result += ToSExpression(*annotation.Arguments[i]);
                    }
                    result += ')';
                }

                result += ' ';
            }

            if (modifiers.IsPrivate)  result += "private ";
            if (modifiers.IsStatic)   result += "static ";
            if (modifiers.IsVirtual)  result += "virtual ";
            if (modifiers.IsOverride) result += "override ";
            if (modifiers.IsWeak)     result += "weak ";

            return result;
        }

        std::string ParameterList(const std::vector<Parameter>& parameters)
        {
            std::string result = "(";

            for (usize i = 0; i < parameters.size(); i++)
            {
                if (i > 0)
                    result += ' ';

                result += parameters[i].Name;
                result += ':';
                result += FormatType(parameters[i].Type);

                if (parameters[i].Default)
                {
                    result += '=';
                    result += ToSExpression(*parameters[i].Default);
                }
            }

            result += ')';
            return result;
        }

        std::string PrintVar(const VarDecl& declaration)
        {
            std::string result = "(" + Prefix(declaration.Annotations, declaration.Modifiers);
            result += declaration.IsMutable ? "var " : "let ";
            result += declaration.Name;

            if (declaration.Type)
            {
                result += " :";
                result += FormatType(*declaration.Type);
            }

            if (declaration.Initializer)
            {
                result += ' ';
                result += ToSExpression(*declaration.Initializer);
            }

            result += ')';
            return result;
        }

        std::vector<std::string> MemberStrings(const MemberList& members)
        {
            std::vector<std::string> parts;

            for (const VarDecl& field : members.Fields)
                parts.push_back(PrintVar(field));

            for (const SignalDecl& declaration : members.Signals)
                parts.push_back(std::format("(signal {} {})", declaration.Name, ParameterList(declaration.Parameters)));

            for (const FnDecl& function : members.Functions)
                parts.push_back(ToSExpression(function));

            return parts;
        }

        std::string PrintType(const TypeDecl& type)
        {
            const char* word = type.Kind == TypeKind::Struct ? "struct" : type.Kind == TypeKind::Trait ? "trait" : "class";

            std::string result = std::format("({} {}", word, type.Name);

            if (type.Base)
                result += std::format(" extends {}", *type.Base);

            if (!type.Interfaces.empty())
            {
                result += " implements";
                for (const std::string_view name : type.Interfaces)
                {
                    result += ' ';
                    result += name;
                }
            }

            for (const std::string& part : MemberStrings(type.Members))
            {
                result += ' ';
                result += part;
            }

            result += ')';
            return result;
        }
    }

    std::string ToSExpression(const Stmt& stmt)
    {
        switch (stmt.Kind)
        {
            case StmtKind::Block:
            {
                std::string result = "(block";
                for (const StmtPtr& child : As<BlockStmt>(stmt).Statements)
                {
                    result += ' ';
                    result += ToSExpression(*child);
                }

                result += ')';
                return result;
            }

            case StmtKind::Var:
                return PrintVar(As<VarStmt>(stmt).Decl);

            case StmtKind::Expression:
                return std::format("(expr {})", ToSExpression(*As<ExprStmt>(stmt).Expression));

            case StmtKind::Assign:
            {
                const auto& assignment = As<AssignStmt>(stmt);
                return std::format("({} {} {})", AssignText(assignment.Op), ToSExpression(*assignment.Target), ToSExpression(*assignment.Value));
            }

            case StmtKind::If:
            {
                const auto& statement = As<IfStmt>(stmt);

                std::string result = std::format("(if {} {}", ToSExpression(*statement.Condition), ToSExpression(*statement.Then));
                if (statement.Else)
                {
                    result += ' ';
                    result += ToSExpression(*statement.Else);
                }

                result += ')';
                return result;
            }

            case StmtKind::While:
            {
                const auto& statement = As<WhileStmt>(stmt);
                return std::format("(while {} {})", ToSExpression(*statement.Condition), ToSExpression(*statement.Body));
            }

            case StmtKind::For:
            {
                const auto& statement = As<ForStmt>(stmt);
                return std::format("(for {} {} {})", statement.Variable, ToSExpression(*statement.Iterable), ToSExpression(*statement.Body));
            }

            case StmtKind::Match:
            {
                const auto& statement = As<MatchStmt>(stmt);

                std::string result = std::format("(match {}", ToSExpression(*statement.Subject));
                for (const MatchArm& arm : statement.Arms)
                {
                    result += " (arm";

                    if (arm.IsWildcard)
                        result += " _";

                    for (const ExprPtr& pattern : arm.Patterns)
                    {
                        result += ' ';
                        result += ToSExpression(*pattern);
                    }

                    result += ' ';
                    result += ToSExpression(*arm.Body);
                    result += ')';
                }

                result += ')';
                return result;
            }

            case StmtKind::Return:
            {
                const auto& statement = As<ReturnStmt>(stmt);
                if (!statement.Value)
                    return "(return)";

                return std::format("(return {})", ToSExpression(*statement.Value));
            }

            case StmtKind::Break:
                return "(break)";

            case StmtKind::Continue:
                return "(continue)";

            case StmtKind::Wait:
            {
                const auto& statement = As<WaitStmt>(stmt);
                return std::format("({} {})", statement.IsUntil ? "wait-until" : "wait", ToSExpression(*statement.Value));
            }
        }

        return "?";
    }

    std::string ToSExpression(const FnDecl& function)
    {
        std::string result = "(" + Prefix(function.Annotations, function.Modifiers);

        if (function.IsConstructor)
            result += "init";
        else
            result += std::format("fn {}", function.Name);

        result += ' ';
        result += ParameterList(function.Parameters);

        if (function.ReturnType)
        {
            result += " -> ";
            result += FormatType(*function.ReturnType);
        }

        if (function.Body)
        {
            result += ' ';
            result += ToSExpression(*function.Body);
        }

        result += ')';
        return result;
    }

    std::string ToSExpression(const ScriptFile& file)
    {
        std::vector<std::string> lines;

        if (file.Extends)
            lines.push_back(std::format("(extends {})", *file.Extends));

        for (const EnumDecl& declaration : file.Enums)
        {
            std::string line = std::format("(enum {}", declaration.Name);
            for (const std::string_view member : declaration.Members)
            {
                line += ' ';
                line += member;
            }

            line += ')';
            lines.push_back(std::move(line));
        }

        for (const TypeDecl& type : file.Types)
            lines.push_back(PrintType(type));

        for (std::string& part : MemberStrings(file.Members))
            lines.push_back(std::move(part));

        return Join(lines, "\n");
    }
}
