#include "Engine/Assets/Tileset.h"

#include <nlohmann/json.hpp>
#include <magic_enum/magic_enum.hpp>

#include <algorithm>
#include <string>
#include <unordered_set>
#include <utility>

namespace ByteForge
{
    const TileData* FindTile(const TilesetData& data, const u32 id)
    {
        const auto it = std::ranges::find(data.Tiles, id, &TileData::Id);
        return it != data.Tiles.end() ? &*it : nullptr;
    }

    bool ContainsSprite(const TilesetData& data, const UUID sprite)
    {
        return std::ranges::any_of(data.Tiles, [sprite](const TileData& tile) { return tile.Sprite == sprite; });
    }

    u32 AddTile(TilesetData& data, const UUID sprite, const TileCollision collision)
    {
        const u32 id = data.NextId++;
        data.Tiles.push_back(TileData{ .Id = id, .Sprite = sprite, .Collision = collision });
        return id;
    }

    Result<> ValidateTileset(const TilesetData& data)
    {
        std::unordered_set<u32> ids;

        for (const TileData& tile : data.Tiles)
        {
            if (tile.Id == 0)
                return Unexpected("tile ids start at 1, 0 marks an empty cell");
            if (tile.Id >= data.NextId)
                return Unexpected("tile {} is not below the next id {}", tile.Id, data.NextId);
            if (!ids.insert(tile.Id).second)
                return Unexpected("tile id {} is used twice", tile.Id);
            if (!tile.Sprite.IsSet())
                return Unexpected("tile {} has no sprite", tile.Id);
        }

        return {};
    }

    Result<TilesetData> ParseTileset(const nlohmann::json& json)
    {
        if (!json.is_object())
            return Unexpected("a tileset must be a JSON object");

        try
        {
            TilesetData data;
            data.NextId = json.value("nextId", u32{ 1 });

            if (json.contains("tiles"))
            {
                for (const nlohmann::json& tileJson : json.at("tiles"))
                {
                    TileData tile;
                    tile.Id = tileJson.at("id").get<u32>();
                    tile.Sprite = UUID(tileJson.at("sprite").get<u64>());
                    tile.Collision = magic_enum::enum_cast<TileCollision>(tileJson.value("collision", std::string("Full")))
                                         .value_or(TileCollision::Full);
                    data.Tiles.push_back(tile);
                }
            }

            for (const TileData& tile : data.Tiles)
                data.NextId = std::max(data.NextId, tile.Id + 1);

            if (const Result<> valid = ValidateTileset(data); !valid)
                return Unexpected(valid.error());

            return data;
        } catch (const nlohmann::json::exception& e)
        {
            return Unexpected(e.what());
        }
    }

    nlohmann::json SerializeTileset(const TilesetData& data)
    {
        nlohmann::json tiles = nlohmann::json::array();
        for (const TileData& tile : data.Tiles)
        {
            tiles.push_back(nlohmann::json{
                { "id",        tile.Id                                          },
                { "sprite",    static_cast<u64>(tile.Sprite)                    },
                { "collision", std::string(magic_enum::enum_name(tile.Collision)) }
            });
        }

        return nlohmann::json{
                { "nextId", data.NextId      },
                { "tiles",  std::move(tiles) }
        };
    }

    TilesetAsset::TilesetAsset(const UUID handle, TilesetData data)
        : m_Handle(handle), m_Data(std::move(data))
    {
        RebuildIndex();
    }

    const TileData* TilesetAsset::FindTile(const u32 id) const
    {
        const auto it = m_Index.find(id);
        return it != m_Index.end() ? &m_Data.Tiles[it->second] : nullptr;
    }

    void TilesetAsset::SetData(TilesetData data)
    {
        m_Data = std::move(data);
        RebuildIndex();
        ++m_Revision;
    }

    void TilesetAsset::RebuildIndex()
    {
        m_Index.clear();
        for (usize i = 0; i < m_Data.Tiles.size(); ++i)
            m_Index.emplace(m_Data.Tiles[i].Id, i);
    }
}
