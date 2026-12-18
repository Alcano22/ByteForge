#include "ByteScript/AstPrinter.h"
#include "ByteScript/Lexer.h"
#include "ByteScript/Parser.h"

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

using namespace ByteScript;

namespace
{
    ScriptFile ParseText(const std::string_view source, DiagnosticBag& diagnostics)
    {
        Lexer lexer(source, diagnostics);
        const std::vector<Token> tokens = lexer.Tokenize();

        Parser parser(tokens, diagnostics);
        return parser.ParseFile();
    }

    std::string ParseFileOk(const std::string_view source)
    {
        DiagnosticBag diagnostics;
        const ScriptFile file = ParseText(source, diagnostics);

        REQUIRE_FALSE(diagnostics.HasErrors());
        return ToSExpression(file);
    }

    std::string Statements(const std::string& body)
    {
        const std::string source = "fn t() {\n" + body + "\n}\n";
        const std::string printed = ParseFileOk(source);

        const std::string prefix = "(fn t () ";
        REQUIRE(printed.starts_with(prefix));
        return printed.substr(prefix.size(), printed.size() - prefix.size() - 1);
    }

    std::string FirstError(const std::string_view source)
    {
        DiagnosticBag diagnostics;
        const ScriptFile file = ParseText(source, diagnostics);

        REQUIRE(diagnostics.ErrorCount() == 1);
        return diagnostics.All().front().Message;
    }
}

TEST_CASE("Parser handles variables and assignments", "[Parser][Statements]")
{
    REQUIRE(Statements("let x = 5\nvar y: i32 = 10\nvar z: Entity?")
            == "(block (let x 5) (var y :i32 10) (var z :Entity?))");

    REQUIRE(Statements("hp -= 1\nthis.x = 2\nitems[0] = 3")
            == "(block (-= hp 1) (= (. this x) 2) (= ([] items 0) 3))");
}

TEST_CASE("Parser handles if, else and braceless bodies", "[Parser][Statements]")
{
    REQUIRE(Statements("if a => b()\nelse if c { d() }\nelse => e()")
            == "(block (if a (expr (call b)) (if c (block (expr (call d))) (expr (call e)))))");

    REQUIRE(Statements("if x { return }") == "(block (if x (block (return))))");
}

TEST_CASE("Parser handles loops", "[Parser][Statements]")
{
    REQUIRE(Statements("while a => b = c\nfor i in 0..10 => total += i")
            == "(block (while a (= b c)) (for i (.. 0 10) (+= total i)))");

    REQUIRE(Statements("for item in items {\n    use(item)\n}")
            == "(block (for item items (block (expr (call use item)))))");
}

TEST_CASE("Parser handles match", "[Parser][Statements]")
{
    const std::string body =
        "match state {\n"
        "    Idle => target = null\n"
        "    Chasing, Fleeing => {\n"
        "        move()\n"
        "    }\n"
        "    _ => {}\n"
        "}";

    REQUIRE(Statements(body)
            == "(block (match state (arm Idle (= target null)) (arm Chasing Fleeing (block (expr (call move)))) (arm _ (block))))");
}

TEST_CASE("Parser handles return, break, continue and wait", "[Parser][Statements]")
{
    REQUIRE(Statements("return\nreturn 5\nbreak\ncontinue\nwait 0.3\nwait until done")
            == "(block (return) (return 5) (break) (continue) (wait 0.3) (wait-until done))");
}

TEST_CASE("Parser handles fields and annotations", "[Parser][Declarations]")
{
    const std::string source =
        "@export @range(0, 20) var speed = 5.0\n"
        "var hp: i32 = 100\n"
        "let gravity = 9.81\n"
        "weak var parent: Entity?\n";

    REQUIRE(ParseFileOk(source) ==
            "(@export @range(0 20) var speed 5.0)\n"
            "(var hp :i32 100)\n"
            "(let gravity 9.81)\n"
            "(weak var parent :Entity?)");
}

TEST_CASE("Parser handles functions", "[Parser][Declarations]")
{
    REQUIRE(ParseFileOk("fn add(a: i32, b: i32 = 1) -> i32 => a + b")
            == "(fn add (a:i32 b:i32=1) -> i32 (block (return (+ a b))))");

    REQUIRE(ParseFileOk("fn log2(x: f32) => print(x)") == "(fn log2 (x:f32) (expr (call print x)))");
    REQUIRE(ParseFileOk("fn onUpdate(dt: f32) {\n    wait 1.0\n}") == "(fn onUpdate (dt:f32) (block (wait 1.0)))");
}

TEST_CASE("Parser handles signals and enums", "[Parser][Declarations]")
{
    REQUIRE(ParseFileOk("signal died(killer: Entity?)\nsignal ready") == "(signal died (killer:Entity?))\n(signal ready ())");
    REQUIRE(ParseFileOk("enum State { Idle, Chasing, Dead }") == "(enum State Idle Chasing Dead)");
    REQUIRE(ParseFileOk("enum Mode {\n    A\n    B,\n    C\n}") == "(enum Mode A B C)");
}

