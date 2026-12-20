using ByteForge.Interop;

namespace ByteForge;

/// <summary>Screen points are the same as Input.MousePosition: (0, 0) is the upper left corner of the game view.</summary>
public sealed class Camera : Component
{
    internal Camera(Entity entity)
    {
        Entity = entity;
    }

    /// <summary>The camera that draws the game. It searches the scene, so keep it in a field if you need it often.</summary>
    public static Camera? Main
    {
        get
        {
            ulong id = ScriptAPI.Camera_GetPrimary();
            return id != 0 ? new Entity(id).GetComponent<Camera>() : null;
        }
    }

    /// <summary>Half the height of an orthographic view in world units. Smaller values zoom in.</summary>
    public float Size
    {
        get => ScriptAPI.Camera_GetSize(Entity.ID);
        set => ScriptAPI.Camera_SetSize(Entity.ID, value);
    }

    /// <summary>The vertical opening angle of a perspective view in degrees, from 1 to 179.</summary>
    public float FieldOfView
    {
        get => ScriptAPI.Camera_GetFieldOfView(Entity.ID);
        set => ScriptAPI.Camera_SetFieldOfView(Entity.ID, value);
    }

    public Vector4 BackgroundColor
    {
        get => ScriptAPI.Camera_GetBackgroundColor(Entity.ID);
        set => ScriptAPI.Camera_SetBackgroundColor(Entity.ID, value);
    }

    /// <summary>Draws the game with this camera from now on.</summary>
    public void MakeMain() => ScriptAPI.Camera_MakePrimary(Entity.ID);

    /// <summary>Where a world position is on the screen. False if it is behind a perspective camera.</summary>
    public bool WorldToScreen(Vector3 world, out Vector2 point)
    {
        Vector3 result = ScriptAPI.Camera_WorldToScreen(Entity.ID, world);
        point = new Vector2(result.X, result.Y);
        return result.Z > 0f;
    }

    /// <summary>The world position under a screen point, on the plane with the given Z.</summary>
    public Vector2 ScreenToWorld(Vector2 point, float planeZ = 0f) =>
        ScriptAPI.Camera_ScreenToWorld(Entity.ID, point, planeZ);

    /// <summary>The ray from the camera through a screen point, for example for Physics3D.Raycast.</summary>
    public Ray ScreenToRay(Vector2 point) =>
        new(ScriptAPI.Camera_GetRayOrigin(Entity.ID, point), ScriptAPI.Camera_GetRayDirection(Entity.ID, point));
}
