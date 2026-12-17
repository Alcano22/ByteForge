#include "ByteScript/Parser.h"

#include <algorithm>
#include <cassert>
#include <charconv>
#include <format>
#include <string>
#include <system_error>
#include <utility>

namespace ByteScript
{
    namespace
    {
        enum class NumberResult : u8
        {
            Ok, Invalid, OutOfRange
        };

        std::string WithoutUnderscores(const std::string_view text)
        {
            std::string result;
            result.reserve(text.size());

            for (const char c : text)
            {
                if (c != '_')
                    result.push_back(c);
            }

            return result;
        }

        NumberResult ParseInteger(const std::string_view text, u64& value)
        {
            const std::string digits = WithoutUnderscores(text);
            const char* begin = digits.data();
            const char* end = begin + digits.size();
            int base = 10;

            if (digits.size() > 2 && digits[0] == '0')
            {
                if (digits[1] == 'x' || digits[1] == 'X')
                    base = 16;
                else if (digits[1] == 'b' || digits[1] == 'B')
                    base = 2;
            }

            if (base != 10)
                begin += 2;

            const auto [pointer, error] = std::from_chars(begin, end, value, base);
            if (error == std::errc::result_out_of_range)
                return NumberResult::OutOfRange;

            if (error != std::errc() || pointer != end)
                return NumberResult::Invalid;

            return NumberResult::Ok;
        }

        bool ParseFloat(const std::string_view text, f64& value)
        {
            const std::string digits = WithoutUnderscores(text);
            const char* end = digits.data() + digits.size();

            const auto [pointer, error] = std::from_chars(digits.data(), end, value);
            return error == std::errc() && pointer == end;
        }
    }

    Parser::Parser(const std::vector<Token>& tokens, DiagnosticBag& diagnostics)
        : m_Tokens(tokens), m_Diagnostics(diagnostics)
    {
        assert(!tokens.empty() && tokens.back().Kind == TokenKind::Eof);
    }

    ExprPtr Parser::ParseSingleExpression()
    {
        SkipNewlines();

        ExprPtr expression = ParseExpression();
        if (!expression)
            return nullptr;

        SkipNewlines();
        if (!Check(TokenKind::Eof))
        {
            ReportExpected("end of expression");
            return nullptr;
        }

        return expression;
    }

    const Token& Parser::Peek(const usize offset) const
    {
        return m_Tokens[std::min(m_Current + offset, m_Tokens.size() - 1)];
    }

    const Token& Parser::Advance()
    {
        const Token& token = Current();
        if (m_Current + 1 < m_Tokens.size())
            m_Current++;

        return token;
    }

    bool Parser::Match(const TokenKind kind)
    {
        if (!Check(kind))
            return false;

        Advance();
        return true;
    }

    bool Parser::Expect(const TokenKind kind)
    {
        if (Match(kind))
            return true;

        ReportExpected(TokenKindName(kind));
        return false;
    }

    void Parser::SkipNewlines()
    {
        while (Check(TokenKind::Newline))
            Advance();
    }

    void Parser::ReportExpected(const std::string_view what)
    {
        const Token& token = Current();
        m_Diagnostics.Error(token.Location,
                            std::max<u32>(token.Length, 1),
                            std::format("Expected {} but found {}", what, TokenKindName(token.Kind)));
    }

    bool Parser::IsShiftRight() const
    {
        return Check(TokenKind::Greater) &&
               Peek(1).Kind == TokenKind::Greater &&
               Peek(1).Location.Offset == Current().Location.Offset + 1;
    }

    bool Parser::LooksLikeGenericCall() const
    {
        u32 depth = 0;

        for (usize i = 0;; i++)
        {
            switch (Peek(i).Kind)
            {
                case TokenKind::Less:
                    depth++;
                    break;

                case TokenKind::Greater:
                    depth--;
                    if (depth == 0)
                        return Peek(i + 1).Kind == TokenKind::LeftParen;
                    break;

                case TokenKind::Identifier:
                case TokenKind::Comma:
                case TokenKind::Question:
                    break;

                default:
                    return false;
            }
        }
    }

    Parser::Infix Parser::BinaryInfix(const Precedence level, const BinaryOp op, const u32 tokenCount)
    {
        return {
            .Level      = level,
            .Form       = InfixForm::Binary,
            .Op         = op,
            .TokenCount = tokenCount
        };
    }

