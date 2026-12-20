using ByteForge.Interop;

namespace ByteForge;

/// <summary>Lights sprites with a Sprite Lit material.</summary>
public sealed class Light2D : Component
{
    internal Light2D(Entity entity)
    {
        Entity = entity;
    }

    /// <summary>Red, green and blue, usually from 0 to 1.</summary>
    public Vector3 Color
    {
        get => ScriptAPI.Light2D_GetColor(Entity.ID);
        set => ScriptAPI.Light2D_SetColor(Entity.ID, value);
    }

    public float Intensity
    {
        get => ScriptAPI.Light2D_GetIntensity(Entity.ID);
        set => ScriptAPI.Light2D_SetIntensity(Entity.ID, value);
    }

    /// <summary>How far point and spot lights reach.</summary>
    public float Radius
    {
        get => ScriptAPI.Light2D_GetRadius(Entity.ID);
        set => ScriptAPI.Light2D_SetRadius(Entity.ID, value);
    }

    /// <summary>Full intensity up to here, at most Radius.</summary>
    public float InnerRadius
    {
        get => ScriptAPI.Light2D_GetInnerRadius(Entity.ID);
        set => ScriptAPI.Light2D_SetInnerRadius(Entity.ID, value);
    }

    /// <summary>Full intensity inside this cone of a spot light, in degrees and at most OuterAngle.</summary>
    public float InnerAngle
    {
        get => ScriptAPI.Light2D_GetInnerAngle(Entity.ID);
        set => ScriptAPI.Light2D_SetInnerAngle(Entity.ID, value);
    }

    /// <summary>Where the cone of a spot light ends, in degrees.</summary>
    public float OuterAngle
    {
        get => ScriptAPI.Light2D_GetOuterAngle(Entity.ID);
        set => ScriptAPI.Light2D_SetOuterAngle(Entity.ID, value);
    }
}
