#pragma once

#include "ByteScript/SourceLocation.h"
#include "ByteScript/Core/Types.h"

#include <string_view>

namespace ByteScript
{
    enum class TokenKind : u8
    {
        Eof,
        Newline,

        Identifier,
        Integer,
        Float,
        String,

        Let, Var, Fn, If, Else, While, For, In, Match, Return, Break, Continue,
        True, False, Null, This, As,
        Extends, Class, Struct, Enum, Trait, Implements, Virtual, Override, Static, Private, Weak,
        Signal, Init, Wait, Until,

        LeftParen, RightParen, LeftBrace, RightBrace, LeftBracket, RightBracket,
        Comma, Dot, DotDot, DotDotEqual, Colon, Arrow, FatArrow, At,
        Question, QuestionDot, QuestionQuestion,

        Plus, Minus, Star, Slash, Percent,
        Assign, PlusAssign, MinusAssign, StarAssign, SlashAssign, PercentAssign,
        EqualEqual, BangEqual, Less, LessEqual, Greater, GreaterEqual,
        AmpAmp, PipePipe, Bang, Amp, Pipe, Caret, Tilde, LessLess
    };

    struct Token
    {
        TokenKind Kind = TokenKind::Eof;
        SourceLocation Location;
        u32 Length = 0;
        std::string_view Text;
    };

    [[nodiscard]] std::string_view TokenKindName(TokenKind kind);

    [[nodiscard]] TokenKind LookupKeyword(std::string_view text);
}