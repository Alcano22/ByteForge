using ByteForge.Interop;

namespace ByteForge;

/// <summary>Where a UI element is and how large it is. Y points up, lengths are in canvas units.</summary>
public sealed class RectTransform : Component
{
    internal RectTransform(Entity entity)
    {
        Entity = entity;
    }

    /// <summary>The distance of the pivot from the anchors.</summary>
    public Vector2 Position
    {
        get => ScriptAPI.RectTransform_GetPosition(Entity.ID);
        set => ScriptAPI.RectTransform_SetPosition(Entity.ID, value);
    }

    /// <summary>
    /// The size of the element. If the anchors are apart, it is added to the space between them,
    /// so zero fills that space exactly.
    /// </summary>
    public Vector2 Size
    {
        get => ScriptAPI.RectTransform_GetSize(Entity.ID);
        set => ScriptAPI.RectTransform_SetSize(Entity.ID, value);
    }

    /// <summary>The lower left anchor inside the parent, from (0, 0) at the lower left to (1, 1) at the upper right.</summary>
    public Vector2 AnchorMin
    {
        get => ScriptAPI.RectTransform_GetAnchorMin(Entity.ID);
        set => ScriptAPI.RectTransform_SetAnchorMin(Entity.ID, value);
    }

    /// <summary>The upper right anchor inside the parent, from (0, 0) at the lower left to (1, 1) at the upper right.</summary>
    public Vector2 AnchorMax
    {
        get => ScriptAPI.RectTransform_GetAnchorMax(Entity.ID);
        set => ScriptAPI.RectTransform_SetAnchorMax(Entity.ID, value);
    }

    /// <summary>The point of the element that Position moves, from (0, 0) at its lower left to (1, 1) at its upper right.</summary>
    public Vector2 Pivot
    {
        get => ScriptAPI.RectTransform_GetPivot(Entity.ID);
        set => ScriptAPI.RectTransform_SetPivot(Entity.ID, value);
    }

    /// <summary>
    /// Moves the pivot to a screen point, as Input.MousePosition and Camera.WorldToScreen return it.
    /// The element must be inside a canvas.
    /// </summary>
    public void MoveToScreen(Vector2 point) => ScriptAPI.RectTransform_MoveToScreen(Entity.ID, point);
}
