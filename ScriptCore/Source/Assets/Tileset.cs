using ByteForge.Interop;

namespace ByteForge;

public sealed class Tileset : Asset
{
    internal Tileset(ulong handle)
        : base(handle) {}

    public override AssetType Type => AssetType.Tileset;

    public int TileCount => ScriptAPI.Tileset_GetTileCount(this);

    /// <summary>Id of the tile at a position in the tileset, e.g. to pick a random one.</summary>
    public int GetTileId(int index) => ScriptAPI.Tileset_GetTileId(this, index);
}
