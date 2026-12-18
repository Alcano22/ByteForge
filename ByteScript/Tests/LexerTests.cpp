#include "ByteScript/Lexer.h"

#include <catch2/catch_test_macros.hpp>

#include <vector>

using namespace ByteScript;

namespace
{
    std::vector<Token> Lex(const std::string_view source, DiagnosticBag& diagnostics)
    {
        Lexer lexer(source, diagnostics);
        return lexer.Tokenize();
    }

    std::vector<TokenKind> Kinds(const std::string_view source)
    {
        DiagnosticBag diagnostics;
        const std::vector<Token> tokens = Lex(source, diagnostics);
        REQUIRE_FALSE(diagnostics.HasErrors());

        std::vector<TokenKind> kinds;
        for (const Token& token : tokens)
            kinds.push_back(token.Kind);
        return kinds;
    }
}

TEST_CASE("Lexer recognizes keywords and identifiers", "[Lexer]")
{
    using enum TokenKind;

    const std::vector<TokenKind> statement = { Let, Identifier, Assign, Integer, Newline, Eof };
    REQUIRE(Kinds("let x = 5\n") == statement);

    const std::vector<TokenKind> wait = { Wait, Until, Identifier, Eof };
    REQUIRE(Kinds("wait until done") == wait);
}

TEST_CASE("Lexer scans number literals", "[Lexer]")
{
    using enum TokenKind;

    DiagnosticBag diagnostics;
    const std::vector<Token> tokens = Lex("0xFF 0b101 1_000 3.14 1e3 1..5", diagnostics);

    REQUIRE_FALSE(diagnostics.HasErrors());

    const std::vector<TokenKind> expected = { Integer, Integer, Integer, Float, Float, Integer, DotDot, Integer, Eof };
    std::vector<TokenKind> kinds;
    for (const Token& token : tokens)
        kinds.push_back(token.Kind);

    REQUIRE(kinds == expected);
    REQUIRE(tokens[3].Text == "3.14");
    REQUIRE(tokens[5].Text == "1");
}

TEST_CASE("Lexer scans operators", "[Lexer]")
{
    using enum TokenKind;

    const std::vector<TokenKind> expected =
    {
        Identifier, QuestionDot, Identifier, QuestionQuestion, Identifier, FatArrow, Identifier, Eof
    };
    REQUIRE(Kinds("a?.b ?? c => d") == expected);
}

TEST_CASE("Lexer never merges closing generics into a shift", "[Lexer]")
{
    using enum TokenKind;

    DiagnosticBag diagnostics;
    const std::vector<Token> tokens = Lex("List<List<i32>>", diagnostics);

    const std::vector<TokenKind> expected = { Identifier, Less, Identifier, Less, Identifier, Greater, Greater, Eof };
    std::vector<TokenKind> kinds;
    for (const Token& token : tokens)
        kinds.push_back(token.Kind);

    REQUIRE(kinds == expected);
    REQUIRE(tokens[5].Location.Offset + 1 == tokens[6].Location.Offset);
}

TEST_CASE("Lexer ends statements at line breaks", "[Lexer][Newline]")
{
    using enum TokenKind;

    REQUIRE(Kinds("a\nb\n") == std::vector<TokenKind>{ Identifier, Newline, Identifier, Newline, Eof });
    REQUIRE(Kinds("x\n\n\ny") == std::vector<TokenKind>{ Identifier, Newline, Identifier, Eof });
    REQUIRE(Kinds("{\nx\n}") == std::vector<TokenKind>{ LeftBrace, Identifier, Newline, RightBrace, Eof });
}

TEST_CASE("Lexer continues statements across lines", "[Lexer][Newline]")
{
    using enum TokenKind;

    REQUIRE(Kinds("a +\nb") == std::vector<TokenKind>{ Identifier, Plus, Identifier, Eof });

    REQUIRE(Kinds("a\n.b()") == std::vector<TokenKind>{ Identifier, Dot, Identifier, LeftParen, RightParen, Eof });

    REQUIRE(Kinds("foo(\n1,\n2\n)") == std::vector<TokenKind>{ Identifier, LeftParen, Integer, Comma, Integer, RightParen, Eof });

    REQUIRE(Kinds("if a {\n}\nelse {") == std::vector<TokenKind>{ If, Identifier, LeftBrace, RightBrace, Else, LeftBrace, Eof });
}

TEST_CASE("Lexer skips comments", "[Lexer]")
{
    using enum TokenKind;

    REQUIRE(Kinds("a // line\nb /* block\nover lines */ c") == std::vector<TokenKind>{ Identifier, Newline, Identifier, Identifier, Eof });
}

TEST_CASE("Lexer keeps strings as raw tokens", "[Lexer]")
{
    DiagnosticBag diagnostics;
    const std::vector<Token> tokens = Lex(R"("hp: {hp}" "a\"b")", diagnostics);

    REQUIRE_FALSE(diagnostics.HasErrors());
    REQUIRE(tokens.size() == 3);
    REQUIRE(tokens[0].Kind == TokenKind::String);
    REQUIRE(tokens[0].Text == R"("hp: {hp}")");
    REQUIRE(tokens[1].Text == R"("a\"b")");
}

TEST_CASE("Lexer tracks line and column", "[Lexer]")
{
    DiagnosticBag diagnostics;
    const std::vector<Token> tokens = Lex("a\n  bc", diagnostics);

    REQUIRE(tokens[2].Text == "bc");
    REQUIRE(tokens[2].Location.Offset == 4);
    REQUIRE(tokens[2].Location.Line == 2);
    REQUIRE(tokens[2].Location.Column == 3);
}

TEST_CASE("Lexer reports errors and keeps going", "[Lexer][Diagnostics]")
{
    {
        DiagnosticBag diagnostics;
        const std::vector<Token> tokens = Lex("a;", diagnostics);
        REQUIRE(diagnostics.ErrorCount() == 1);
        REQUIRE(tokens.size() == 2);
    }

    {
        DiagnosticBag diagnostics;
        const std::vector<Token> tokens = Lex("\"abc", diagnostics);
        REQUIRE(diagnostics.ErrorCount() == 1);
        REQUIRE(tokens.front().Kind == TokenKind::String);
    }

    {
        DiagnosticBag diagnostics;
        (void)Lex("a $ b /* open", diagnostics);
        REQUIRE(diagnostics.ErrorCount() == 2);
    }

    {
        DiagnosticBag diagnostics;
        (void)Lex("12abc", diagnostics);
        REQUIRE(diagnostics.HasErrors());
    }
}

TEST_CASE("Lexer closes unclosed brackets at the end of a block", "[Lexer][Newline]")
{
    using enum TokenKind;

    const std::vector<TokenKind> expected =
    {
        LeftBrace, Identifier, LeftParen, RightBrace, Newline, Identifier, Newline, Identifier, Eof
    };
    REQUIRE(Kinds("{ f(\n}\nx\ny") == expected);
}