TEST_CASE("Parser handles classes, structs and traits", "[Parser][Declarations]")
{
    REQUIRE(ParseFileOk("struct Item {\n    name: String\n    weight: f32\n}")
            == "(struct Item (var name :String) (var weight :f32))");

    REQUIRE(ParseFileOk("trait Damageable {\n    fn takeDamage(amount: i32)\n}")
            == "(trait Damageable (fn takeDamage (amount:i32)))");

    const std::string source =
        "class Inventory extends Base implements A, B {\n"
        "    var items: List<Item> = []\n"
        "    init(maxWeight: f32) {\n"
        "        this.maxWeight = maxWeight\n"
        "    }\n"
        "    virtual fn use() {}\n"
        "}";

    REQUIRE(ParseFileOk(source)
            == "(class Inventory extends Base implements A B (var items :List<Item> (list)) "
               "(init (maxWeight:f32) (block (= (. this maxWeight) maxWeight))) (virtual fn use () (block)))");
}

TEST_CASE("Parser knows if a file is a script", "[Parser][Declarations]")
{
    DiagnosticBag diagnostics;

    const ScriptFile module = ParseText("struct Item {\n    weight: f32\n}", diagnostics);
    REQUIRE_FALSE(module.IsScript());

    const ScriptFile script = ParseText("var hp = 100", diagnostics);
    REQUIRE(script.IsScript());

    const ScriptFile derived = ParseText("extends Character", diagnostics);
    REQUIRE(derived.IsScript());
    REQUIRE(ToSExpression(derived) == "(extends Character)");

    REQUIRE_FALSE(diagnostics.HasErrors());
}

TEST_CASE("Parser reports declaration errors", "[Parser][Diagnostics]")
{
    REQUIRE(FirstError("}") == "Expected a declaration but found '}'");
    REQUIRE(FirstError("log(1)") == "Expected a declaration but found identifier");
    REQUIRE(FirstError("var = 1") == "Expected variable name but found '='");
    REQUIRE(FirstError("var x") == "Variable 'x' needs a type or an initial value");
    REQUIRE(FirstError("let x: i32") == "'let' variable 'x' needs an initial value");
    REQUIRE(FirstError("init() {}") == "'init' is only allowed inside a class or struct");
    REQUIRE(FirstError("@export signal died") == "Annotations and modifiers are not allowed on signals");
    REQUIRE(FirstError("class A {\n    class B {}\n}") == "Types cannot be declared inside other types");
    REQUIRE(FirstError("fn t() {\n    let x: i32\n}") == "'let' variable 'x' needs an initial value");
}

TEST_CASE("Parser reports statement errors", "[Parser][Diagnostics]")
{
    REQUIRE(FirstError("fn t() {\n    a b\n}") == "Expected end of line but found identifier");
    REQUIRE(FirstError("fn t() {\n    1 = 2\n}") == "Invalid assignment target");
    REQUIRE(FirstError("fn t() {\n    if a b\n}") == "Expected '{' or '=>' but found identifier");
    REQUIRE(FirstError("fn t() {\n    let a = 1") == "Expected '}' but found end of file");
}

TEST_CASE("Parser carries on after errors", "[Parser][Diagnostics]")
{
    SECTION("A broken statement only loses itself")
    {
        const std::string source =
            "fn first() {\n"
            "    let a = )\n"
            "    let b = 2\n"
            "    let c = ]\n"
            "}\n"
            "fn second() {\n"
            "    let d = 3\n"
            "}\n";

        DiagnosticBag diagnostics;
        const ScriptFile file = ParseText(source, diagnostics);

        REQUIRE(diagnostics.ErrorCount() == 2);
        REQUIRE(diagnostics.All()[0].Message == "Expected expression but found ')'");
        REQUIRE(diagnostics.All()[1].Message == "Expected expression but found ']'");
        REQUIRE(ToSExpression(file) == "(fn first () (block (let b 2)))\n(fn second () (block (let d 3)))");
    }

    SECTION("The body of a broken if is skipped as a whole")
    {
        const std::string source =
            "fn f() {\n"
            "    if ) {\n"
            "        x = 1\n"
            "    }\n"
            "    y = 2\n"
            "}\n";

        DiagnosticBag diagnostics;
        const ScriptFile file = ParseText(source, diagnostics);

        REQUIRE(diagnostics.ErrorCount() == 1);
        REQUIRE(ToSExpression(file) == "(fn f () (block (= y 2)))");
    }

    SECTION("A stray closing brace does not stop the file")
    {
        DiagnosticBag diagnostics;
        const ScriptFile file = ParseText("}\nvar a = 1", diagnostics);

        REQUIRE(diagnostics.ErrorCount() == 1);
        REQUIRE(diagnostics.All().front().Message == "Expected a declaration but found '}'");
        REQUIRE(ToSExpression(file) == "(var a 1)");
    }

    SECTION("A broken member does not leak out of its class")
    {
        const std::string source =
            "class A {\n"
            "    var = 1\n"
            "    var ok = 2\n"
            "}\n"
            "var after = 3\n";

        DiagnosticBag diagnostics;
        const ScriptFile file = ParseText(source, diagnostics);

        REQUIRE(diagnostics.ErrorCount() == 1);
        REQUIRE(ToSExpression(file) == "(class A (var ok 2))\n(var after 3)");
    }

    SECTION("A broken enum is skipped up to its closing brace")
    {
        DiagnosticBag diagnostics;
        const ScriptFile file = ParseText("enum E { A, 1, B }\nvar after = 1", diagnostics);

        REQUIRE(diagnostics.ErrorCount() == 1);
        REQUIRE(diagnostics.All().front().Message == "Expected enum member name but found integer literal");
        REQUIRE(ToSExpression(file) == "(var after 1)");
    }
}
