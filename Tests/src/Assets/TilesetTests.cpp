#include "TestUtilities.h"

#include <Engine/Assets/AssetManager.h>
#include <Engine/Assets/AssetRegistry.h>
#include <Engine/Assets/Tileset.h>

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

using namespace ByteForge;

namespace
{
    TilesetData MakeTileset()
    {
        TilesetData data;
        AddTile(data, UUID(501));
        AddTile(data, UUID(502), TileCollision::None);
        return data;
    }
}

TEST_CASE("Tile ids start at one and are never reused", "[assets][tileset]")
{
    TilesetData data = MakeTileset();
    CHECK(data.Tiles[0].Id == 1);
    CHECK(data.Tiles[1].Id == 2);

    std::erase_if(data.Tiles, [](const TileData& tile) { return tile.Id == 2; });
    CHECK(AddTile(data, UUID(503)) == 3);
}

TEST_CASE("Tilesets survive a round trip through JSON", "[assets][tileset]")
{
    const TilesetData original = MakeTileset();
    const Result<TilesetData> restored = ParseTileset(SerializeTileset(original));

    Tests::RequireSuccess(restored);
    CHECK(*restored == original);
}

TEST_CASE("Tilesets without a next id never hand out a used id", "[assets][tileset]")
{
    const nlohmann::json json{
        { "tiles", nlohmann::json::array({ nlohmann::json{ { "id", 7 }, { "sprite", 501 } } }) }
    };

    const Result<TilesetData> data = ParseTileset(json);
    Tests::RequireSuccess(data);
    CHECK(data->NextId == 8);
    CHECK(data->Tiles.front().Collision == TileCollision::Full);
}

TEST_CASE("Invalid tilesets are rejected", "[assets][tileset]")
{
    TilesetData data = MakeTileset();

    SECTION("A repeated id")
    {
        data.Tiles[1].Id = 1;
        CHECK_FALSE(ValidateTileset(data).has_value());
    }

    SECTION("The empty id")
    {
        data.Tiles[0].Id = 0;
        CHECK_FALSE(ValidateTileset(data).has_value());
    }

    SECTION("A tile without sprite")
    {
        data.Tiles[0].Sprite = UUID(0);
        CHECK_FALSE(ValidateTileset(data).has_value());
    }

    SECTION("An id at or above the next id")
    {
        data.NextId = 2;
        CHECK_FALSE(ValidateTileset(data).has_value());
    }
}

TEST_CASE("A tileset asset finds its tiles by id", "[assets][tileset]")
{
    const TilesetAsset asset(UUID(9), MakeTileset());

    const TileData* tile = asset.FindTile(2);
    REQUIRE(tile != nullptr);
    CHECK(tile->Sprite == UUID(502));
    CHECK(asset.FindTile(0) == nullptr);
    CHECK(asset.FindTile(3) == nullptr);
}

TEST_CASE("New tilesets start empty and are typed by their extension", "[assets][tileset]")
{
    const Tests::TemporaryDirectory directory;
    fs::create_directories(directory / "assets");
    AssetRegistry::Init(directory / "assets");

    const Result<UUID> created = AssetManager::Create<TilesetAsset>("Ground.bftileset");
    Tests::RequireSuccess(created);

    AssetMetadata metadata;
    REQUIRE(AssetRegistry::TryGetMetadata(*created, metadata));
    CHECK(metadata.Type == AssetType::Tileset);
    CHECK(AssetManager::Load<TilesetAsset>(*created)->GetData().Tiles.empty());

    AssetManager::Clear();
    AssetRegistry::Clear();
}
