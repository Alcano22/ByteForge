#pragma once

#include "ByteScript/Ast.h"
#include "ByteScript/AstDecl.h"
#include "ByteScript/Diagnostics.h"
#include "ByteScript/Token.h"
#include "ByteScript/Core/Types.h"

#include <optional>
#include <string_view>
#include <vector>

namespace ByteScript
{
    class Parser
    {
    public:
        Parser(const std::vector<Token>& tokens, DiagnosticBag& diagnostics);

        [[nodiscard]] ExprPtr ParseSingleExpression();

        [[nodiscard]] ScriptFile ParseFile();

    private:
        enum class Precedence : u8
        {
            None,
            Or,
            And,
            Equality,
            Comparison,
            Coalesce,
            Range,
            BitOr,
            BitXor,
            BitAnd,
            Shift,
            Additive,
            Multiplicative,
            Cast
        };

        enum class InfixForm : u8
        {
            Binary, Range, Cast
        };

        enum class MemberContext : u8
        {
            File, Class, Struct, Trait
        };

        struct Infix
        {
            Precedence Level = Precedence::None;
            InfixForm Form = InfixForm::Binary;
            BinaryOp Op = BinaryOp::Add;
            bool Inclusive = false;
            u32 TokenCount = 1;
        };

        [[nodiscard]] const Token& Current() const { return m_Tokens[m_Current]; }
        [[nodiscard]] const Token& Peek(usize offset) const;
        [[nodiscard]] bool Check(TokenKind kind) const { return Current().Kind == kind; }
        const Token& Advance();
        bool Match(TokenKind kind);
        bool Expect(TokenKind kind);
        void SkipNewlines();
        void ReportExpected(std::string_view what);

        [[nodiscard]] bool IsShiftRight() const;
        [[nodiscard]] bool LooksLikeGenericCall() const;
        [[nodiscard]] Infix CurrentInfix() const;
        [[nodiscard]] static Infix BinaryInfix(Precedence level, BinaryOp op, u32 tokenCount = 1);

        ExprPtr ParseExpression(Precedence minimum = Precedence::None);
        ExprPtr ParseBinary(ExprPtr left, const Infix& infix);
        ExprPtr ParseRange(ExprPtr start, bool inclusive);
        ExprPtr ParseCast(ExprPtr operand);
        ExprPtr ParseUnary();
        ExprPtr ParsePostfix(ExprPtr expr);
        ExprPtr ParseMember(ExprPtr object);
        ExprPtr ParseCall(ExprPtr callee, std::vector<TypeRef> typeArguments);
        ExprPtr ParseGenericCall(ExprPtr callee);
        ExprPtr ParseIndex(ExprPtr object);
        ExprPtr ParsePrimary();
        ExprPtr ParseLiteral();
        ExprPtr ParseList();
        ExprPtr ParseLambda();
        bool ParseLambdaParameters(LambdaExpr& lambda);
        ExprPtr ParseString(const Token& token);
        ExprPtr ParseInterpolation(std::string_view text, SourceLocation origin);

        StmtPtr ParseStatement();
        StmtPtr ParseBlock();
        StmtPtr ParseBody();
        StmtPtr ParseVarStmt();
        StmtPtr ParseIf();
        StmtPtr ParseWhile();
        StmtPtr ParseFor();
        StmtPtr ParseMatch();
        bool ParseMatchArm(MatchStmt& match);
        StmtPtr ParseReturn();
        StmtPtr ParseWait();
        StmtPtr ParseExpressionOrAssignment();
        bool ExpectStatementEnd();
        void Synchronize();
        void SkipToClosingBrace();

        bool ParseMember(MemberList& members, MemberContext context, ScriptFile* file);
        bool ParseMemberBlock(MemberList& members, MemberContext context);
        std::optional<Annotation> ParseAnnotation();
        bool ParseVarDecl(VarDecl& declaration);
        bool ParseStructField(MemberList& members, std::vector<Annotation> annotations, ModifierSet modifiers);
        bool ParseFunction(MemberList& members, std::vector<Annotation> annotations, ModifierSet modifiers, MemberContext context);
        bool ParseParameters(std::vector<Parameter>& parameters);
        bool ParseSignal(MemberList& members);
        bool ParseEnum(ScriptFile& file);
        bool ParseTypeDecl(ScriptFile& file);
        bool RejectDecorations(const std::vector<Annotation>& annotations, const ModifierSet& modifiers, std::string_view what);

        [[nodiscard]] std::optional<TypeRef> ParseType();

    private:
        const std::vector<Token>& m_Tokens;
        DiagnosticBag& m_Diagnostics;
        usize m_Current = 0;
    };
}
