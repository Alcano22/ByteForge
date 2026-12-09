using ByteForge.Interop;

namespace ByteForge;

public readonly struct RaycastHit3D
{
    /// <summary>The entity with the collider that was hit.</summary>
    public Entity Entity { get; }
    /// <summary>The entity with the Rigidbody3D; a parent when the collider sits on a child.</summary>
    public Entity Body { get; }
    public Vector3 Point { get; }
    public Vector3 Normal { get; }
    public float Distance { get; }

    internal RaycastHit3D(Entity entity, Entity body, Vector3 point, Vector3 normal, float distance)
    {
        Entity = entity;
        Body = body;
        Point = point;
        Normal = normal;
        Distance = distance;
    }
}

/// <summary>A shape for casts and overlap tests. Capsules stand along their local Y axis, turn them with the rotation.</summary>
public readonly struct QueryShape3D
{
    internal int Kind { get; }
    internal Vector3 Size { get; }

    private QueryShape3D(int kind, Vector3 size)
    {
        Kind = kind;
        Size = size;
    }

    public static QueryShape3D Sphere(float radius) => new(0, new Vector3(radius, 0f, 0f));
    public static QueryShape3D Box(Vector3 halfExtents) => new(1, halfExtents);

    /// <param name="height">Total height including both rounded ends.</param>
    public static QueryShape3D Capsule(float radius, float height) => new(2, new Vector3(radius, height, 0f));
}

/// <summary>
/// 3D physics queries. Sensor colliders are skipped unless hitTriggers is set; rays starting inside a collider
/// do not hit it. ignore skips the whole body of an entity, e.g. the caster itself.
/// </summary>
public static class Physics3D
{
    public static bool Raycast(Vector3 origin, Vector3 direction, float maxDistance, out RaycastHit3D hit,
                               int layerMask = Physics.AllLayers, Entity? ignore = null, bool hitTriggers = false) =>
        ReadFirst(ScriptAPI.Physics3D_QueryRaycast(origin, direction, maxDistance, layerMask, ignore?.ID ?? 0,
                                                   hitTriggers), out hit);

    /// <summary>Every hit along the ray, nearest first.</summary>
    public static RaycastHit3D[] RaycastAll(Vector3 origin, Vector3 direction, float maxDistance,
                                            int layerMask = Physics.AllLayers, Entity? ignore = null,
                                            bool hitTriggers = false) =>
        ReadAll(ScriptAPI.Physics3D_QueryRaycastAll(origin, direction, maxDistance, layerMask, ignore?.ID ?? 0,
                                                    hitTriggers));

    /// <summary>Sweeps the shape along the direction; a collider it already overlaps is hit at distance 0.</summary>
    public static bool ShapeCast(QueryShape3D shape, Vector3 origin, Quaternion rotation, Vector3 direction,
                                 float maxDistance, out RaycastHit3D hit, int layerMask = Physics.AllLayers,
                                 Entity? ignore = null, bool hitTriggers = false) =>
        ReadFirst(ScriptAPI.Physics3D_QueryShapeCast(shape.Kind, shape.Size, rotation, origin, direction, maxDistance,
                                                     layerMask, ignore?.ID ?? 0, hitTriggers), out hit);

    public static bool SphereCast(Vector3 origin, float radius, Vector3 direction, float maxDistance,
                                  out RaycastHit3D hit, int layerMask = Physics.AllLayers, Entity? ignore = null,
                                  bool hitTriggers = false) =>
        ShapeCast(QueryShape3D.Sphere(radius), origin, Quaternion.Identity, direction, maxDistance, out hit,
                  layerMask, ignore, hitTriggers);

    /// <summary>The entities whose colliders overlap the shape, each once.</summary>
    public static Entity[] Overlap(QueryShape3D shape, Vector3 position, Quaternion rotation,
                                   int layerMask = Physics.AllLayers, Entity? ignore = null, bool hitTriggers = false)
    {
        int count = ScriptAPI.Physics3D_QueryOverlap(shape.Kind, shape.Size, rotation, position, layerMask,
                                                     ignore?.ID ?? 0, hitTriggers);
        var entities = new Entity[count];
        for (int i = 0; i < count; i++)
            entities[i] = new Entity(ScriptAPI.Physics_GetHitEntity(i));
        return entities;
    }

    public static Entity[] OverlapSphere(Vector3 position, float radius, int layerMask = Physics.AllLayers,
                                         Entity? ignore = null, bool hitTriggers = false) =>
        Overlap(QueryShape3D.Sphere(radius), position, Quaternion.Identity, layerMask, ignore, hitTriggers);

    private static bool ReadFirst(int count, out RaycastHit3D hit)
    {
        hit = count > 0 ? ReadHit(0) : default;
        return count > 0;
    }

    private static RaycastHit3D[] ReadAll(int count)
    {
        var hits = new RaycastHit3D[count];
        for (int i = 0; i < count; i++)
            hits[i] = ReadHit(i);
        return hits;
    }

    private static RaycastHit3D ReadHit(int index) => new(
        new Entity(ScriptAPI.Physics_GetHitEntity(index)),
        new Entity(ScriptAPI.Physics_GetHitBody(index)),
        ScriptAPI.Physics_GetHitPoint(index),
        ScriptAPI.Physics_GetHitNormal(index),
        ScriptAPI.Physics_GetHitDistance(index));
}
