using System;
using ByteForge.Interop;

namespace ByteForge;

public readonly struct RaycastHit
{
    public Entity Entity { get; }
    public Vector2 Point { get; }
    public Vector2 Normal { get; }
    public float Distance { get; }

    internal RaycastHit(Entity entity, Vector2 point, Vector2 normal, float distance)
    {
        Entity = entity;
        Point = point;
        Normal = normal;
        Distance = distance;
    }
}

public static class Physics
{
    public const int AllLayers = -1;

    public static int LayerMask(params int[] layers)
    {
        int mask = 0;
        foreach (int layer in layers)
        {
            if (layer is < 0 or > 31)
                throw new ArgumentOutOfRangeException(nameof(layers), "Physics layers range from 0 to 31.");
            mask |= 1 << layer;
        }
        return mask;
    }

    public static bool Raycast(Vector2 origin, Vector2 direction, float maxDistance,
                               out RaycastHit hit, int layerMask = AllLayers)
    {
        if (ScriptAPI.Physics_QueryRaycast2D(origin, direction, maxDistance, layerMask) == 0)
        {
            hit = default;
            return false;
        }

        Vector3 point = ScriptAPI.Physics_GetHitPoint(0);
        Vector3 normal = ScriptAPI.Physics_GetHitNormal(0);
        hit = new RaycastHit(new Entity(ScriptAPI.Physics_GetHitEntity(0)), new Vector2(point.X, point.Y),
                             new Vector2(normal.X, normal.Y), ScriptAPI.Physics_GetHitDistance(0));
        return true;
    }
}
