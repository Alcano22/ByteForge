#include "ByteScript/Parser.h"

#include <format>
#include <utility>

namespace ByteScript
{
    namespace
    {
        bool ToAssignOp(const TokenKind kind, AssignOp& op)
        {
            switch (kind)
            {
                case TokenKind::Assign:        op = AssignOp::Assign;    return true;
                case TokenKind::PlusAssign:    op = AssignOp::Add;       return true;
                case TokenKind::MinusAssign:   op = AssignOp::Subtract;  return true;
                case TokenKind::StarAssign:    op = AssignOp::Multiply;  return true;
                case TokenKind::SlashAssign:   op = AssignOp::Divide;    return true;
                case TokenKind::PercentAssign: op = AssignOp::Remainder; return true;
                default:                       return false;
            }
        }

        bool IsAssignable(const Expr& expr)
        {
            return expr.Kind == ExprKind::Identifier || expr.Kind == ExprKind::Member || expr.Kind == ExprKind::Index;
        }
    }

    bool Parser::ExpectStatementEnd()
    {
        if (Match(TokenKind::Newline))
            return true;

        if (Check(TokenKind::RightBrace) || Check(TokenKind::Eof) || Check(TokenKind::Else))
            return true;

        ReportExpected("end of line");
        return false;
    }

    void Parser::Synchronize()
    {
        u32 depth = 0;

        while (!Check(TokenKind::Eof))
        {
            const TokenKind kind = Current().Kind;

            if (kind == TokenKind::LeftBrace)
                depth++;
            else if (kind == TokenKind::RightBrace)
            {
                if (depth == 0)
                    return;

                depth--;
            }
            else if (kind == TokenKind::Newline && depth == 0)
            {
                Advance();
                return;
            }

            Advance();
        }
    }

    void Parser::SkipToClosingBrace()
    {
        u32 depth = 0;

        while (!Check(TokenKind::Eof))
        {
            if (Check(TokenKind::LeftBrace))
                depth++;
            else if (Check(TokenKind::RightBrace))
            {
                if (depth == 0)
                {
                    Advance();
                    return;
                }

                depth--;
            }

            Advance();
        }
    }

    StmtPtr Parser::ParseStatement()
    {
        switch (Current().Kind)
        {
            case TokenKind::LeftBrace: return ParseBlock();
            case TokenKind::Let:
            case TokenKind::Var:       return ParseVarStmt();
            case TokenKind::If:        return ParseIf();
            case TokenKind::While:     return ParseWhile();
            case TokenKind::For:       return ParseFor();
            case TokenKind::Match:     return ParseMatch();
            case TokenKind::Return:    return ParseReturn();
            case TokenKind::Wait:      return ParseWait();

            case TokenKind::Break:
            {
                auto statement = std::make_unique<BreakStmt>(Advance().Location);
                if (!ExpectStatementEnd())
                    return nullptr;

                return statement;
            }

            case TokenKind::Continue:
            {
                auto statement = std::make_unique<ContinueStmt>(Advance().Location);
                if (!ExpectStatementEnd())
                    return nullptr;

                return statement;
            }

            default:
                return ParseExpressionOrAssignment();
        }
    }

    StmtPtr Parser::ParseBlock()
    {
        auto block = std::make_unique<BlockStmt>(Current().Location);
        if (!Expect(TokenKind::LeftBrace))
            return nullptr;

        for (;;)
        {
            SkipNewlines();
            if (Check(TokenKind::RightBrace) || Check(TokenKind::Eof)) break;

            const usize before = m_Current;
            StmtPtr statement = ParseStatement();

            if (statement)
            {
                block->Statements.push_back(std::move(statement));
                continue;
            }

            Synchronize();
            if (m_Current == before)
                Advance();
        }

        if (!Expect(TokenKind::RightBrace))
            return nullptr;

        return block;
    }

    StmtPtr Parser::ParseBody()
    {
        if (Check(TokenKind::LeftBrace))
            return ParseBlock();

        if (Match(TokenKind::FatArrow))
            return ParseStatement();

        ReportExpected("'{' or '=>'");
        return nullptr;
    }

    StmtPtr Parser::ParseVarStmt()
    {
        auto statement = std::make_unique<VarStmt>(Current().Location);
        if (!ParseVarDecl(statement->Decl))
            return nullptr;

        if (!statement->Decl.IsMutable && !statement->Decl.Initializer)
        {
            m_Diagnostics.Error(statement->Decl.Location, 3,
                                std::format("'let' variable '{}' needs an initial value", statement->Decl.Name));
            return nullptr;
        }

        if (!ExpectStatementEnd())
            return nullptr;

        return statement;
    }

