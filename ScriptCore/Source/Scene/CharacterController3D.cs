using System;
using ByteForge.Interop;

namespace ByteForge;

/// <summary>Which sides of the capsule were blocked during the last Move.</summary>
[Flags]
public enum CollisionFlags
{
    None  = 0,
    Sides = 1,
    Above = 2,
    Below = 4
}

/// <summary>What a Character Controller ran into during Move.</summary>
public readonly struct ControllerHit
{
    /// <summary>The entity with the collider that stopped the controller.</summary>
    public Entity Entity { get; }
    /// <summary>The entity with its Rigidbody3D; a parent when the collider sits on a child.</summary>
    public Entity Body { get; }
    public Vector3 Point { get; }
    public Vector3 Normal { get; }
    /// <summary>The direction the controller tried to move in.</summary>
    public Vector3 MoveDirection { get; }

    private ControllerHit(Entity entity, Entity body, Vector3 point, Vector3 normal, Vector3 moveDirection)
    {
        Entity = entity;
        Body = body;
        Point = point;
        Normal = normal;
        MoveDirection = moveDirection;
    }

    // The engine keeps the hit on the controller while the event runs
    internal static ControllerHit Read(Entity controller, Entity other) => new(
        other,
        new Entity(ScriptAPI.CharacterController3D_GetHitBody(controller.ID)),
        ScriptAPI.CharacterController3D_GetHitPoint(controller.ID),
        ScriptAPI.CharacterController3D_GetHitNormal(controller.ID),
        ScriptAPI.CharacterController3D_GetHitMoveDirection(controller.ID));
}

/// <summary>
/// An upright capsule moved by Move: it slides along walls, climbs steps and walks slopes.
/// Gravity, jumping and speed are up to the script.
/// </summary>
public sealed class CharacterController3D : Component
{
    internal CharacterController3D(Entity entity)
    {
        Entity = entity;
    }

    /// <summary>Moves by this much in world space; multiply by deltaTime for a speed.</summary>
    public CollisionFlags Move(Vector3 displacement)
    {
        ScriptAPI.CharacterController3D_Move(Entity.ID, displacement);
        return CollisionFlags;
    }

    /// <summary>Whether it stood on walkable ground after the last Move.</summary>
    public bool IsGrounded => ScriptAPI.CharacterController3D_IsGrounded(Entity.ID);

    public Vector3 GroundNormal => ScriptAPI.CharacterController3D_GetGroundNormal(Entity.ID);

    /// <summary>How fast it really moved during the last Move, after sliding and stopping.</summary>
    public Vector3 Velocity => ScriptAPI.CharacterController3D_GetVelocity(Entity.ID);

    public CollisionFlags CollisionFlags => (CollisionFlags)ScriptAPI.CharacterController3D_GetCollisionFlags(Entity.ID);
}
