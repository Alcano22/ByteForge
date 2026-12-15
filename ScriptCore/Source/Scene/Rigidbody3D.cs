using ByteForge.Interop;

namespace ByteForge;

public enum RigidbodyType
{
    Static,
    Kinematic,
    Dynamic
}

public sealed class Rigidbody3D : Component
{
    internal Rigidbody3D(Entity entity)
    {
        Entity = entity;
    }

    /// <summary>Changing it rebuilds the body; its velocity is kept.</summary>
    public RigidbodyType BodyType
    {
        get => (RigidbodyType)ScriptAPI.Rigidbody3D_GetBodyType(Entity.ID);
        set => ScriptAPI.Rigidbody3D_SetBodyType(Entity.ID, (int)value);
    }

    /// <summary>In kilograms; only dynamic bodies use it.</summary>
    public float Mass
    {
        get => ScriptAPI.Rigidbody3D_GetMass(Entity.ID);
        set => ScriptAPI.Rigidbody3D_SetMass(Entity.ID, value);
    }

    public float GravityScale
    {
        get => ScriptAPI.Rigidbody3D_GetGravityScale(Entity.ID);
        set => ScriptAPI.Rigidbody3D_SetGravityScale(Entity.ID, value);
    }

    /// <summary>Physics layer from 0 to 31.</summary>
    public int Layer
    {
        get => ScriptAPI.Rigidbody3D_GetLayer(Entity.ID);
        set => ScriptAPI.Rigidbody3D_SetLayer(Entity.ID, value);
    }

    /// <summary>In units per second; only dynamic bodies can be given one.</summary>
    public Vector3 LinearVelocity
    {
        get => ScriptAPI.Rigidbody3D_GetLinearVelocity(Entity.ID);
        set => ScriptAPI.Rigidbody3D_SetLinearVelocity(Entity.ID, value);
    }

    /// <summary>In radians per second around each axis; only dynamic bodies can be given one.</summary>
    public Vector3 AngularVelocity
    {
        get => ScriptAPI.Rigidbody3D_GetAngularVelocity(Entity.ID);
        set => ScriptAPI.Rigidbody3D_SetAngularVelocity(Entity.ID, value);
    }

    /// <summary>Pushes during the next physics step; call it every frame for a steady force.</summary>
    public void ApplyForce(Vector3 force) => ScriptAPI.Rigidbody3D_ApplyForce(Entity.ID, force);

    /// <summary>A force at a world point; off the center of mass it also turns the body.</summary>
    public void ApplyForceAtPosition(Vector3 force, Vector3 position) =>
        ScriptAPI.Rigidbody3D_ApplyForceAtPosition(Entity.ID, force, position);

    /// <summary>An instant change of momentum, like a hit or a jump.</summary>
    public void ApplyImpulse(Vector3 impulse) => ScriptAPI.Rigidbody3D_ApplyImpulse(Entity.ID, impulse);

    public void ApplyTorque(Vector3 torque) => ScriptAPI.Rigidbody3D_ApplyTorque(Entity.ID, torque);

    /// <summary>
    /// Moves a kinematic body there during the next physics step, pushing what is in its way.
    /// Setting Transform.Position teleports instead.
    /// </summary>
    public void MovePosition(Vector3 position) => ScriptAPI.Rigidbody3D_MovePosition(Entity.ID, position);

    /// <summary>Turns a kinematic body during the next physics step.</summary>
    public void MoveRotation(Quaternion rotation) => ScriptAPI.Rigidbody3D_MoveRotation(Entity.ID, rotation);
}
