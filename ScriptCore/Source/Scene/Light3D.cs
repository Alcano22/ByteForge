using ByteForge.Interop;

namespace ByteForge;

/// <summary>Lights meshes.</summary>
public sealed class Light3D : Component
{
    internal Light3D(Entity entity)
    {
        Entity = entity;
    }

    /// <summary>Red, green and blue, usually from 0 to 1.</summary>
    public Vector3 Color
    {
        get => ScriptAPI.Light3D_GetColor(Entity.ID);
        set => ScriptAPI.Light3D_SetColor(Entity.ID, value);
    }

    public float Intensity
    {
        get => ScriptAPI.Light3D_GetIntensity(Entity.ID);
        set => ScriptAPI.Light3D_SetIntensity(Entity.ID, value);
    }

    /// <summary>How far point and spot lights reach. Directional lights ignore it.</summary>
    public float Range
    {
        get => ScriptAPI.Light3D_GetRange(Entity.ID);
        set => ScriptAPI.Light3D_SetRange(Entity.ID, value);
    }

    public bool CastShadows
    {
        get => ScriptAPI.Light3D_GetCastShadows(Entity.ID);
        set => ScriptAPI.Light3D_SetCastShadows(Entity.ID, value);
    }

    /// <summary>Full intensity inside this cone of a spot light, in degrees and at most OuterAngle.</summary>
    public float InnerAngle
    {
        get => ScriptAPI.Light3D_GetInnerAngle(Entity.ID);
        set => ScriptAPI.Light3D_SetInnerAngle(Entity.ID, value);
    }

    /// <summary>Where the cone of a spot light ends, in degrees.</summary>
    public float OuterAngle
    {
        get => ScriptAPI.Light3D_GetOuterAngle(Entity.ID);
        set => ScriptAPI.Light3D_SetOuterAngle(Entity.ID, value);
    }
}