    Parser::Infix Parser::CurrentInfix() const
    {
        switch (Current().Kind)
        {
            case TokenKind::Star:             return BinaryInfix(Precedence::Multiplicative, BinaryOp::Multiply);
            case TokenKind::Slash:            return BinaryInfix(Precedence::Multiplicative, BinaryOp::Divide);
            case TokenKind::Percent:          return BinaryInfix(Precedence::Multiplicative, BinaryOp::Remainder);
            case TokenKind::Plus:             return BinaryInfix(Precedence::Additive,       BinaryOp::Add);
            case TokenKind::Minus:            return BinaryInfix(Precedence::Additive,       BinaryOp::Subtract);
            case TokenKind::LessLess:         return BinaryInfix(Precedence::Shift,          BinaryOp::ShiftLeft);
            case TokenKind::Amp:              return BinaryInfix(Precedence::BitAnd,         BinaryOp::BitAnd);
            case TokenKind::Caret:            return BinaryInfix(Precedence::BitXor,         BinaryOp::BitXor);
            case TokenKind::Pipe:             return BinaryInfix(Precedence::BitOr,          BinaryOp::BitOr);
            case TokenKind::QuestionQuestion: return BinaryInfix(Precedence::Coalesce,       BinaryOp::Coalesce);
            case TokenKind::Less:             return BinaryInfix(Precedence::Comparison,     BinaryOp::Less);
            case TokenKind::LessEqual:        return BinaryInfix(Precedence::Comparison,     BinaryOp::LessEqual);
            case TokenKind::GreaterEqual:     return BinaryInfix(Precedence::Comparison,     BinaryOp::GreaterEqual);
            case TokenKind::EqualEqual:       return BinaryInfix(Precedence::Equality,       BinaryOp::Equal);
            case TokenKind::BangEqual:        return BinaryInfix(Precedence::Equality,       BinaryOp::NotEqual);
            case TokenKind::AmpAmp:           return BinaryInfix(Precedence::And,            BinaryOp::And);
            case TokenKind::PipePipe:         return BinaryInfix(Precedence::Or,             BinaryOp::Or);

            case TokenKind::Greater:
                if (IsShiftRight())
                    return BinaryInfix(Precedence::Shift, BinaryOp::ShiftRight, 2);
                return BinaryInfix(Precedence::Comparison, BinaryOp::Greater);

            case TokenKind::DotDot:
            case TokenKind::DotDotEqual:
            {
                Infix infix;
                infix.Level = Precedence::Range;
                infix.Form = InfixForm::Range;
                infix.Inclusive = Current().Kind == TokenKind::DotDotEqual;
                return infix;
            }

            case TokenKind::As:
            {
                Infix infix;
                infix.Level = Precedence::Cast;
                infix.Form = InfixForm::Cast;
                return infix;
            }

            default:
                return {};
        }
    }

    ExprPtr Parser::ParseExpression(const Precedence minimum)
    {
        ExprPtr left = ParseUnary();

        while (left)
        {
            const Infix infix = CurrentInfix();
            if (infix.Level == Precedence::None || infix.Level <= minimum) break;

            for (u32 i = 0; i < infix.TokenCount; i++)
                Advance();

            switch (infix.Form)
            {
                case InfixForm::Binary: left = ParseBinary(std::move(left), infix);          break;
                case InfixForm::Range:  left = ParseRange(std::move(left), infix.Inclusive); break;
                case InfixForm::Cast:   left = ParseCast(std::move(left));                   break;
            }

            const bool nonAssociative = infix.Level == Precedence::Comparison || infix.Level == Precedence::Range;
            if (left && nonAssociative && CurrentInfix().Level == infix.Level)
            {
                const char* message = infix.Level == Precedence::Range
                                    ? "Ranges cannot be chained"
                                    : "Comparison operators cannot be chained, combine them with &&";

                m_Diagnostics.Error(Current().Location, std::max<u32>(Current().Length, 1), message);
                return nullptr;
            }
        }

        return left;
    }

    ExprPtr Parser::ParseBinary(ExprPtr left, const Infix& infix)
    {
        const Precedence minimum = infix.Op == BinaryOp::Coalesce
                                 ? static_cast<Precedence>(static_cast<u8>(infix.Level) - 1)
                                 : infix.Level;

        ExprPtr right = ParseExpression(minimum);
        if (!right)
            return nullptr;

        auto binary = std::make_unique<BinaryExpr>(left->Location);
        binary->Op = infix.Op;
        binary->Left = std::move(left);
        binary->Right = std::move(right);
        return binary;
    }

