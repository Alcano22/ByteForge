using ByteForge.Interop;

namespace ByteForge;

public enum ColliderAxis : byte
{
    X,
    Y,
    Z
}

/// <summary>Belongs to the Rigidbody3D on its entity or a parent. Changing a value rebuilds the body.</summary>
public sealed class BoxCollider3D : Component
{
    internal BoxCollider3D(Entity entity)
    {
        Entity = entity;
    }

    public Vector3 Center
    {
        get => ScriptAPI.BoxCollider3D_GetCenter(Entity.ID);
        set => ScriptAPI.BoxCollider3D_SetCenter(Entity.ID, value);
    }

    /// <summary>Before the entity's scale, at least 0.01.</summary>
    public Vector3 Size
    {
        get => ScriptAPI.BoxCollider3D_GetSize(Entity.ID);
        set => ScriptAPI.BoxCollider3D_SetSize(Entity.ID, value);
    }

    /// <summary>A sensor blocks nothing and only reports what enters it.</summary>
    public bool IsSensor
    {
        get => ScriptAPI.BoxCollider3D_GetIsSensor(Entity.ID);
        set => ScriptAPI.BoxCollider3D_SetIsSensor(Entity.ID, value);
    }
}

/// <summary>Belongs to the Rigidbody3D on its entity or a parent. Changing a value rebuilds the body.</summary>
public sealed class SphereCollider3D : Component
{
    internal SphereCollider3D(Entity entity)
    {
        Entity = entity;
    }

    public Vector3 Center
    {
        get => ScriptAPI.SphereCollider3D_GetCenter(Entity.ID);
        set => ScriptAPI.SphereCollider3D_SetCenter(Entity.ID, value);
    }

    /// <summary>Before the entity's scale, at least 0.01.</summary>
    public float Radius
    {
        get => ScriptAPI.SphereCollider3D_GetRadius(Entity.ID);
        set => ScriptAPI.SphereCollider3D_SetRadius(Entity.ID, value);
    }

    public bool IsSensor
    {
        get => ScriptAPI.SphereCollider3D_GetIsSensor(Entity.ID);
        set => ScriptAPI.SphereCollider3D_SetIsSensor(Entity.ID, value);
    }
}

/// <summary>Belongs to the Rigidbody3D on its entity or a parent. Changing a value rebuilds the body.</summary>
public sealed class CapsuleCollider3D : Component
{
    internal CapsuleCollider3D(Entity entity)
    {
        Entity = entity;
    }

    public Vector3 Center
    {
        get => ScriptAPI.CapsuleCollider3D_GetCenter(Entity.ID);
        set => ScriptAPI.CapsuleCollider3D_SetCenter(Entity.ID, value);
    }

    public float Radius
    {
        get => ScriptAPI.CapsuleCollider3D_GetRadius(Entity.ID);
        set => ScriptAPI.CapsuleCollider3D_SetRadius(Entity.ID, value);
    }

    /// <summary>From end to end, including both rounded caps.</summary>
    public float Height
    {
        get => ScriptAPI.CapsuleCollider3D_GetHeight(Entity.ID);
        set => ScriptAPI.CapsuleCollider3D_SetHeight(Entity.ID, value);
    }

    public ColliderAxis Axis
    {
        get => (ColliderAxis)ScriptAPI.CapsuleCollider3D_GetAxis(Entity.ID);
        set => ScriptAPI.CapsuleCollider3D_SetAxis(Entity.ID, (int)value);
    }

    public bool IsSensor
    {
        get => ScriptAPI.CapsuleCollider3D_GetIsSensor(Entity.ID);
        set => ScriptAPI.CapsuleCollider3D_SetIsSensor(Entity.ID, value);
    }
}

/// <summary>The convex outline of a mesh; works on moving bodies.</summary>
public sealed class ConvexHullCollider3D : Component
{
    internal ConvexHullCollider3D(Entity entity)
    {
        Entity = entity;
    }

    public Mesh? Mesh
    {
        get => ScriptAPI.ConvexHullCollider3D_GetMesh(Entity.ID);
        set => ScriptAPI.ConvexHullCollider3D_SetMesh(Entity.ID, value);
    }

    public bool IsSensor
    {
        get => ScriptAPI.ConvexHullCollider3D_GetIsSensor(Entity.ID);
        set => ScriptAPI.ConvexHullCollider3D_SetIsSensor(Entity.ID, value);
    }
}

/// <summary>The exact triangles of a mesh. Only static bodies use them, others fall back to the convex hull.</summary>
public sealed class MeshCollider3D : Component
{
    internal MeshCollider3D(Entity entity)
    {
        Entity = entity;
    }

    public Mesh? Mesh
    {
        get => ScriptAPI.MeshCollider3D_GetMesh(Entity.ID);
        set => ScriptAPI.MeshCollider3D_SetMesh(Entity.ID, value);
    }

    public bool IsSensor
    {
        get => ScriptAPI.MeshCollider3D_GetIsSensor(Entity.ID);
        set => ScriptAPI.MeshCollider3D_SetIsSensor(Entity.ID, value);
    }
}
