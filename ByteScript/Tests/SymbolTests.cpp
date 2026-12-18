#include "ByteScript/Compilation.h"

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <utility>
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
            .Method("fn destroy()");
        registry.AddClass("Behavior")
            .Field("var position: Vec3")
            .Field("let entity: Entity");
        registry.AddFunction("fn log(message: String)");
        registry.SetDefaultScriptBase("Behavior");
        return registry;
    }

    Messages AllMessages(const Compilation& compilation)
    {
        Messages messages;
        for (const Diagnostic& diagnostic : compilation.Natives().Diagnostics.All())
            messages.push_back(diagnostic.Message);

        for (const std::unique_ptr<SourceFile>& file : compilation.Files())
        {
            for (const Diagnostic& diagnostic : file->Diagnostics.All())
                messages.push_back(diagnostic.Message);
        }

        return messages;
    }

    Messages ErrorsOf(const std::vector<std::pair<std::string, std::string>>& files)
    {
        const NativeRegistry registry = MakeRegistry();
        Compilation compilation(registry);

        for (const auto& [name, text] : files)
            compilation.AddFile(name, name + ".bs", text);

        compilation.Analyze();
        return AllMessages(compilation);
    }

    Messages ErrorsOf(const std::string& text)
    {
        return ErrorsOf({ { "A", text } });
    }
}

TEST_CASE("Compilation declares native types and functions", "[Symbols]")
{
    const NativeRegistry registry = MakeRegistry();
    Compilation compilation(registry);
    compilation.Analyze();

    REQUIRE(AllMessages(compilation).empty());

    const TypeSymbol* vec3 = compilation.FindType("Vec3");
    REQUIRE(vec3 != nullptr);
    REQUIRE(vec3->IsNative);
    REQUIRE(vec3->Kind == TypeSymbolKind::Struct);
    REQUIRE(vec3->Fields.size() == 3);
    REQUIRE(vec3->FindFunction("normalized")->ReturnType == vec3->SelfType);
    REQUIRE(vec3->FindFunction("normalized")->IsNative);

    REQUIRE_FALSE(compilation.FindType("Entity")->FindField("name")->IsMutable);

    const FunctionSymbol* log = compilation.FindGlobalFunction("log");
    REQUIRE(log != nullptr);
    REQUIRE(log->Parameters.front().ParameterType == compilation.Types().String());
}

TEST_CASE("Compilation resolves script fields, functions and signals", "[Symbols]")
{
    const NativeRegistry registry = MakeRegistry();
    Compilation compilation(registry);
    compilation.AddFile("Enemy", "Enemy.bs",
                        "@export var speed = 5.0\n"
                        "var hp: i32 = 100\n"
                        "var target: Entity?\n"
                        "var path: List<Vec3> = []\n"
                        "signal died(killer: Entity?)\n"
                        "fn onUpdate(dt: f32) {}\n"
                        "fn isDead(extra: i32 = 0) -> bool => hp <= extra\n");
    compilation.Analyze();

    REQUIRE(AllMessages(compilation).empty());

    TypeTable& types = compilation.Types();
    const TypeSymbol* enemy = compilation.FindType("Enemy");
    REQUIRE(enemy != nullptr);
    REQUIRE(enemy->Kind == TypeSymbolKind::Script);
    REQUIRE(enemy->Base == compilation.FindType("Behavior"));
    REQUIRE(compilation.Files().front()->Script == enemy);

    REQUIRE(enemy->FindField("speed")->IsExported);
    REQUIRE(enemy->FindField("speed")->FieldType == nullptr);
    REQUIRE(enemy->FindField("hp")->FieldType == types.FindBuiltin("i32"));
    REQUIRE(enemy->FindField("target")->FieldType->Name == "Entity?");
    REQUIRE(enemy->FindField("path")->FieldType == types.GetList(compilation.FindType("Vec3")->SelfType));
    REQUIRE(enemy->FindField("position") != nullptr);

    REQUIRE(enemy->FindFunction("onUpdate")->ReturnType == types.Void());
    REQUIRE(enemy->FindFunction("isDead")->ReturnType == types.Bool());
    REQUIRE(enemy->FindFunction("isDead")->Parameters.front().HasDefault);
    REQUIRE(enemy->FindSignal("died")->Parameters.front().ParameterType->Name == "Entity?");
    REQUIRE(enemy->FindField("speed")->FieldType == types.FindBuiltin("f32"));
}

