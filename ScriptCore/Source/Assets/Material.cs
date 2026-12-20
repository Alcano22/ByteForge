namespace ByteForge;

public sealed class Material : Asset
{
    internal Material(ulong handle)
        : base(handle) {}

    public override AssetType Type => AssetType.Material;
}
