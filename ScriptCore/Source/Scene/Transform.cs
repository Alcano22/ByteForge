using ByteForge.Interop;

namespace ByteForge;

public sealed class Transform : Component
{
    internal Transform(Entity entity)
    {
        Entity = entity;
    }

    /// <summary>World position. Setting it teleports a physics body along.</summary>
    public Vector3 Position
    {
        get => ScriptAPI.Transform_GetPosition(Entity.ID);
        set => ScriptAPI.Transform_SetPosition(Entity.ID, value);
    }

    /// <summary>World rotation. Setting it teleports a physics body along.</summary>
    public Quaternion Rotation
    {
        get => ScriptAPI.Transform_GetRotation3D(Entity.ID);
        set => ScriptAPI.Transform_SetRotation3D(Entity.ID, value);
    }

    /// <summary>
    /// Where the entity is drawn, smooth between physics steps. Use it for cameras that follow a body,
    /// and <see cref="Position"/> for game logic.
    /// </summary>
    public Vector3 RenderPosition => ScriptAPI.Transform_GetRenderPosition(Entity.ID);

    /// <summary>The rotation the entity is drawn with, smooth between physics steps.</summary>
    public Quaternion RenderRotation => ScriptAPI.Transform_GetRenderRotation(Entity.ID);

    /// <summary>World rotation as Euler angles in degrees (X first, then Y, then Z).</summary>
    public Vector3 EulerAngles
    {
        get => Rotation.EulerAngles;
        set => Rotation = Quaternion.Euler(value);
    }

    public Vector3 Scale
    {
        get => ScriptAPI.Transform_GetScale3D(Entity.ID);
        set => ScriptAPI.Transform_SetScale3D(Entity.ID, value);
    }

    public Vector3 LocalPosition
    {
        get => ScriptAPI.Transform_GetLocalPosition(Entity.ID);
        set => ScriptAPI.Transform_SetLocalPosition(Entity.ID, value);
    }

    public Quaternion LocalRotation
    {
        get => ScriptAPI.Transform_GetLocalRotation3D(Entity.ID);
        set => ScriptAPI.Transform_SetLocalRotation3D(Entity.ID, value);
    }

    public Vector3 LocalEulerAngles
    {
        get => LocalRotation.EulerAngles;
        set => LocalRotation = Quaternion.Euler(value);
    }

    public Vector3 LocalScale
    {
        get => ScriptAPI.Transform_GetLocalScale3D(Entity.ID);
        set => ScriptAPI.Transform_SetLocalScale3D(Entity.ID, value);
    }

    /// <summary>The direction the entity looks at; the engine looks down -Z.</summary>
    public Vector3 Forward => Rotation * Vector3.Forward;
    public Vector3 Right => Rotation * Vector3.Right;
    public Vector3 Up => Rotation * Vector3.Up;

    /// <summary>Turns by Euler angles in degrees, around the entity's own axes.</summary>
    public void Rotate(Vector3 degrees) => Rotation = Rotation * Quaternion.Euler(degrees);

    /// <summary>Turns the entity to look at a point.</summary>
    public void LookAt(Vector3 target) => Rotation = Quaternion.LookRotation(target - Position);

    /// <summary>Rotation around Z in radians, for 2D.</summary>
    public float Rotation2D
    {
        get => ScriptAPI.Transform_GetRotation(Entity.ID);
        set => ScriptAPI.Transform_SetRotation(Entity.ID, value);
    }

    public float LocalRotation2D
    {
        get => ScriptAPI.Transform_GetLocalRotation(Entity.ID);
        set => ScriptAPI.Transform_SetLocalRotation(Entity.ID, value);
    }

    /// <summary>Scale in X and Y, for 2D; Z stays as it is.</summary>
    public Vector2 Scale2D
    {
        get => ScriptAPI.Transform_GetScale(Entity.ID);
        set => ScriptAPI.Transform_SetScale(Entity.ID, value);
    }

    public Vector2 LocalScale2D
    {
        get => ScriptAPI.Transform_GetLocalScale(Entity.ID);
        set => ScriptAPI.Transform_SetLocalScale(Entity.ID, value);
    }
}
