using ByteForge.Interop;

namespace ByteForge;

/// <summary>How a 3D sound fades between its min and max distance; all reach silence at the max distance.</summary>
public enum AudioRolloff
{
    Logarithmic,
    Linear,
    Exponential
}

public sealed class AudioSource : Component
{
    internal AudioSource(Entity entity)
    {
        Entity = entity;
    }

    public bool IsPlaying => ScriptAPI.AudioSource_IsPlaying(Entity.ID);

    public float Volume
    {
        get => ScriptAPI.AudioSource_GetVolume(Entity.ID);
        set => ScriptAPI.AudioSource_SetVolume(Entity.ID, value);
    }

    public float Pitch
    {
        get => ScriptAPI.AudioSource_GetPitch(Entity.ID);
        set => ScriptAPI.AudioSource_SetPitch(Entity.ID, value);
    }

    public bool Loop
    {
        get => ScriptAPI.AudioSource_GetLoop(Entity.ID);
        set => ScriptAPI.AudioSource_SetLoop(Entity.ID, value);
    }

    /// <summary>0 plays the clip as it is (2D), 1 places it at the entity (3D).</summary>
    public float SpatialBlend
    {
        get => ScriptAPI.AudioSource_GetSpatialBlend(Entity.ID);
        set => ScriptAPI.AudioSource_SetSpatialBlend(Entity.ID, value);
    }

    /// <summary>Full volume up to this distance; raising it past MaxDistance raises MaxDistance too.</summary>
    public float MinDistance
    {
        get => ScriptAPI.AudioSource_GetMinDistance(Entity.ID);
        set => ScriptAPI.AudioSource_SetMinDistance(Entity.ID, value);
    }

    /// <summary>Silent from this distance on.</summary>
    public float MaxDistance
    {
        get => ScriptAPI.AudioSource_GetMaxDistance(Entity.ID);
        set => ScriptAPI.AudioSource_SetMaxDistance(Entity.ID, value);
    }

    public AudioRolloff Rolloff
    {
        get => (AudioRolloff)ScriptAPI.AudioSource_GetRolloff(Entity.ID);
        set => ScriptAPI.AudioSource_SetRolloff(Entity.ID, (int)value);
    }

    /// <summary>How strongly motion bends the pitch; 0 turns the Doppler effect off.</summary>
    public float DopplerLevel
    {
        get => ScriptAPI.AudioSource_GetDopplerLevel(Entity.ID);
        set => ScriptAPI.AudioSource_SetDopplerLevel(Entity.ID, value);
    }

    /// <summary>In degrees: 0 pans fully to the source's side, 360 keeps it centered.</summary>
    public float Spread
    {
        get => ScriptAPI.AudioSource_GetSpread(Entity.ID);
        set => ScriptAPI.AudioSource_SetSpread(Entity.ID, value);
    }

    /// <summary>In degrees around the entity's forward (-Z) axis; full volume inside.</summary>
    public float ConeInnerAngle
    {
        get => ScriptAPI.AudioSource_GetConeInnerAngle(Entity.ID);
        set => ScriptAPI.AudioSource_SetConeInnerAngle(Entity.ID, value);
    }

    /// <summary>In degrees; outside it the volume is ConeOuterVolume. 360 turns the cone off.</summary>
    public float ConeOuterAngle
    {
        get => ScriptAPI.AudioSource_GetConeOuterAngle(Entity.ID);
        set => ScriptAPI.AudioSource_SetConeOuterAngle(Entity.ID, value);
    }

    public float ConeOuterVolume
    {
        get => ScriptAPI.AudioSource_GetConeOuterVolume(Entity.ID);
        set => ScriptAPI.AudioSource_SetConeOuterVolume(Entity.ID, value);
    }

    public void Play() => ScriptAPI.AudioSource_Play(Entity.ID);
    public void Stop() => ScriptAPI.AudioSource_Stop(Entity.ID);
}
