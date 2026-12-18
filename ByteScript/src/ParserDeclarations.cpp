#include "ByteScript/Parser.h"

#include <algorithm>
#include <format>
#include <utility>

namespace ByteScript
{
    ScriptFile Parser::ParseFile()
    {
        ScriptFile file;
        SkipNewlines();

        if (Match(TokenKind::Extends))
        {
            if (Check(TokenKind::Identifier))
            {
                file.Extends = Advance().Text;
                if (!ExpectStatementEnd())
                    Synchronize();
            } else
            {
                ReportExpected("base script name");
                Synchronize();
            }
        }

        for (;;)
        {
            SkipNewlines();
            if (Check(TokenKind::Eof)) break;

            const usize before = m_Current;
            if (ParseMember(file.Members, MemberContext::File, &file)) continue;

            Synchronize();
            if (m_Current == before)
                Advance();
        }

        return file;
    }

    bool Parser::ParseMember(MemberList& members, const MemberContext context, ScriptFile* file)
    {
        std::vector<Annotation> annotations;
        while (Check(TokenKind::At))
        {
            std::optional<Annotation> annotation = ParseAnnotation();
            if (!annotation)
                return false;

            annotations.push_back(std::move(*annotation));
            SkipNewlines();
        }

        ModifierSet modifiers;
        for (;;)
        {
            if (Match(TokenKind::Private))       modifiers.IsPrivate = true;
            else if (Match(TokenKind::Static))   modifiers.IsStatic = true;
            else if (Match(TokenKind::Virtual))  modifiers.IsVirtual = true;
            else if (Match(TokenKind::Override)) modifiers.IsOverride = true;
            else if (Match(TokenKind::Weak))     modifiers.IsWeak = true;
            else break;
        }

        if (context == MemberContext::Struct && Check(TokenKind::Identifier) && Peek(1).Kind == TokenKind::Colon)
            return ParseStructField(members, std::move(annotations), modifiers);

        switch (Current().Kind)
        {
            case TokenKind::Let:
            case TokenKind::Var:
            {
                VarDecl field;
                field.Annotations = std::move(annotations);
                field.Modifiers = modifiers;

                if (!ParseVarDecl(field) || !ExpectStatementEnd())
                    return false;

                members.Fields.push_back(std::move(field));
                return true;
            }

            case TokenKind::Fn:
            case TokenKind::Init:
                return ParseFunction(members, std::move(annotations), modifiers, context);

            case TokenKind::Signal:
                if (RejectDecorations(annotations, modifiers, "signals"))
                    return false;

                return ParseSignal(members);

            case TokenKind::Enum:
            case TokenKind::Class:
            case TokenKind::Struct:
            case TokenKind::Trait:
                if (file == nullptr)
                {
                    m_Diagnostics.Error(Current().Location, Current().Length, "Types cannot be declared inside other types");
                    return false;
                }

                if (RejectDecorations(annotations, modifiers, "types"))
                    return false;

                return Check(TokenKind::Enum) ? ParseEnum(*file) : ParseTypeDecl(*file);

            default:
                ReportExpected("a declaration");
                return false;
        }
    }

    bool Parser::ParseMemberBlock(MemberList& members, const MemberContext context)
    {
        if (!Expect(TokenKind::LeftBrace))
            return false;

        for (;;)
        {
            SkipNewlines();
            if (Check(TokenKind::RightBrace) || Check(TokenKind::Eof)) break;

            const usize before = m_Current;
            if (ParseMember(members, context, nullptr)) continue;

            Synchronize();
            if (m_Current == before)
                Advance();
        }

        return Expect(TokenKind::RightBrace);
    }

    bool Parser::RejectDecorations(const std::vector<Annotation>& annotations,
                                   const ModifierSet& modifiers, const std::string_view what)
    {
        if (annotations.empty() && !modifiers.Any())
            return false;

        m_Diagnostics.Error(Current().Location, Current().Length,
                            std::format("Annotations and modifiers are not allowed on {}", what));
        return true;
    }

