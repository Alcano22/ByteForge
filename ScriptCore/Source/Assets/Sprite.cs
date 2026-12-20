namespace ByteForge;

public sealed class Sprite : Asset
{
    internal Sprite(ulong handle)
        : base(handle) {}

    public override AssetType Type => AssetType.Sprite;
}
