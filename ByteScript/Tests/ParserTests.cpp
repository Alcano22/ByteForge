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

    std::string ParseError(const std::string_view source)
    {
        DiagnosticBag diagnostics;
        const ExprPtr expression = ParseOnly(source, diagnostics);

        REQUIRE(expression == nullptr);
        REQUIRE(diagnostics.ErrorCount() == 1);
        return diagnostics.All().front().Message;
    }
}

TEST_CASE("Parser handles arithmetic precedence and associativity", "[Parser]")
{
    REQUIRE(Parse("1 + 2 * 3") == "(+ 1 (* 2 3))");
    REQUIRE(Parse("1 - 2 - 3") == "(- (- 1 2) 3)");
    REQUIRE(Parse("(1 + 2) * 3") == "(* (+ 1 2) 3)");
    REQUIRE(Parse("a % b / c") == "(/ (% a b) c)");
}

TEST_CASE("Parser handles unary operators", "[Parser]")
{
    REQUIRE(Parse("-a * b") == "(* (neg a) b)");
    REQUIRE(Parse("!a.b") == "(! (. a b))");
    REQUIRE(Parse("~a & b") == "(& (~ a) b)");
    REQUIRE(Parse("--a") == "(neg (neg a))");
}

TEST_CASE("Parser puts bit operators above comparisons", "[Parser]")
{
    REQUIRE(Parse("a & b == c") == "(== (& a b) c)");
    REQUIRE(Parse("a | b ^ c & d") == "(| a (^ b (& c d)))");
    REQUIRE(Parse("mask << 2 | 1 & 3 ^ 4") == "(| (<< mask 2) (^ (& 1 3) 4))");
}

TEST_CASE("Parser merges touching > into a shift", "[Parser]")
{
    REQUIRE(Parse("a >> 2") == "(>> a 2)");
    REQUIRE(Parse("a > 2") == "(> a 2)");
    REQUIRE(Parse("a >= b") == "(>= a b)");
    REQUIRE(Parse("a << 1 >> 2") == "(>> (<< a 1) 2)");
}

TEST_CASE("Parser handles ranges", "[Parser]")
{
    REQUIRE(Parse("0..10") == "(.. 0 10)");
    REQUIRE(Parse("0..=10") == "(..= 0 10)");
    REQUIRE(Parse("0..n + 1") == "(.. 0 (+ n 1))");
    REQUIRE(Parse("0..-1") == "(.. 0 (neg 1))");
}

TEST_CASE("Parser handles ?? and comparisons", "[Parser]")
{
    REQUIRE(Parse("a ?? b ?? c") == "(?? a (?? b c))");
    REQUIRE(Parse("hp ?? 0 > 5") == "(> (?? hp 0) 5)");
    REQUIRE(Parse("a < b && c > d") == "(&& (< a b) (> c d))");
    REQUIRE(Parse("a <= b == c") == "(== (<= a b) c)");
}

TEST_CASE("Parser handles logic operators", "[Parser]")
{
    REQUIRE(Parse("a && b || c && d") == "(|| (&& a b) (&& c d))");
    REQUIRE(Parse("hp > 0 && !done || forced") == "(|| (&& (> hp 0) (! done)) forced)");
}

TEST_CASE("Parser handles casts and types", "[Parser]")
{
    REQUIRE(Parse("x as f32 * 2") == "(* (as x f32) 2)");
    REQUIRE(Parse("-x as f32") == "(as (neg x) f32)");
    REQUIRE(Parse("v as Vec3?") == "(as v Vec3?)");
    REQUIRE(Parse("x as List<List<i32>>") == "(as x List<List<i32>>)");
    REQUIRE(Parse("a * b as i32") == "(* a (as b i32))");
}

TEST_CASE("Parser handles member access, calls and indexing", "[Parser]")
{
    REQUIRE(Parse("a.b?.c(1, name: 2)[3]") == "([] (call (?. (. a b) c) 1 name=2) 3)");
    REQUIRE(Parse("this.speed") == "(. this speed)");
    REQUIRE(Parse("spawn(projectile, position,)") == "(call spawn projectile position)");
    REQUIRE(Parse("Item(name: \"Rock\", weight: 2.0)") == "(call Item name=\"Rock\" weight=2.0)");
}

