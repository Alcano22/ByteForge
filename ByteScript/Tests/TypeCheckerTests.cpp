#include "ByteScript/Compilation.h"

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

using namespace ByteScript;

namespace
{
    using Messages = std::vector<std::string>;

    NativeRegistry MakeRegistry()
    {
        NativeRegistry registry;
        registry.AddStruct("Vec3")
            .Field("var x: f32")
            .Field("var y: f32")
            .Field("var z: f32")
            .Method("fn normalized() -> Vec3");
        registry.AddClass("Entity")
            .Field("let name: String")
            .Field("let isDead: bool")
            .Method("fn destroy()");
        registry.AddClass("Behavior")
            .Field("var position: Vec3")
            .Field("let entity: Entity");
        registry.AddFunction("fn log(message: String)");
        registry.AddFunction("fn randomRange(min: f32, max: f32) -> f32");
        registry.SetDefaultScriptBase("Behavior");
        return registry;
    }

    class CheckedScript
    {
    public:
        explicit CheckedScript(const std::string& source)
            : m_Registry(MakeRegistry()), m_Compilation(m_Registry)
        {
            m_Compilation.AddFile("A", "A.bs", source);
            m_Compilation.Analyze();
        }

        [[nodiscard]] Messages AllMessages() const
        {
            Messages messages;
            for (const Diagnostic& diagnostic : m_Compilation.Natives().Diagnostics.All())
                messages.push_back(diagnostic.Message);

            for (const std::unique_ptr<SourceFile>& file : m_Compilation.Files())
            {
                for (const Diagnostic& diagnostic : file->Diagnostics.All())
                    messages.push_back(diagnostic.Message);
            }

            return messages;
        }

        [[nodiscard]] std::string FieldType(const std::string_view name) const
        {
            const FieldSymbol* field = m_Compilation.FindType("A")->FindField(name);
            REQUIRE(field != nullptr);
            REQUIRE(field->FieldType != nullptr);
            return field->FieldType->Name;
        }

    private:
        NativeRegistry m_Registry;
        Compilation m_Compilation;
    };

    Messages ErrorsOf(const std::string& source)
    {
        return CheckedScript(source).AllMessages();
    }
}

TEST_CASE("Type checker infers field types", "[TypeChecker]")
{
    const CheckedScript script(
        "enum State { Idle, Chasing }\n"
        "var hp = 100\n"
        "var alive = true\n"
        "var target: Entity?\n"
        "var a = 5\n"
        "var b = 5.0\n"
        "var c = 5 * 0.5\n"
        "var d = \"x\"\n"
        "var f = [1, 2]\n"
        "var g: f32 = 2\n"
        "var h = 0..10\n"
        "var i = Vec3(1, 2, 3)\n"
        "var j = Vec3(x: 1, y: 2, z: 3).normalized()\n"
        "var k = position.x * 2\n"
        "var l = hp > 0 && alive\n"
        "var m = target ?? entity\n"
        "var n = target?.name\n"
        "var o = State.Idle\n"
        "var p = hp as f32 / 2\n"
        "var q = \"hp: {hp}\"\n"
        "var r = [1, 2, 3].filter(|x| x > 1)\n"
        "var s = -hp\n"
        "var t = [target, null]\n");

    REQUIRE(script.AllMessages().empty());

    REQUIRE(script.FieldType("a") == "i32");
    REQUIRE(script.FieldType("b") == "f32");
    REQUIRE(script.FieldType("c") == "f32");
    REQUIRE(script.FieldType("d") == "String");
    REQUIRE(script.FieldType("f") == "List<i32>");
    REQUIRE(script.FieldType("g") == "f32");
    REQUIRE(script.FieldType("h") == "Range<i32>");
    REQUIRE(script.FieldType("i") == "Vec3");
    REQUIRE(script.FieldType("j") == "Vec3");
    REQUIRE(script.FieldType("k") == "f32");
    REQUIRE(script.FieldType("l") == "bool");
    REQUIRE(script.FieldType("m") == "Entity");
    REQUIRE(script.FieldType("n") == "String?");
    REQUIRE(script.FieldType("o") == "State");
    REQUIRE(script.FieldType("p") == "f32");
    REQUIRE(script.FieldType("q") == "String");
    REQUIRE(script.FieldType("r") == "List<i32>");
    REQUIRE(script.FieldType("s") == "i32");
    REQUIRE(script.FieldType("t") == "List<Entity?>");
}

TEST_CASE("Type checker infers fields in any order", "[TypeChecker]")
{
    const CheckedScript script("var b = a * 2\nvar a = 1.5\n");

    REQUIRE(script.AllMessages().empty());
    REQUIRE(script.FieldType("b") == "f32");
}

