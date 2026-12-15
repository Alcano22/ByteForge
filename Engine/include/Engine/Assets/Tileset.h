#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Scene/UUID.h"

#include <nlohmann/json_fwd.hpp>

#include <unordered_map>
#include <vector>

namespace ByteForge
{
    inline constexpr const char* TilesetExtension = ".bftileset";

    enum class TileCollision : u8
    {
        None,
        Full
    };

    struct TileData
    {
        u32 Id = 0;
        UUID Sprite{ 0 };
        TileCollision Collision = TileCollision::Full;

        bool operator==(const TileData&) const = default;
    };

    struct TilesetData
    {
        std::vector<TileData> Tiles;
        u32 NextId = 1;

        bool operator==(const TilesetData&) const = default;
    };

    [[nodiscard]] BYTEFORGE_API const TileData* FindTile(const TilesetData& data, u32 id);
    [[nodiscard]] BYTEFORGE_API bool ContainsSprite(const TilesetData& data, UUID sprite);

    BYTEFORGE_API u32 AddTile(TilesetData& data, UUID sprite, TileCollision collision = TileCollision::Full);

    [[nodiscard]] BYTEFORGE_API Result<> ValidateTileset(const TilesetData& data);
    [[nodiscard]] BYTEFORGE_API Result<TilesetData> ParseTileset(const nlohmann::json& json);
    [[nodiscard]] BYTEFORGE_API nlohmann::json SerializeTileset(const TilesetData& data);

    class BYTEFORGE_API TilesetAsset
    {
    public:
        using DataType = TilesetData;

        TilesetAsset(UUID handle, TilesetData data);

        [[nodiscard]] UUID GetHandle() const { return m_Handle; }
        [[nodiscard]] const TilesetData& GetData() const { return m_Data; }
        [[nodiscard]] u64 GetRevision() const { return m_Revision; }

        [[nodiscard]] const TileData* FindTile(u32 id) const;

    private:
        void SetData(TilesetData data);
        void RebuildIndex();

    private:
        template<typename> friend class DocumentStore;

        UUID m_Handle;
        TilesetData m_Data;
        std::unordered_map<u32, usize> m_Index;
        u64 m_Revision = 0;
    };
}