TEST_CASE("Parser tells generic calls from comparisons", "[Parser]")
{
    REQUIRE(Parse("e.get<Enemy>().died") == "(. (call<Enemy> (. e get)) died)");
    REQUIRE(Parse("findNearest<Player>(radius: 10.0)") == "(call<Player> findNearest radius=10.0)");
    REQUIRE(Parse("make<Map<String, List<i32>>>()") == "(call<Map<String,List<i32>>> make)");
    REQUIRE(Parse("a < b") == "(< a b)");
}

TEST_CASE("Parser handles lambdas and lists", "[Parser]")
{
    REQUIRE(Parse("enemies.filter(|e| !e.isDead)") == "(call (. enemies filter) (lambda (e) (! (. e isDead))))");
    REQUIRE(Parse("|a, b: i32| a + b") == "(lambda (a b:i32) (+ a b))");
    REQUIRE(Parse("|| 1") == "(lambda () 1)");

    REQUIRE(Parse("[1, 2, 3]") == "(list 1 2 3)");
    REQUIRE(Parse("[]") == "(list)");
    REQUIRE(Parse("[1,]") == "(list 1)");
}

TEST_CASE("Parser follows statements across lines", "[Parser]")
{
    const std::string_view source = "enemies\n    .filter(|e| !e.isDead)\n    ?.first() ?? null";
    REQUIRE(Parse(source) == "(?? (call (?. (call (. enemies filter) (lambda (e) (! (. e isDead)))) first)) null)");
}

TEST_CASE("Parser decodes literal values", "[Parser]")
{
    DiagnosticBag diagnostics;

    {
        const ExprPtr expression = ParseOnly("0xFF_FF", diagnostics);
        const auto* literal = TryAs<LiteralExpr>(*expression);
        REQUIRE(literal != nullptr);
        REQUIRE(literal->Type == LiteralKind::Integer);
        REQUIRE(literal->IntegerValue == 65535U);
    }

    {
        const ExprPtr expression = ParseOnly("0b101", diagnostics);
        REQUIRE(As<LiteralExpr>(*expression).IntegerValue == 5U);
    }

    {
        const ExprPtr expression = ParseOnly("1_000", diagnostics);
        REQUIRE(As<LiteralExpr>(*expression).IntegerValue == 1000U);
    }

    {
        const ExprPtr expression = ParseOnly("1e3", diagnostics);
        const auto& literal = As<LiteralExpr>(*expression);
        REQUIRE(literal.Type == LiteralKind::Float);
        REQUIRE(literal.FloatValue == 1000.0);
    }

    {
        const ExprPtr expression = ParseOnly("true", diagnostics);
        const auto& literal = As<LiteralExpr>(*expression);
        REQUIRE(literal.Type == LiteralKind::Bool);
        REQUIRE(literal.BoolValue);
    }

    {
        const ExprPtr expression = ParseOnly("null", diagnostics);
        REQUIRE(As<LiteralExpr>(*expression).Type == LiteralKind::Null);
    }

    REQUIRE_FALSE(diagnostics.HasErrors());
}

TEST_CASE("Parser reports syntax errors", "[Parser][Diagnostics]")
{
    REQUIRE(ParseError("1 +") == "Expected expression but found end of file");
    REQUIRE(ParseError("(1 + 2") == "Expected ')' but found end of file");
    REQUIRE(ParseError("a.") == "Expected member name but found end of file");
    REQUIRE(ParseError("1 2") == "Expected end of expression but found integer literal");
    REQUIRE(ParseError("a < b < c") == "Comparison operators cannot be chained, combine them with &&");
    REQUIRE(ParseError("0..1..2") == "Ranges cannot be chained");
    REQUIRE(ParseError("99999999999999999999") == "Integer literal is too large");
    REQUIRE(ParseError("x as") == "Expected type name but found end of file");
}
