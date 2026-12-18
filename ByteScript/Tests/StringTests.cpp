#include "ByteScript/AstPrinter.h"
#include "ByteScript/Lexer.h"
#include "ByteScript/Parser.h"

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

using namespace ByteScript;

namespace
{
    ExprPtr ParseOnly(const std::string_view source, DiagnosticBag& diagnostics)
    {
        Lexer lexer(source, diagnostics);
        const std::vector<Token> tokens = lexer.Tokenize();

        Parser parser(tokens, diagnostics);
        return parser.ParseSingleExpression();
    }

    std::string Parse(const std::string_view source)
    {
        DiagnosticBag diagnostics;
        const ExprPtr expression = ParseOnly(source, diagnostics);

        REQUIRE_FALSE(diagnostics.HasErrors());
        REQUIRE(expression != nullptr);
        return ToSExpression(*expression);
    }

    Diagnostic SingleError(const std::string_view source)
    {
        DiagnosticBag diagnostics;
        const ExprPtr expression = ParseOnly(source, diagnostics);

        REQUIRE(expression == nullptr);
        REQUIRE(diagnostics.ErrorCount() == 1);
        return diagnostics.All().front();
    }
}

TEST_CASE("Strings decode escape sequences", "[Parser][Strings]")
{
    DiagnosticBag diagnostics;
    const ExprPtr expression = ParseOnly(R"("a\tb\n\"c\" \\ \{\}")", diagnostics);

    REQUIRE_FALSE(diagnostics.HasErrors());
    const auto& literal = As<LiteralExpr>(*expression);
    REQUIRE(literal.Type == LiteralKind::String);
    REQUIRE(literal.StringValue == "a\tb\n\"c\" \\ {}");
}

TEST_CASE("Strings without braces stay literals", "[Parser][Strings]")
{
    DiagnosticBag diagnostics;
    const ExprPtr expression = ParseOnly(R"("plain } text")", diagnostics);

    REQUIRE_FALSE(diagnostics.HasErrors());
    REQUIRE(As<LiteralExpr>(*expression).StringValue == "plain } text");
}

TEST_CASE("Strings parse interpolations", "[Parser][Strings]")
{
    REQUIRE(Parse(R"("hp: {hp}")") == R"((str "hp: " hp))");
    REQUIRE(Parse(R"("{a + b} and {c.d}")") == R"((str (+ a b) " and " (. c d)))");
    REQUIRE(Parse(R"("\{ not {x} \}")") == R"((str "{ not " x " }"))");
    REQUIRE(Parse(R"("{items.filter(|e| e.alive).count()}")") == R"((str (call (. (call (. items filter) (lambda (e) (. e alive))) count))))");
}

TEST_CASE("Interpolations point into the original source", "[Parser][Strings]")
{
    DiagnosticBag diagnostics;
    const ExprPtr expression = ParseOnly(R"("hp: {hp}")", diagnostics);

    const auto& interpolated = As<InterpolatedStringExpr>(*expression);
    REQUIRE(interpolated.Parts.front()->Location.Column == 7);
    REQUIRE(interpolated.Parts.front()->Location.Offset == 6);
}

TEST_CASE("Strings report errors", "[Parser][Strings][Diagnostics]")
{
    REQUIRE(SingleError(R"("{}")").Message == "Empty interpolation in string");
    REQUIRE(SingleError(R"("{a")").Message == "Unclosed '{' in string, write \\{ for a literal brace");
    REQUIRE(SingleError(R"("\q")").Message == "Unknown escape sequence '\\q'");

    const Diagnostic error = SingleError(R"("{1 +}")");
    REQUIRE(error.Message == "Expected expression but found end of file");
    REQUIRE(error.Location.Column == 6);
}
