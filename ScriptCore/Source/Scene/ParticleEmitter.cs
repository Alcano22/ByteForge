using ByteForge.Interop;

namespace ByteForge;

public sealed class ParticleEmitter : Component
{
    internal ParticleEmitter(Entity entity)
    {
        Entity = entity;
    }

    /// <summary>True from Play until Stop, also while the last particles fade out after StopEmitting.</summary>
    public bool IsPlaying => ScriptAPI.ParticleEmitter_IsPlaying(Entity.ID);

    /// <summary>False after StopEmitting, or once a non-looping system finished its duration.</summary>
    public bool IsEmitting => ScriptAPI.ParticleEmitter_IsEmitting(Entity.ID);

    /// <summary>The effect to play; assigning another one while playing restarts with it.</summary>
    public ParticleSystem? System
    {
        get => ScriptAPI.ParticleEmitter_GetSystem(Entity.ID);
        set => ScriptAPI.ParticleEmitter_SetSystem(Entity.ID, value);
    }

    /// <summary>Starts the effect from the beginning, discarding particles that are still alive.</summary>
    public void Play() => ScriptAPI.ParticleEmitter_Play(Entity.ID);

    /// <summary>Removes all particles at once.</summary>
    public void Stop() => ScriptAPI.ParticleEmitter_Stop(Entity.ID);

    /// <summary>Spawns no more particles; those alive finish their lifetime.</summary>
    public void StopEmitting() => ScriptAPI.ParticleEmitter_StopEmitting(Entity.ID);
}
