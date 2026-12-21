#include "Scripting/CSharp/ManagedTypeName.h"

#include <catch2/catch_test_macros.hpp>

using namespace ByteForge;

TEST_CASE("C# namespaces become Add Component folders", "[scripting][csharp]")
{
    CHECK(ManagedMenuPath("PlayerMove") == "PlayerMove");
    CHECK(ManagedMenuPath("Survivors.PlayerMove") == "Survivors/PlayerMove");
    CHECK(ManagedMenuPath("Survivors.Enemies.Chaser") == "Survivors/Enemies/Chaser");
}

TEST_CASE("Nested C# classes stay one item", "[scripting][csharp]")
{
    CHECK(ManagedMenuPath("Spawner+Wave") == "Spawner.Wave");
    CHECK(ManagedMenuPath("Survivors.Spawner+Wave") == "Survivors/Spawner.Wave");
    CHECK(ManagedMenuPath("Survivors.Enemies.Boss+Phase+Attack") == "Survivors/Enemies/Boss.Phase.Attack");
}

TEST_CASE("C# classes are titled by name with their namespace behind", "[scripting][csharp]")
{
    const ScriptTitle plain = ManagedTitle("PlayerMove");
    CHECK(plain.Name == "PlayerMove");
    CHECK(plain.Qualifier.empty());

    const ScriptTitle namespaced = ManagedTitle("Survivors.Player.PlayerMove");
    CHECK(namespaced.Name == "PlayerMove");
    CHECK(namespaced.Qualifier == "Survivors.Player");

    const ScriptTitle nested = ManagedTitle("Survivors.Spawner+Wave");
    CHECK(nested.Name == "Spawner.Wave");
    CHECK(nested.Qualifier == "Survivors");
}
