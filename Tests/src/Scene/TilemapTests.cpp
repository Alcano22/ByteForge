#include <Engine/Scene/ComponentRegistry.h>
#include <Engine/Scene/Components.h>
#include <Engine/Scene/Entity.h>
#include <Engine/Scene/Scene.h>

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

using namespace ByteForge;

namespace
{
    constexpr const char* TilemapKey = "tilemap";

    const TileRef Grass{ UUID(100), 1 };
    const TileRef Stone{ UUID(100), 2 };
    const TileRef Water{ UUID(200), 1 };

    nlohmann::json Write(const TilemapComponent& tilemap)
    {
        Scene scene;
        const Entity entity = scene.CreateEntity("Tilemap");
        entity.AddComponent<TilemapComponent>(tilemap);

        nlohmann::json json = nlohmann::json::object();
        ComponentRegistry::WriteAll(entity, json);

        REQUIRE(json.contains(TilemapKey));
        return json.at(TilemapKey);
    }

    TilemapComponent Read(const nlohmann::json& tilemapJson)
    {
        Scene scene;
        const Entity entity = scene.CreateEntity("Tilemap");
        ComponentRegistry::ReadAll(entity, nlohmann::json{ { TilemapKey, tilemapJson } });

        REQUIRE(entity.HasComponent<TilemapComponent>());
        return entity.GetComponent<TilemapComponent>();
    }
}

TEST_CASE("An empty tilemap has no tiles and no bounds", "[scene][tilemap]")
{
    const TilemapComponent tilemap;
    CHECK(tilemap.IsEmpty());
    CHECK(tilemap.GetTileCount() == 0);
    CHECK_FALSE(tilemap.GetTile({ 0, 0 }).IsSet());
    CHECK_FALSE(tilemap.GetBounds().has_value());
}

TEST_CASE("Tiles land in the right cells across chunk borders", "[scene][tilemap]")
{
    TilemapComponent tilemap;
    const std::array cells{ glm::ivec2(0, 0), glm::ivec2(-1, -1), glm::ivec2(15, 16), glm::ivec2(-17, 3),
                            glm::ivec2(-16, -16) };

    for (const glm::ivec2 cell : cells)
        tilemap.SetTile(cell, Grass);

    for (const glm::ivec2 cell : cells)
        CHECK(tilemap.GetTile(cell) == Grass);

    CHECK_FALSE(tilemap.GetTile({ 1, 0 }).IsSet());
    CHECK_FALSE(tilemap.GetTile({ -2, -1 }).IsSet());
    CHECK(tilemap.GetTileCount() == cells.size());
}

TEST_CASE("Erasing the last tile of a chunk removes the chunk", "[scene][tilemap]")
{
    TilemapComponent tilemap;
    tilemap.SetTile({ -1, -1 }, Grass);
    tilemap.SetTile({ 5, 5 }, Grass);
    REQUIRE(tilemap.GetChunks().size() == 2);

    tilemap.EraseTile({ -1, -1 });
    CHECK(tilemap.GetChunks().size() == 1);

    tilemap.SetTile({ 5, 5 }, TileRef{});
    CHECK(tilemap.IsEmpty());
}

TEST_CASE("The same tile shares one palette entry", "[scene][tilemap]")
{
    TilemapComponent tilemap;
    tilemap.SetTile({ 0, 0 }, Grass);
    tilemap.SetTile({ 1, 0 }, Grass);
    tilemap.SetTile({ 2, 0 }, Water);

    CHECK(tilemap.GetPalette().size() == 2);
}

TEST_CASE("Bounds enclose every tile with an exclusive maximum", "[scene][tilemap]")
{
    TilemapComponent tilemap;
    tilemap.SetTile({ -3, 2 }, Grass);
    tilemap.SetTile({ 4, -1 }, Stone);

    CHECK(tilemap.GetBounds() == CellBounds{ { -3, -1 }, { 5, 3 } });
}

TEST_CASE("Local positions round down to cells, also below zero", "[scene][tilemap]")
{
    TilemapComponent tilemap;
    tilemap.CellSize = { 0.5f, 2.0f };

    CHECK(tilemap.LocalToCell({ 0.25f, 1.9f }) == glm::ivec2(0, 0));
    CHECK(tilemap.LocalToCell({ -0.25f, -0.1f }) == glm::ivec2(-1, -1));
    CHECK(tilemap.LocalToCell({ 1.0f, 4.0f }) == glm::ivec2(2, 2));
    CHECK(tilemap.GetCellCenter({ -1, 1 }) == glm::vec2(-0.25f, 3.0f));
}

TEST_CASE("A tilemap survives the round trip through JSON", "[scene][tilemap]")
{
    TilemapComponent tilemap;
    tilemap.CellSize = { 0.5f, 0.5f };
    tilemap.SortingLayer = -2;
    tilemap.SetTile({ 0, 0 }, Grass);
    tilemap.SetTile({ -20, 7 }, Water);
    tilemap.SetTile({ 3, -40 }, Stone);

    const TilemapComponent restored = Read(Write(tilemap));

    CHECK(restored.CellSize == tilemap.CellSize);
    CHECK(restored.SortingLayer == -2);
    CHECK(restored.GetTileCount() == 3);
    CHECK(restored.GetTile({ 0, 0 }) == Grass);
    CHECK(restored.GetTile({ -20, 7 }) == Water);
    CHECK(restored.GetTile({ 3, -40 }) == Stone);
}

TEST_CASE("Erased tiles leave no palette entries in the file", "[scene][tilemap]")
{
    TilemapComponent tilemap;
    tilemap.SetTile({ 0, 0 }, Grass);
    tilemap.SetTile({ 1, 0 }, Water);
    tilemap.EraseTile({ 1, 0 });

    CHECK(Write(tilemap).at("palette").size() == 1);
}

TEST_CASE("A filled chunk is written as a single run", "[scene][tilemap]")
{
    TilemapComponent tilemap;
    for (i32 y = 0; y < TilemapChunk::Size; ++y)
    {
        for (i32 x = 0; x < TilemapChunk::Size; ++x)
            tilemap.SetTile({ x, y }, Grass);
    }

    const nlohmann::json json = Write(tilemap);
    REQUIRE(json.at("chunks").size() == 1);
    CHECK(json.at("chunks")[0].at("runs") == nlohmann::json::array({ 1, 256 }));
}

TEST_CASE("Saving the same tilemap twice gives the same JSON", "[scene][tilemap]")
{
    TilemapComponent tilemap;
    for (i32 i = -40; i < 40; i += 7)
        tilemap.SetTile({ i, -i }, i % 2 == 0 ? Grass : Water);

    CHECK(Write(tilemap) == Write(Read(Write(tilemap))));
}

TEST_CASE("Cells pointing past the palette stay empty", "[scene][tilemap]")
{
    const nlohmann::json json{
        { "palette", nlohmann::json::array({ nlohmann::json{ { "tileset", 100 }, { "tile", 1 } } }) },
        { "chunks",  nlohmann::json::array({ nlohmann::json{ { "x", 0 }, { "y", 0 }, { "runs", { 1, 1, 5, 1 } } } }) }
    };

    const TilemapComponent tilemap = Read(json);
    CHECK(tilemap.GetTile({ 0, 0 }) == Grass);
    CHECK_FALSE(tilemap.GetTile({ 1, 0 }).IsSet());
}
