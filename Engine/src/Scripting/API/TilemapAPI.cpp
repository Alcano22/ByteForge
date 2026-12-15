#include "Scripting/API/TilemapAPI.h"

#include "Engine/Assets/AssetManager.h"
#include "Engine/Assets/AssetRegistry.h"
#include "Engine/Scene/Components.h"
#include "Engine/Scene/TilemapEditing.h"
#include "Engine/Scripting/API/ScriptAPI.h"

#include <string_view>

namespace ByteForge
{
    namespace
    {
        TilemapComponent& RequireTilemap(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Require<TilemapComponent>(entity);
        }

        const TilesetData& RequireTileset(const TilesetHandle tileset, const std::string_view function)
        {
            AssetMetadata metadata;
            if (!tileset.IsSet() || !AssetRegistry::TryGetMetadata(tileset.Handle, metadata) ||
                metadata.Type != AssetType::Tileset)
                throw ScriptError("{} needs an existing tileset", function);

            return AssetManager::Load<TilesetAsset>(tileset.Handle)->GetData();
        }

        TileRef RequireTile(const TilesetHandle tileset, const i32 tile, const std::string_view function)
        {
            const TilesetData& data = RequireTileset(tileset, function);
            if (tile <= 0 || FindTile(data, static_cast<u32>(tile)) == nullptr)
                throw ScriptError("{}: the tileset has no tile {}", function, tile);

            return { tileset.Handle, static_cast<u32>(tile) };
        }

        bool TilemapExists(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Resolve(entity).HasComponent<TilemapComponent>();
        }

        i32 TilemapGetTileCount(const ScriptCallContext& context, const EntityRef entity)
        {
            return static_cast<i32>(RequireTilemap(context, entity).GetTileCount());
        }

        bool TilemapHasTile(const ScriptCallContext& context, const EntityRef entity, const i32 x, const i32 y)
        {
            return RequireTilemap(context, entity).GetTile({ x, y }).IsSet();
        }

        TilesetHandle TilemapGetTileset(const ScriptCallContext& context, const EntityRef entity, const i32 x, const i32 y)
        {
            return { RequireTilemap(context, entity).GetTile({ x, y }).Tileset };
        }

        i32 TilemapGetTile(const ScriptCallContext& context, const EntityRef entity, const i32 x, const i32 y)
        {
            return static_cast<i32>(RequireTilemap(context, entity).GetTile({ x, y }).Tile);
        }

        void TilemapSetTile(const ScriptCallContext& context, const EntityRef entity, const i32 x, const i32 y,
                            const TilesetHandle tileset, const i32 tile)
        {
            RequireTilemap(context, entity).SetTile({ x, y }, RequireTile(tileset, tile, "Tilemap.SetTile"));
        }

        void TilemapEraseTile(const ScriptCallContext& context, const EntityRef entity, const i32 x, const i32 y)
        {
            RequireTilemap(context, entity).EraseTile({ x, y });
        }

        void TilemapFillRect(const ScriptCallContext& context, const EntityRef entity, const i32 fromX, const i32 fromY,
                             const i32 toX, const i32 toY, const TilesetHandle tileset, const i32 tile)
        {
            const TilePattern pattern = TilePattern::Single(RequireTile(tileset, tile, "Tilemap.FillRect"));
            TilemapEditing::FillRect(RequireTilemap(context, entity), pattern, { fromX, fromY }, { toX, toY });
        }

        void TilemapEraseRect(const ScriptCallContext& context, const EntityRef entity, const i32 fromX, const i32 fromY,
                              const i32 toX, const i32 toY)
        {
            TilemapEditing::FillRect(RequireTilemap(context, entity), TilePattern::Eraser(), { fromX, fromY }, { toX, toY });
        }

        bool TilemapFloodFill(const ScriptCallContext& context, const EntityRef entity, const i32 x, const i32 y,
                              const TilesetHandle tileset, const i32 tile)
        {
            const TilePattern pattern = TilePattern::Single(RequireTile(tileset, tile, "Tilemap.FloodFill"));

            const Result<bool> filled = TilemapEditing::FloodFill(RequireTilemap(context, entity), pattern, { x, y });
            if (!filled)
                throw ScriptError("Tilemap.FloodFill: {}", filled.error());

            return *filled;
        }

