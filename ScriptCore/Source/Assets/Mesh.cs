namespace ByteForge;

public sealed class Mesh : Asset
{
    internal Mesh(ulong handle)
        : base(handle) {}

    public override AssetType Type => AssetType.Mesh;
}