    std::optional<Annotation> Parser::ParseAnnotation()
    {
        Annotation annotation;
        annotation.Location = Advance().Location;

        if (!Check(TokenKind::Identifier))
        {
            ReportExpected("annotation name");
            return std::nullopt;
        }

        annotation.Name = Advance().Text;

        if (Match(TokenKind::LeftParen))
        {
            while (!Check(TokenKind::RightParen) && !Check(TokenKind::Eof))
            {
                ExprPtr argument = ParseExpression();
                if (!argument)
                    return std::nullopt;

                annotation.Arguments.push_back(std::move(argument));

                if (!Match(TokenKind::Comma)) break;
            }

            if (!Expect(TokenKind::RightParen))
                return std::nullopt;
        }

        return annotation;
    }

    bool Parser::ParseVarDecl(VarDecl& declaration)
    {
        declaration.Location = Current().Location;
        declaration.IsMutable = Current().Kind == TokenKind::Var;
        Advance();

        if (!Check(TokenKind::Identifier))
        {
            ReportExpected("variable name");
            return false;
        }

        const Token& nameToken = Advance();
        declaration.Name = nameToken.Text;

        if (Match(TokenKind::Colon))
        {
            std::optional<TypeRef> type = ParseType();
            if (!type)
                return false;

            declaration.Type = std::move(*type);
        }

        if (Match(TokenKind::Assign))
        {
            declaration.Initializer = ParseExpression();
            if (!declaration.Initializer)
                return false;
        }

        if (!declaration.Type && !declaration.Initializer)
        {
            m_Diagnostics.Error(nameToken.Location, nameToken.Length,
                                std::format("Variable '{}' needs a type or an initial value", declaration.Name));
            return false;
        }

        if (!declaration.IsMutable && !declaration.Initializer)
        {
            m_Diagnostics.Error(nameToken.Location, nameToken.Length,
                                std::format("'let' variable '{}' needs an initial value", declaration.Name));
            return false;
        }

        return true;
    }

    bool Parser::ParseStructField(MemberList& members, std::vector<Annotation> annotations, const ModifierSet modifiers)
    {
        VarDecl field;
        field.Location = Current().Location;
        field.Annotations = std::move(annotations);
        field.Modifiers = modifiers;
        field.Name = Advance().Text;
        Advance(); // ':'

        std::optional<TypeRef> type = ParseType();
        if (!type)
            return false;

        field.Type = std::move(*type);

        if (Match(TokenKind::Assign))
        {
            field.Initializer = ParseExpression();
            if (!field.Initializer)
                return false;
        }

        if (!ExpectStatementEnd())
            return false;

        members.Fields.push_back(std::move(field));
        return true;
    }

    bool Parser::ParseFunction(MemberList& members, std::vector<Annotation> annotations,
                               const ModifierSet modifiers, const MemberContext context)
    {
        FnDecl function;
        function.Location = Current().Location;
        function.Annotations = std::move(annotations);
        function.Modifiers = modifiers;
        function.IsConstructor = Check(TokenKind::Init);

        if (function.IsConstructor)
        {
            if (context != MemberContext::Class && context != MemberContext::Struct)
            {
                m_Diagnostics.Error(Current().Location, Current().Length,
                                    "'init' is only allowed inside a class or struct");
                return false;
            }

            function.Name = Advance().Text;
        } else
        {
            Advance();

            if (!Check(TokenKind::Identifier))
            {
                ReportExpected("function name");
                return false;
            }

            function.Name = Advance().Text;
        }

        if (!ParseParameters(function.Parameters))
            return false;

        if (Match(TokenKind::Arrow))
        {
            std::optional<TypeRef> type = ParseType();
            if (!type)
                return false;

            function.ReturnType = std::move(*type);
        }

        if (Check(TokenKind::LeftBrace))
        {
            function.Body = ParseBlock();
            if (!function.Body)
                return false;
        } else if (Match(TokenKind::FatArrow))
        {
            if (function.ReturnType)
            {
                ExprPtr value = ParseExpression();
                if (!value || !ExpectStatementEnd())
                    return false;

                const SourceLocation location = value->Location;

                auto returnStatement = std::make_unique<ReturnStmt>(location);
                returnStatement->Value = std::move(value);

                auto block = std::make_unique<BlockStmt>(location);
                block->Statements.push_back(std::move(returnStatement));
                function.Body = std::move(block);
            } else
            {
                function.Body = ParseStatement();
                if (!function.Body)
                    return false;
            }
        } else if (!ExpectStatementEnd())
            return false;

        members.Functions.push_back(std::move(function));
        return true;
    }