    StmtPtr Parser::ParseIf()
    {
        auto statement = std::make_unique<IfStmt>(Advance().Location);

        statement->Condition = ParseExpression();
        if (!statement->Condition)
            return nullptr;

        statement->Then = ParseBody();
        if (!statement->Then)
            return nullptr;

        if (Match(TokenKind::Else))
        {
            statement->Else = Check(TokenKind::If) ? ParseIf() : ParseBody();
            if (!statement->Else)
                return nullptr;
        }

        return statement;
    }

    StmtPtr Parser::ParseWhile()
    {
        auto statement = std::make_unique<WhileStmt>(Advance().Location);

        statement->Condition = ParseExpression();
        if (!statement->Condition)
            return nullptr;

        statement->Body = ParseBody();
        if (!statement->Body)
            return nullptr;

        return statement;
    }

    StmtPtr Parser::ParseFor()
    {
        auto statement = std::make_unique<ForStmt>(Advance().Location);

        if (!Check(TokenKind::Identifier))
        {
            ReportExpected("loop variable name");
            return nullptr;
        }

        statement->Variable = Advance().Text;

        if (!Expect(TokenKind::In))
            return nullptr;

        statement->Iterable = ParseExpression();
        if (!statement->Iterable)
            return nullptr;

        statement->Body = ParseBody();
        if (!statement->Body)
            return nullptr;

        return statement;
    }

    StmtPtr Parser::ParseMatch()
    {
        auto statement = std::make_unique<MatchStmt>(Advance().Location);

        statement->Subject = ParseExpression();
        if (!statement->Subject || !Expect(TokenKind::LeftBrace))
            return nullptr;

        for (;;)
        {
            SkipNewlines();
            if (Check(TokenKind::RightBrace) || Check(TokenKind::Eof)) break;

            const usize before = m_Current;
            if (ParseMatchArm(*statement)) continue;

            Synchronize();
            if (m_Current == before)
                Advance();
        }

        if (!Expect(TokenKind::RightBrace))
            return nullptr;

        return statement;
    }

    bool Parser::ParseMatchArm(MatchStmt& match)
    {
        MatchArm arm;
        arm.Location = Current().Location;

        if (Check(TokenKind::Identifier) && Current().Text == "_" && Peek(1).Kind == TokenKind::FatArrow)
        {
            Advance();
            arm.IsWildcard = true;
        } else
        {
            do
            {
                ExprPtr pattern = ParseExpression();
                if (!pattern)
                    return false;

                arm.Patterns.push_back(std::move(pattern));
            }
            while (Match(TokenKind::Comma));
        }

        if (!Expect(TokenKind::FatArrow))
            return false;

        arm.Body = ParseStatement();
        if (!arm.Body)
            return false;

        match.Arms.push_back(std::move(arm));
        return true;
    }

    StmtPtr Parser::ParseReturn()
    {
        auto statement = std::make_unique<ReturnStmt>(Advance().Location);

        const bool hasValue = !Check(TokenKind::Newline) && !Check(TokenKind::RightBrace) &&
                              !Check(TokenKind::Eof) && !Check(TokenKind::Else);
        if (hasValue)
        {
            statement->Value = ParseExpression();
            if (!statement->Value)
                return nullptr;
        }

        if (!ExpectStatementEnd())
            return nullptr;

        return statement;
    }

    StmtPtr Parser::ParseWait()
    {
        auto statement = std::make_unique<WaitStmt>(Advance().Location);
        statement->IsUntil = Match(TokenKind::Until);

        statement->Value = ParseExpression();
        if (!statement->Value || !ExpectStatementEnd())
            return nullptr;

        return statement;
    }

    StmtPtr Parser::ParseExpressionOrAssignment()
    {
        ExprPtr expression = ParseExpression();
        if (!expression)
            return nullptr;

        AssignOp op = AssignOp::Assign;
        if (ToAssignOp(Current().Kind, op))
        {
            if (!IsAssignable(*expression))
            {
                m_Diagnostics.Error(expression->Location, 1, "Invalid assignment target");
                return nullptr;
            }

            Advance();

            auto assignment = std::make_unique<AssignStmt>(expression->Location);
            assignment->Op = op;
            assignment->Value = ParseExpression();
            if (!assignment->Value || !ExpectStatementEnd())
                return nullptr;

            assignment->Target = std::move(expression);
            return assignment;
        }

        auto statement = std::make_unique<ExprStmt>(expression->Location);
        statement->Expression = std::move(expression);
        if (!ExpectStatementEnd())
            return nullptr;

        return statement;
    }
}