        void TilemapClear(const ScriptCallContext& context, const EntityRef entity)
        {
            RequireTilemap(context, entity).Clear();
        }

        glm::vec2 TilemapWorldToCell(const ScriptCallContext& context, const EntityRef entity, const glm::vec2& world)
        {
            const Entity resolved = context.Resolve(entity);
            const glm::ivec2 cell = RequireTilemap(context, entity).WorldToCell(resolved.GetWorldTransform(), world);
            return glm::vec2(cell);
        }

        glm::vec2 TilemapCellToWorld(const ScriptCallContext& context, const EntityRef entity, const i32 x, const i32 y)
        {
            const Entity resolved = context.Resolve(entity);
            return RequireTilemap(context, entity).CellToWorld(resolved.GetWorldTransform(), { x, y });
        }

        i32 TilesetGetTileCount(const ScriptCallContext&, const TilesetHandle tileset)
        {
            return static_cast<i32>(RequireTileset(tileset, "Tileset.GetTileCount").Tiles.size());
        }

        i32 TilesetGetTileId(const ScriptCallContext&, const TilesetHandle tileset, const i32 index)
        {
            const TilesetData& data = RequireTileset(tileset, "Tileset.GetTileId");
            if (index < 0 || static_cast<usize>(index) >= data.Tiles.size())
                throw ScriptError("Tile index {} is out of range (the tileset has {} tiles)", index, data.Tiles.size());

            return static_cast<i32>(data.Tiles[static_cast<usize>(index)].Id);
        }
    }

    void RegisterTilemapAPI(ScriptAPI& api)
    {
        using enum ScriptPurity;

        api.Register<&TilemapExists>("Tilemap.Exists", "Has Tilemap", Pure, { "Entity" });
        api.Register<&TilemapGetTileCount>("Tilemap.GetTileCount", "Get Tile Count", Pure, { "Entity" });
        api.Register<&TilemapHasTile>("Tilemap.HasTile", "Has Tile", Pure, { "Entity", "X", "Y" });
        api.Register<&TilemapGetTileset>("Tilemap.GetTileset", "Get Tileset At", Pure, { "Entity", "X", "Y" });
        api.Register<&TilemapGetTile>("Tilemap.GetTile", "Get Tile At", Pure, { "Entity", "X", "Y" });
        api.Register<&TilemapSetTile>("Tilemap.SetTile", "Set Tile", Impure, { "Entity", "X", "Y", "Tileset", "Tile" });
        api.Register<&TilemapEraseTile>("Tilemap.EraseTile", "Erase Tile", Impure, { "Entity", "X", "Y" });
        api.Register<&TilemapFillRect>("Tilemap.FillRect", "Fill Rect", Impure, { "Entity", "From X", "From Y", "To X", "To Y", "Tileset", "Tile" });
        api.Register<&TilemapEraseRect>("Tilemap.EraseRect", "Erase Rect", Impure, { "Entity", "From X", "From Y", "To X", "To Y" });
        api.Register<&TilemapFloodFill>("Tilemap.FloodFill", "Flood Fill", Impure, { "Entity", "X", "Y", "Tileset", "Tile" });
        api.Register<&TilemapClear>("Tilemap.Clear", "Clear Tiles", Impure, { "Entity" });
        api.Register<&TilemapWorldToCell>("Tilemap.WorldToCell", "World To Cell", Pure, { "Entity", "World" });
        api.Register<&TilemapCellToWorld>("Tilemap.CellToWorld", "Cell To World", Pure, { "Entity", "X", "Y" });
        api.Register<&TilesetGetTileCount>("Tileset.GetTileCount", "Get Tile Count", Pure, { "Tileset" });
        api.Register<&TilesetGetTileId>("Tileset.GetTileId", "Get Tile Id", Pure, { "Tileset", "Index" });
    }
}