    bool Parser::ParseParameters(std::vector<Parameter>& parameters)
    {
        if (!Expect(TokenKind::LeftParen))
            return false;

        while (!Check(TokenKind::RightParen) && !Check(TokenKind::Eof))
        {
            Parameter parameter;
            parameter.Location = Current().Location;

            if (!Check(TokenKind::Identifier))
            {
                ReportExpected("parameter name");
                return false;
            }

            parameter.Name = Advance().Text;

            if (!Expect(TokenKind::Colon))
                return false;

            std::optional<TypeRef> type = ParseType();
            if (!type)
                return false;

            parameter.Type = std::move(*type);

            if (Match(TokenKind::Assign))
            {
                parameter.Default = ParseExpression();
                if (!parameter.Default)
                    return false;
            }

            parameters.push_back(std::move(parameter));

            if (!Match(TokenKind::Comma)) break;
        }

        return Expect(TokenKind::RightParen);
    }

    bool Parser::ParseSignal(MemberList& members)
    {
        SignalDecl declaration;
        declaration.Location = Advance().Location;

        if (!Check(TokenKind::Identifier))
        {
            ReportExpected("signal name");
            return false;
        }

        declaration.Name = Advance().Text;

        if (Check(TokenKind::LeftParen) && !ParseParameters(declaration.Parameters))
            return false;

        if (!ExpectStatementEnd())
            return false;

        members.Signals.push_back(std::move(declaration));
        return true;
    }

    bool Parser::ParseEnum(ScriptFile& file)
    {
        EnumDecl declaration;
        declaration.Location = Advance().Location;

        if (!Check(TokenKind::Identifier))
        {
            ReportExpected("enum name");
            return false;
        }

        declaration.Name = Advance().Text;

        if (!Expect(TokenKind::LeftBrace))
            return false;

        for (;;)
        {
            SkipNewlines();
            if (Check(TokenKind::RightBrace) || Check(TokenKind::Eof)) break;

            if (!Check(TokenKind::Identifier))
            {
                ReportExpected("enum member name");
                SkipToClosingBrace();
                return false;
            }

            declaration.Members.push_back(Advance().Text);

            if (!Match(TokenKind::Comma) && !Check(TokenKind::Newline) && !Check(TokenKind::RightBrace))
            {
                ReportExpected("',' or end of line");
                SkipToClosingBrace();
                return false;
            }
        }

        if (!Expect(TokenKind::RightBrace))
            return false;

        file.Enums.push_back(std::move(declaration));
        return true;
    }

    bool Parser::ParseTypeDecl(ScriptFile& file)
    {
        TypeDecl type;
        type.Location = Current().Location;

        MemberContext context = MemberContext::Class;
        switch (Advance().Kind)
        {
            case TokenKind::Struct:
                type.Kind = TypeKind::Struct;
                context = MemberContext::Struct;
                break;

            case TokenKind::Trait:
                type.Kind = TypeKind::Trait;
                context = MemberContext::Trait;
                break;

            default:
                type.Kind = TypeKind::Class;
                break;
        }

        if (!Check(TokenKind::Identifier))
        {
            ReportExpected("type name");
            return false;
        }

        type.Name = Advance().Text;

        if (Match(TokenKind::Extends))
        {
            if (!Check(TokenKind::Identifier))
            {
                ReportExpected("base type name");
                return false;
            }

            type.Base = Advance().Text;
        }

        if (Match(TokenKind::Implements))
        {
            do
            {
                if (!Check(TokenKind::Identifier))
                {
                    ReportExpected("trait name");
                    return false;
                }

                type.Interfaces.push_back(Advance().Text);
            }
            while (Match(TokenKind::Comma));
        }

        if (!ParseMemberBlock(type.Members, context))
            return false;

        file.Types.push_back(std::move(type));
        return true;
    }
}
