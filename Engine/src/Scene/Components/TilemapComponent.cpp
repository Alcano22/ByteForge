#include "Engine/Scene/Components/TilemapComponent.h"
#include "Engine/Core/Log.h"
#include "Engine/Assets/AssetManager.h"
#include "Scripting/ScriptValueJson.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>
#include <tuple>

namespace ByteForge
{
    using namespace JsonValue;

    namespace
    {
        struct CellAddress
        {
            glm::ivec2 Chunk{ 0 };
            usize Index = 0;
        };

        f32 SafeDivide(const f32 value, const f32 divisor)
        {
            return std::abs(divisor) < 1e-6f ? 0.0f : value / divisor;
        }

        i32 FloorDiv(const i32 value, const i32 divisor)
        {
            const i32 quotient = value / divisor;
            return (value % divisor != 0 && (value < 0) != (divisor < 0)) ? quotient - 1 : quotient;
        }

        CellAddress Locate(const glm::ivec2 cell)
        {
            const glm::ivec2 chunk{ FloorDiv(cell.x, TilemapChunk::Size), FloorDiv(cell.y, TilemapChunk::Size) };
            const glm::ivec2 local = cell - chunk * TilemapChunk::Size;
            return { chunk, static_cast<usize>(local.y * TilemapChunk::Size + local.x) };
        }

        u64 NextRevision()
        {
            static std::atomic<u64> s_Revision{ 0 };
            return ++s_Revision;
        }
    }

    TileRef TilemapComponent::GetTile(const glm::ivec2 cell) const
    {
        const CellAddress address = Locate(cell);
        const auto it = m_Chunks.find(address.Chunk);
        return it != m_Chunks.end() ? Resolve(it->second.Cells[address.Index]) : TileRef{};
    }

    void TilemapComponent::SetTile(const glm::ivec2 cell, const TileRef& tile)
    {
        if (!tile.IsSet())
        {
            EraseTile(cell);
            return;
        }

        const u16 value = FindOrAddPaletteEntry(tile);
        if (value == 0)
        {
            CORE_ERROR("Tilemap: more than {} different tiles in one tilemap", std::numeric_limits<u16>::max());
            return;
        }

        const CellAddress address = Locate(cell);
        TilemapChunk& chunk = m_Chunks[address.Chunk];

        u16& slot = chunk.Cells[address.Index];
        if (slot == value) return;

        if (slot == 0)
            ++chunk.Used;
        slot = value;
        m_Revision = NextRevision();
    }

    void TilemapComponent::EraseTile(const glm::ivec2 cell)
    {
        const CellAddress address = Locate(cell);
        const auto it = m_Chunks.find(address.Chunk);
        if (it == m_Chunks.end()) return;

        u16& slot = it->second.Cells[address.Index];
        if (slot == 0) return;

        slot = 0;
        if (--it->second.Used == 0)
            m_Chunks.erase(it);

        m_Revision = NextRevision();
    }

    void TilemapComponent::Clear()
    {
        if (m_Chunks.empty() && m_Palette.empty()) return;

        m_Chunks.clear();
        m_Palette.clear();
        m_Revision = NextRevision();
    }

    usize TilemapComponent::GetTileCount() const
    {
        usize count = 0;
        for (const auto& [coord, chunk] : m_Chunks)
            count += chunk.Used;
        return count;
    }

    std::optional<CellBounds> TilemapComponent::GetBounds() const
    {
        std::optional<CellBounds> bounds;

        ForEachTile([&bounds](const glm::ivec2 cell, const TileRef&)
        {
            if (!bounds)
                bounds = CellBounds{ cell, cell + 1 };
            else
            {
                bounds->Min = glm::min(bounds->Min, cell);
                bounds->Max = glm::max(bounds->Max, cell + 1);
            }
        });

        return bounds;
    }

    glm::ivec2 TilemapComponent::LocalToCell(const glm::vec2 local) const
    {
        const glm::vec2 size = glm::max(CellSize, glm::vec2(0.0001f));
        return glm::ivec2(glm::floor(local / size));
    }

    glm::vec2 TilemapComponent::GetCellCenter(const glm::ivec2 cell) const
    {
        return (glm::vec2(cell) + 0.5f) * CellSize;
    }

    glm::ivec2 TilemapComponent::WorldToCell(const TransformComponent& world, const glm::vec2 point) const
    {
        const glm::vec2 scale = world.GetScale2D();
        const f32 angle = world.GetRotation2D();
        const glm::vec2 offset = point - glm::vec2(world.Position);
        const f32 cosine = std::cos(angle);
        const f32 sine = std::sin(angle);

        const glm::vec2 unrotated{ cosine * offset.x + sine * offset.y, -sine * offset.x + cosine * offset.y };
        return LocalToCell({ SafeDivide(unrotated.x, scale.x), SafeDivide(unrotated.y, scale.y) });
    }

