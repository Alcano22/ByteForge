namespace ByteForge;

public sealed class ParticleSystem : Asset
{
    internal ParticleSystem(ulong handle)
        : base(handle) {}

    public override AssetType Type => AssetType.ParticleSystem;
}