TEST_CASE("Type checker accepts valid function bodies", "[TypeChecker]")
{
    const CheckedScript script(
        "var hp = 100\n"
        "var alive = true\n"
        "var numbers: List<i32> = []\n"
        "signal died(killer: Entity?)\n"
        "\n"
        "fn damage(amount: i32) -> bool {\n"
        "    hp -= amount\n"
        "    let dead = hp <= 0\n"
        "    if dead {\n"
        "        died.emit(null)\n"
        "        log(\"dead after {amount}\")\n"
        "    }\n"
        "    for i in 0..3 => hp += i\n"
        "    for v in [position, position] => log(\"{v.x}\")\n"
        "    numbers.add(3)\n"
        "    let total = numbers.count + numbers[0]\n"
        "    wait 0.5\n"
        "    wait until alive\n"
        "    return dead\n"
        "}\n"
        "\n"
        "fn add(a: f32, b: f32 = 1) -> f32 => a + b\n"
        "\n"
        "fn use() {\n"
        "    let x = add(1, b: 2.5)\n"
        "    let y = randomRange(max: 10, min: 0)\n"
        "    died.connect(|killer| log(\"killed\"))\n"
        "}\n");

    REQUIRE(script.AllMessages().empty());
}

TEST_CASE("Type checker reports expression errors", "[TypeChecker][Diagnostics]")
{
    REQUIRE(ErrorsOf("var x = hp * speed\nvar hp = 1\nvar speed = 1.5") == Messages{ "Cannot mix 'i32' and 'f32', convert one side with 'as'" });
    REQUIRE(ErrorsOf("var x = null") == Messages{ "Cannot infer a type from 'null', write the type, e.g. var x: Entity? = null" });
    REQUIRE(ErrorsOf("var x = []") == Messages{ "Cannot infer the type of an empty list, write the type, e.g. var x: List<i32> = []" });
    REQUIRE(ErrorsOf("var x: i32 = \"a\"") == Messages{ "Expected 'i32' but found 'String'" });
    REQUIRE(ErrorsOf("var x = y") == Messages{ "Unknown name 'y'" });
    REQUIRE(ErrorsOf("var x = position.w") == Messages{ "'Vec3' has no member 'w'" });
    REQUIRE(ErrorsOf("var t: Entity?\nvar x = t.name") == Messages{ "'Entity?' may be null, use '?.' or check it for null first" });
    REQUIRE(ErrorsOf("var x: u8 = 300") == Messages{ "300 does not fit into 'u8'" });
    REQUIRE(ErrorsOf("var a = b\nvar b = a") == Messages{ "Cannot infer the type of 'a', it depends on itself, write its type" });
    REQUIRE(ErrorsOf("var x = Entity()") == Messages{ "'Entity' cannot be created from scripts" });
    REQUIRE(ErrorsOf("var x = \"a\" - \"b\"") == Messages{ "Operator '-' cannot be applied to 'String' and 'String'" });
    REQUIRE(ErrorsOf("fn f() {\n    let x = unknown.filter(|e| e)\n}") == Messages{ "Unknown name 'unknown'" });
}

TEST_CASE("Type checker reports statement errors", "[TypeChecker][Diagnostics]")
{
    REQUIRE(ErrorsOf("fn f() -> i32 {\n    return \"a\"\n}") == Messages{ "Expected 'i32' but found 'String'" });
    REQUIRE(ErrorsOf("fn f() {\n    return 1\n}") == Messages{ "'f' does not return a value" });
    REQUIRE(ErrorsOf("fn f() -> i32 {\n    return\n}") == Messages{ "'f' must return a value of type 'i32'" });
    REQUIRE(ErrorsOf("fn f() {\n    if 1 => log(\"x\")\n}") == Messages{ "Expected 'bool' but found 'i32'" });
    REQUIRE(ErrorsOf("fn f() {\n    log(1)\n}") == Messages{ "Expected 'String' but found 'i32'" });
    REQUIRE(ErrorsOf("fn f() {\n    log()\n}") == Messages{ "Missing argument 'message'" });
    REQUIRE(ErrorsOf("fn f() {\n    log(\"a\", \"b\")\n}") == Messages{ "Too many arguments, expected 1" });
    REQUIRE(ErrorsOf("fn f() {\n    let a = 1\n    let a = 2\n}") == Messages{ "'a' is already declared in this scope" });
    REQUIRE(ErrorsOf("fn f() {\n    for x in 5 => log(\"x\")\n}") == Messages{ "Cannot iterate over 'i32'" });
    REQUIRE(ErrorsOf("fn f() {\n    let g = |x| x\n}") == Messages{ "Cannot infer the type of parameter 'x', write it as |x: Type|" });
}