    glm::vec2 TilemapComponent::CellToWorld(const TransformComponent& world, const glm::ivec2 cell) const
    {
        const glm::vec2 local = GetCellCenter(cell) * world.GetScale2D();
        const f32 angle = world.GetRotation2D();
        const f32 cosine = std::cos(angle);
        const f32 sine = std::sin(angle);

        return glm::vec2(world.Position)
             + glm::vec2(cosine * local.x - sine * local.y, sine * local.x + cosine * local.y);
    }

    u16 TilemapComponent::FindOrAddPaletteEntry(const TileRef& tile)
    {
        if (const auto it = std::ranges::find(m_Palette, tile); it != m_Palette.end())
            return static_cast<u16>(it - m_Palette.begin() + 1);

        if (m_Palette.size() >= std::numeric_limits<u16>::max())
            return 0;

        m_Palette.push_back(tile);
        return static_cast<u16>(m_Palette.size());
    }

    void TilemapComponent::Write(const TilemapComponent& component, nlohmann::json& json)
    {
        json["cellSize"]     = ToJson(component.CellSize);
        json["color"]        = ToJson(component.Color);
        json["sortingLayer"] = component.SortingLayer;
        if (component.Material && component.Material->GetHandle().IsSet())
            json["material"] = static_cast<u64>(component.Material->GetHandle());

        std::vector<glm::ivec2> coords;
        coords.reserve(component.m_Chunks.size());
        for (const auto& [coord, chunk] : component.m_Chunks)
            coords.push_back(coord);
        std::ranges::sort(coords, [](const glm::ivec2 a, const glm::ivec2 b)
        {
            return std::tie(a.y, a.x) < std::tie(b.y, b.x);
        });

        nlohmann::json palette = nlohmann::json::array();
        std::vector<u16> remap(component.m_Palette.size() + 1, 0);

        const auto mapValue = [&](const u16 value) -> u16
        {
            if (value == 0) return 0;

            u16& mapped = remap[value];
            if (mapped == 0)
            {
                const TileRef& tile = component.m_Palette[value - 1];
                palette.push_back(nlohmann::json{
                    { "tileset", static_cast<u64>(tile.Tileset) },
                    { "tile",    tile.Tile                      }
                });
                mapped = static_cast<u16>(palette.size());
            }
            return mapped;
        };

        nlohmann::json chunks = nlohmann::json::array();
        for (const glm::ivec2 coord : coords)
        {
            const TilemapChunk& chunk = component.m_Chunks.at(coord);

            nlohmann::json runs = nlohmann::json::array();
            u16 current = mapValue(chunk.Cells[0]);
            u32 length = 0;

            for (const u16 cell : chunk.Cells)
            {
                const u16 value = mapValue(cell);
                if (value == current)
                {
                    ++length;
                    continue;
                }

                runs.push_back(current);
                runs.push_back(length);
                current = value;
                length = 1;
            }
            runs.push_back(current);
            runs.push_back(length);

            chunks.push_back(nlohmann::json{
                { "x",    coord.x         },
                { "y",    coord.y         },
                { "runs", std::move(runs) }
            });
        }

        json["palette"] = std::move(palette);
        json["chunks"]  = std::move(chunks);
    }

    void TilemapComponent::Read(TilemapComponent& component, const nlohmann::json& json)
    {
        component = TilemapComponent{};

        if (json.contains("cellSize"))
            component.CellSize = ToVec2(json.at("cellSize"));
        if (json.contains("color"))
            component.Color = ToVec4(json.at("color"));
        component.SortingLayer = json.value("sortingLayer", 0);
        if (json.contains("material"))
            component.Material = AssetManager::Load<MaterialAsset>(UUID(json.at("material").get<u64>()));

        std::vector<TileRef> palette;
        if (json.contains("palette"))
        {
            for (const nlohmann::json& entry : json.at("palette"))
                palette.push_back(TileRef{ UUID(entry.at("tileset").get<u64>()), entry.at("tile").get<u32>() });
        }

        if (!json.contains("chunks")) return;

        usize invalid = 0;
        for (const nlohmann::json& chunkJson : json.at("chunks"))
        {
            const glm::ivec2 coord{ chunkJson.at("x").get<i32>(), chunkJson.at("y").get<i32>() };
            const nlohmann::json& runs = chunkJson.at("runs");

            usize index = 0;
            for (usize run = 0; run + 1 < runs.size() && index < TilemapChunk::CellCount; run += 2)
            {
                const u32 value = runs[run].get<u32>();
                const u32 length = runs[run + 1].get<u32>();

                for (u32 step = 0; step < length && index < TilemapChunk::CellCount; ++step, ++index)
                {
                    if (value == 0) continue;
                    if (value > palette.size())
                    {
                        ++invalid;
                        continue;
                    }

                    component.SetTile(coord * TilemapChunk::Size + LocalCell(index), palette[value - 1]);
                }
            }
        }

        if (invalid > 0)
            CORE_WARN("Tilemap: {} cell(s) point past the palette and stay empty", invalid);
    }
}
