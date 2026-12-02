using System;
using ByteForge.Interop;

namespace ByteForge;

/// <summary>A tile of a tileset; Tileset is null for an empty cell.</summary>
public readonly record struct Tile(Tileset? Tileset, int Id)
{
    public bool IsEmpty => Tileset == null || Id == 0;
}

public sealed class Tilemap : Component
{
    internal Tilemap(Entity entity)
    {
        Entity = entity;
    }

    public int TileCount => ScriptAPI.Tilemap_GetTileCount(Entity.ID);

    public bool HasTile(Vector2Int cell) => ScriptAPI.Tilemap_HasTile(Entity.ID, cell.X, cell.Y);

    public Tile GetTile(Vector2Int cell) =>
        new(ScriptAPI.Tilemap_GetTileset(Entity.ID, cell.X, cell.Y), ScriptAPI.Tilemap_GetTile(Entity.ID, cell.X, cell.Y));

    public void SetTile(Vector2Int cell, Tileset tileset, int tileId)
    {
        ArgumentNullException.ThrowIfNull(tileset);
        ScriptAPI.Tilemap_SetTile(Entity.ID, cell.X, cell.Y, tileset, tileId);
    }

    /// <summary>An empty tile erases the cell.</summary>
    public void SetTile(Vector2Int cell, Tile tile)
    {
        if (tile.IsEmpty)
            EraseTile(cell);
        else
            SetTile(cell, tile.Tileset!, tile.Id);
    }

    public void EraseTile(Vector2Int cell) => ScriptAPI.Tilemap_EraseTile(Entity.ID, cell.X, cell.Y);

    /// <summary>Both corners are inclusive and may come in any order.</summary>
    public void FillRect(Vector2Int from, Vector2Int to, Tileset tileset, int tileId)
    {
        ArgumentNullException.ThrowIfNull(tileset);
        ScriptAPI.Tilemap_FillRect(Entity.ID, from, to, tileset, tileId);
    }

    public void EraseRect(Vector2Int from, Vector2Int to) => ScriptAPI.Tilemap_EraseRect(Entity.ID, from, to);

    /// <summary>Replaces the connected cells that hold the same tile as start; returns whether anything changed.</summary>
    public bool FloodFill(Vector2Int start, Tileset tileset, int tileId)
    {
        ArgumentNullException.ThrowIfNull(tileset);
        return ScriptAPI.Tilemap_FloodFill(Entity.ID, start.X, start.Y, tileset, tileId);
    }

    public void Clear() => ScriptAPI.Tilemap_Clear(Entity.ID);

    public Vector2Int WorldToCell(Vector2 world) => Vector2Int.FloorToInt(ScriptAPI.Tilemap_WorldToCell(Entity.ID, world));

    /// <summary>World position of the cell's centre.</summary>
    public Vector2 CellToWorld(Vector2Int cell) => ScriptAPI.Tilemap_CellToWorld(Entity.ID, cell.X, cell.Y);
}