TEST_CASE("Compilation shares types between files", "[Symbols]")
{
    const NativeRegistry registry = MakeRegistry();
    Compilation compilation(registry);
    compilation.AddFile("Player", "Player.bs", "var inventory: Inventory\nvar best: Item?\n");
    compilation.AddFile("Inventory", "Inventory.bs",
                        "struct Item {\n    name: String\n    weight: f32\n}\n"
                        "class Inventory {\n    var items: List<Item> = []\n    init(maxWeight: f32) {}\n}\n");
    compilation.Analyze();

    REQUIRE(AllMessages(compilation).empty());

    REQUIRE(compilation.Files()[1]->Script == nullptr);

    const TypeSymbol* player = compilation.FindType("Player");
    REQUIRE(player->FindField("inventory")->FieldType == compilation.FindType("Inventory")->SelfType);
    REQUIRE(player->FindField("best")->FieldType->Name == "Item?");
    REQUIRE(compilation.FindType("Inventory")->FindFunction("init")->IsConstructor);
}

TEST_CASE("Compilation resolves inheritance and traits", "[Symbols]")
{
    const NativeRegistry registry = MakeRegistry();
    Compilation compilation(registry);
    compilation.AddFile("Weapons", "Weapons.bs",
                        "trait Damageable {\n    fn takeDamage(amount: i32)\n}\n"
                        "class Weapon {\n    virtual fn use() {}\n}\n"
                        "class Sword extends Weapon implements Damageable {\n"
                        "    override fn use() {}\n"
                        "    fn takeDamage(amount: i32) {}\n"
                        "}\n");
    compilation.Analyze();

    REQUIRE(AllMessages(compilation).empty());

    const TypeSymbol* sword = compilation.FindType("Sword");
    const TypeSymbol* weapon = compilation.FindType("Weapon");
    const TypeSymbol* damageable = compilation.FindType("Damageable");

    REQUIRE(sword->Base == weapon);
    REQUIRE(sword->DerivesFrom(*weapon));
    REQUIRE(sword->DerivesFrom(*damageable));
    REQUIRE_FALSE(weapon->DerivesFrom(*damageable));
}

TEST_CASE("Compilation reports type errors", "[Symbols][Diagnostics]")
{
    REQUIRE(ErrorsOf("var x: Foo") == Messages{ "Unknown type 'Foo'" });
    REQUIRE(ErrorsOf("var x: List") == Messages{ "'List' needs exactly one type argument, e.g. List<i32>" });
    REQUIRE(ErrorsOf("var x: i32<f32>") == Messages{ "Type 'i32' takes no type arguments" });
    REQUIRE(ErrorsOf("class Vec3 {}") == Messages{ "Type 'Vec3' is already declared" });
    REQUIRE(ErrorsOf("class i32 {}") == Messages{ "'i32' is a built-in type" });
    REQUIRE(ErrorsOf({ { "A", "class Item {}" }, { "B", "struct Item {}" } }) == Messages{ "Type 'Item' is already declared" });
    REQUIRE(ErrorsOf({ { "Enemy", "class Enemy {}\nvar hp = 1" } }) == Messages{ "Type 'Enemy' is already declared" });
}

TEST_CASE("Compilation reports inheritance errors", "[Symbols][Diagnostics]")
{
    REQUIRE(ErrorsOf("struct S extends Entity {}") == Messages{ "Structs cannot extend other types, use a trait instead" });
    REQUIRE(ErrorsOf("trait T {}\nclass C extends T {}") == Messages{ "A class can only extend another class, 'T' is a trait" });
    REQUIRE(ErrorsOf("class C {}\nclass D implements C {}") == Messages{ "'C' is not a trait" });
    REQUIRE(ErrorsOf("class A extends B {}\nclass B extends A {}") == Messages{ "Inheritance cycle: 'A' extends itself" });
    REQUIRE(ErrorsOf("extends Vec3\nvar x = 1") == Messages{ "A script can only extend another script or an engine class" });
}

TEST_CASE("Compilation reports member errors", "[Symbols][Diagnostics]")
{
    REQUIRE(ErrorsOf("var x = 1\nfn x() {}") == Messages{ "'x' is already declared in 'A'" });
    REQUIRE(ErrorsOf("fn f()") == Messages{ "Function 'f' needs a body" });
    REQUIRE(ErrorsOf("fn f(a: i32, a: i32) {}") == Messages{ "Parameter 'a' is declared twice" });
    REQUIRE(ErrorsOf("class C {\n    init() {}\n    init() {}\n}") == Messages{ "'C' can only have one 'init'" });
    REQUIRE(ErrorsOf("trait T {\n    fn f() {}\n}") == Messages{ "Trait functions cannot have a body" });
    REQUIRE(ErrorsOf("struct S {\n    virtual fn f() {}\n}") == Messages{ "'virtual' and 'override' are only allowed in classes and scripts" });
    REQUIRE(ErrorsOf("class C {\n    @export var x = 1\n}") == Messages{ "@export is only allowed on script fields" });
    REQUIRE(ErrorsOf("enum E { A, A }") == Messages{ "Enum member 'A' is declared twice" });
}