    ExprPtr Parser::ParseRange(ExprPtr start, const bool inclusive)
    {
        ExprPtr end = ParseExpression(Precedence::Range);
        if (!end)
            return nullptr;

        auto range = std::make_unique<RangeExpr>(start->Location);
        range->IsInclusive = inclusive;
        range->Start = std::move(start);
        range->End = std::move(end);
        return range;
    }

    ExprPtr Parser::ParseCast(ExprPtr operand)
    {
        std::optional<TypeRef> type = ParseType();
        if (!type)
            return nullptr;

        auto cast = std::make_unique<CastExpr>(operand->Location);
        cast->Type = std::move(*type);
        cast->Operand = std::move(operand);
        return cast;
    }

    ExprPtr Parser::ParseUnary()
    {
        UnaryOp op = UnaryOp::Negate;

        switch (Current().Kind)
        {
            case TokenKind::Minus: op = UnaryOp::Negate; break;
            case TokenKind::Bang:  op = UnaryOp::Not;    break;
            case TokenKind::Tilde: op = UnaryOp::BitNot; break;
            default:
                return ParsePostfix(ParsePrimary());
        }

        const SourceLocation location = Current().Location;
        Advance();

        ExprPtr operand = ParseUnary();
        if (!operand)
            return nullptr;

        auto unary = std::make_unique<UnaryExpr>(location);
        unary->Op = op;
        unary->Operand = std::move(operand);
        return unary;
    }

    ExprPtr Parser::ParsePostfix(ExprPtr expr)
    {
        while (expr)
        {
            const TokenKind kind = Current().Kind;

            if (kind == TokenKind::Dot || kind == TokenKind::QuestionDot)
                expr = ParseMember(std::move(expr));
            else if (kind == TokenKind::LeftParen)
                expr = ParseCall(std::move(expr), {});
            else if (kind == TokenKind::LeftBracket)
                expr = ParseIndex(std::move(expr));
            else if (kind == TokenKind::Less && LooksLikeGenericCall())
                expr = ParseGenericCall(std::move(expr));
            else
                break;
        }

        return expr;
    }

    ExprPtr Parser::ParseMember(ExprPtr object)
    {
        const bool optional = Current().Kind == TokenKind::QuestionDot;
        Advance();

        if (!Check(TokenKind::Identifier))
        {
            ReportExpected("member name");
            return nullptr;
        }

        auto member = std::make_unique<MemberExpr>(object->Location);
        member->IsOptional = optional;
        member->Name = Advance().Text;
        member->Object = std::move(object);
        return member;
    }

    ExprPtr Parser::ParseCall(ExprPtr callee, std::vector<TypeRef> typeArguments)
    {
        auto call = std::make_unique<CallExpr>(callee->Location);
        call->TypeArguments = std::move(typeArguments);
        Advance();

        while (!Check(TokenKind::RightParen) && !Check(TokenKind::Eof))
        {
            Argument argument;

            if (Check(TokenKind::Identifier) && Peek(1).Kind == TokenKind::Colon)
            {
                argument.Name = Advance().Text;
                Advance();
            }

            argument.Value = ParseExpression();
            if (!argument.Value)
                return nullptr;

            call->Arguments.push_back(std::move(argument));

            if (!Match(TokenKind::Comma)) break;
        }

        if (!Expect(TokenKind::RightParen))
            return nullptr;

        call->Callee = std::move(callee);
        return call;
    }

    ExprPtr Parser::ParseGenericCall(ExprPtr callee)
    {
        Advance();

        std::vector<TypeRef> typeArguments;
        do
        {
            std::optional<TypeRef> type = ParseType();
            if (!type)
                return nullptr;

            typeArguments.push_back(std::move(*type));
        }
        while (Match(TokenKind::Comma));

        if (!Expect(TokenKind::Greater))
            return nullptr;

        return ParseCall(std::move(callee), std::move(typeArguments));
    }

    ExprPtr Parser::ParseIndex(ExprPtr object)
    {
        auto index = std::make_unique<IndexExpr>(object->Location);
        Advance();

        index->Index = ParseExpression();
        if (!index->Index || !Expect(TokenKind::RightBracket))
            return nullptr;

        index->Object = std::move(object);
        return index;
    }

