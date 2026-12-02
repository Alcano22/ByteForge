#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Scene/UUID.h"
#include "Engine/Scene/Components/TransformComponent.h"
#include "Engine/Assets/MaterialAsset.h"

#include <glm/glm.hpp>
#include <nlohmann/json_fwd.hpp>

#include <array>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

namespace ByteForge
{
    struct TileRef
    {
        UUID Tileset{ 0 };
        u32 Tile = 0;

        [[nodiscard]] bool IsSet() const { return Tileset.IsSet() && Tile != 0; }

        bool operator==(const TileRef&) const = default;
    };

    struct TilemapChunk
    {
        static constexpr i32 Size = 16;
        static constexpr usize CellCount = static_cast<usize>(Size * Size);

        std::array<u16, CellCount> Cells{};
        u16 Used = 0;
    };

    struct CellBounds
    {
        glm::ivec2 Min{ 0 };
        glm::ivec2 Max{ 0 };

        bool operator==(const CellBounds&) const = default;
    };

    struct CellHash
    {
        usize operator()(const glm::ivec2 cell) const noexcept
        {
            const u64 packed = (static_cast<u64>(static_cast<u32>(cell.x)) << 32) | static_cast<u32>(cell.y);
            return std::hash<u64>{}(packed);
        }
    };

    struct TilemapComponent
    {
        using ChunkMap = std::unordered_map<glm::ivec2, TilemapChunk, CellHash>;

        glm::vec2 CellSize{ 1.0f };
        glm::vec4 Color{ 1.0f };
        i32 SortingLayer = 0;
        Ref<MaterialAsset> Material;

        [[nodiscard]] BYTEFORGE_API TileRef GetTile(glm::ivec2 cell) const;
        BYTEFORGE_API void SetTile(glm::ivec2 cell, const TileRef& tile);
        BYTEFORGE_API void EraseTile(glm::ivec2 cell);
        BYTEFORGE_API void Clear();

        [[nodiscard]] bool IsEmpty() const { return m_Chunks.empty(); }
        [[nodiscard]] u64 GetRevision() const { return m_Revision; }
        [[nodiscard]] BYTEFORGE_API usize GetTileCount() const;
        [[nodiscard]] BYTEFORGE_API std::optional<CellBounds> GetBounds() const;

        [[nodiscard]] BYTEFORGE_API glm::ivec2 LocalToCell(glm::vec2 local) const;
        [[nodiscard]] BYTEFORGE_API glm::vec2 GetCellCenter(glm::ivec2 cell) const;

        [[nodiscard]] BYTEFORGE_API glm::ivec2 WorldToCell(const TransformComponent& world, glm::vec2 point) const;
        [[nodiscard]] BYTEFORGE_API glm::vec2 CellToWorld(const TransformComponent& world, glm::ivec2 cell) const;

        [[nodiscard]] const ChunkMap& GetChunks() const { return m_Chunks; }
        [[nodiscard]] std::span<const TileRef> GetPalette() const { return m_Palette; }

        [[nodiscard]] TileRef Resolve(const u16 value) const
        {
            return value == 0 || value > m_Palette.size() ? TileRef{} : m_Palette[value - 1];
        }

        template<typename F>
        void ForEachTile(F&& visit) const
        {
            for (const auto& [coord, chunk] : m_Chunks)
            {
                for (usize i = 0; i < TilemapChunk::CellCount; ++i)
                {
                    if (const u16 value = chunk.Cells[i]; value != 0)
                        visit(coord * TilemapChunk::Size + LocalCell(i), m_Palette[value - 1]);
                }
            }
        }

        [[nodiscard]] static glm::ivec2 LocalCell(const usize index)
        {
            return { static_cast<i32>(index % TilemapChunk::Size), static_cast<i32>(index / TilemapChunk::Size) };
        }

        static void Write(const TilemapComponent& component, nlohmann::json& json);
        static void Read(TilemapComponent& component, const nlohmann::json& json);

    private:
        [[nodiscard]] u16 FindOrAddPaletteEntry(const TileRef& tile);

    private:
        ChunkMap m_Chunks;
        std::vector<TileRef> m_Palette;
        u64 m_Revision = 0;
    };
}
