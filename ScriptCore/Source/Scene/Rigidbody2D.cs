using ByteForge.Interop;

namespace ByteForge;

public sealed class Rigidbody2D : Component
{
    internal Rigidbody2D(Entity entity)
    {
        Entity = entity;
    }

    /// <summary>New bodies are Static. Changing it rebuilds the body; its velocity is kept.</summary>
    public RigidbodyType BodyType
    {
        get => (RigidbodyType)ScriptAPI.Rigidbody2D_GetBodyType(Entity.ID);
        set => ScriptAPI.Rigidbody2D_SetBodyType(Entity.ID, (int)value);
    }

    public float GravityScale
    {
        get => ScriptAPI.Rigidbody2D_GetGravityScale(Entity.ID);
        set => ScriptAPI.Rigidbody2D_SetGravityScale(Entity.ID, value);
    }

    /// <summary>Keeps the body from turning, for players and characters.</summary>
    public bool FixedRotation
    {
        get => ScriptAPI.Rigidbody2D_GetFixedRotation(Entity.ID);
        set => ScriptAPI.Rigidbody2D_SetFixedRotation(Entity.ID, value);
    }

    public Vector2 LinearVelocity
    {
        get => ScriptAPI.Rigidbody2D_GetLinearVelocity(Entity.ID);
        set => ScriptAPI.Rigidbody2D_SetLinearVelocity(Entity.ID, value);
    }

    public void ApplyForce(Vector2 force) => ScriptAPI.Rigidbody2D_ApplyForce(Entity.ID, force);
    public void ApplyImpulse(Vector2 impulse) => ScriptAPI.Rigidbody2D_ApplyImpulse(Entity.ID, impulse);
}