    ExprPtr Parser::ParsePrimary()
    {
        const Token& token = Current();

        switch (token.Kind)
        {
            case TokenKind::Integer:
            case TokenKind::Float:
            case TokenKind::String:
            case TokenKind::True:
            case TokenKind::False:
            case TokenKind::Null:
                return ParseLiteral();

            case TokenKind::Identifier:
            {
                auto identifier = std::make_unique<IdentifierExpr>(token.Location);
                identifier->Name = Advance().Text;
                return identifier;
            }

            case TokenKind::This:
            {
                auto self = std::make_unique<ThisExpr>(token.Location);
                Advance();
                return self;
            }

            case TokenKind::LeftParen:
            {
                Advance();

                ExprPtr inner = ParseExpression();
                if (!inner || !Expect(TokenKind::RightParen))
                    return nullptr;

                return inner;
            }

            case TokenKind::LeftBracket:
                return ParseList();

            case TokenKind::Pipe:
            case TokenKind::PipePipe:
                return ParseLambda();

            default:
                ReportExpected("expression");
                return nullptr;
        }
    }

    ExprPtr Parser::ParseLiteral()
    {
        const Token& token = Advance();

        auto literal = std::make_unique<LiteralExpr>(token.Location);
        literal->Text = token.Text;

        switch (token.Kind)
        {
            case TokenKind::Integer:
            {
                literal->Type = LiteralKind::Integer;

                const NumberResult result = ParseInteger(token.Text, literal->IntegerValue);
                if (result != NumberResult::Ok)
                {
                    m_Diagnostics.Error(token.Location, token.Length,
                                        result == NumberResult::OutOfRange ? "Integer literal is too large"
                                                                           : "Invalid integer literal");
                    return nullptr;
                }
                break;
            }

            case TokenKind::Float:
                literal->Type = LiteralKind::Float;

                if (!ParseFloat(token.Text, literal->FloatValue))
                {
                    m_Diagnostics.Error(token.Location, token.Length, "Invalid float literal");
                    return nullptr;
                }
                break;

            case TokenKind::String:
                literal->Type = LiteralKind::String;
                break;

            case TokenKind::True:
            case TokenKind::False:
                literal->Type = LiteralKind::Bool;
                literal->BoolValue = token.Kind == TokenKind::True;
                break;

            default:
                literal->Type = LiteralKind::Null;
                break;
        }

        return literal;
    }

    ExprPtr Parser::ParseList()
    {
        auto list = std::make_unique<ListExpr>(Current().Location);
        Advance();

        while (!Check(TokenKind::RightBracket) && !Check(TokenKind::Eof))
        {
            ExprPtr element = ParseExpression();
            if (!element)
                return nullptr;

            list->Elements.push_back(std::move(element));

            if (!Match(TokenKind::Comma)) break;
        }

        if (!Expect(TokenKind::RightBracket))
            return nullptr;

        return list;
    }

    ExprPtr Parser::ParseLambda()
    {
        auto lambda = std::make_unique<LambdaExpr>(Current().Location);

        if (Check(TokenKind::PipePipe))
            Advance();
        else
        {
            Advance();
            if (!ParseLambdaParameters(*lambda))
                return nullptr;
        }

        lambda->Body = ParseExpression();
        if (!lambda->Body)
            return nullptr;

        return lambda;
    }

    bool Parser::ParseLambdaParameters(LambdaExpr& lambda)
    {
        while (!Check(TokenKind::Pipe) && !Check(TokenKind::Eof))
        {
            if (!Check(TokenKind::Identifier))
            {
                ReportExpected("parameter name");
                return false;
            }

            LambdaParam parameter;
            parameter.Name = Advance().Text;

            if (Match(TokenKind::Colon))
            {
                std::optional<TypeRef> type = ParseType();
                if (!type)
                    return false;

                parameter.Type = std::move(*type);
            }

            lambda.Parameters.push_back(std::move(parameter));

            if (!Match(TokenKind::Comma)) break;
        }

        return Expect(TokenKind::Pipe);
    }

    std::optional<TypeRef> Parser::ParseType()
    {
        if (!Check(TokenKind::Identifier))
        {
            ReportExpected("type name");
            return std::nullopt;
        }

        TypeRef type;
        type.Location = Current().Location;
        type.Name = Advance().Text;

        if (Match(TokenKind::Less))
        {
            do
            {
                std::optional<TypeRef> argument = ParseType();
                if (!argument)
                    return std::nullopt;

                type.Arguments.push_back(std::move(*argument));
            }
            while (Match(TokenKind::Comma));

            if (!Expect(TokenKind::Greater))
                return std::nullopt;
        }

        type.IsOptional = Match(TokenKind::Question);
        return type;
    }
}
