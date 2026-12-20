using ByteForge.Interop;

namespace ByteForge;

/// <summary>Needs a Rigidbody2D on the same entity. Changing a value rebuilds the body.</summary>
public sealed class BoxCollider2D : Component
{
    internal BoxCollider2D(Entity entity)
    {
        Entity = entity;
    }

    public Vector2 Offset
    {
        get => ScriptAPI.BoxCollider2D_GetOffset(Entity.ID);
        set => ScriptAPI.BoxCollider2D_SetOffset(Entity.ID, value);
    }

    /// <summary>Before the entity's scale, at least 0.01.</summary>
    public Vector2 Size
    {
        get => ScriptAPI.BoxCollider2D_GetSize(Entity.ID);
        set => ScriptAPI.BoxCollider2D_SetSize(Entity.ID, value);
    }

    public float Density
    {
        get => ScriptAPI.BoxCollider2D_GetDensity(Entity.ID);
        set => ScriptAPI.BoxCollider2D_SetDensity(Entity.ID, value);
    }

    /// <summary>A sensor blocks nothing and only reports what enters it.</summary>
    public bool IsSensor
    {
        get => ScriptAPI.BoxCollider2D_GetIsSensor(Entity.ID);
        set => ScriptAPI.BoxCollider2D_SetIsSensor(Entity.ID, value);
    }
}

/// <summary>Needs a Rigidbody2D on the same entity. Changing a value rebuilds the body.</summary>
public sealed class CircleCollider2D : Component
{
    internal CircleCollider2D(Entity entity)
    {
        Entity = entity;
    }

    public Vector2 Offset
    {
        get => ScriptAPI.CircleCollider2D_GetOffset(Entity.ID);
        set => ScriptAPI.CircleCollider2D_SetOffset(Entity.ID, value);
    }

    /// <summary>Before the entity's scale, at least 0.01.</summary>
    public float Radius
    {
        get => ScriptAPI.CircleCollider2D_GetRadius(Entity.ID);
        set => ScriptAPI.CircleCollider2D_SetRadius(Entity.ID, value);
    }

    public float Density
    {
        get => ScriptAPI.CircleCollider2D_GetDensity(Entity.ID);
        set => ScriptAPI.CircleCollider2D_SetDensity(Entity.ID, value);
    }

    /// <summary>A sensor blocks nothing and only reports what enters it.</summary>
    public bool IsSensor
    {
        get => ScriptAPI.CircleCollider2D_GetIsSensor(Entity.ID);
        set => ScriptAPI.CircleCollider2D_SetIsSensor(Entity.ID, value);
    }
}
