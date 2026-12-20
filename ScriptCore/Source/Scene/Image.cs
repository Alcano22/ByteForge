using ByteForge.Interop;

namespace ByteForge;

/// <summary>The image of a UI element.</summary>
public sealed class Image : Component
{
    internal Image(Entity entity)
    {
        Entity = entity;
    }

    /// <summary>The image to show, null for a plain white rectangle.</summary>
    public Sprite? Sprite
    {
        get => ScriptAPI.Image_GetSprite(Entity.ID);
        set => ScriptAPI.Image_SetSprite(Entity.ID, value);
    }

    /// <summary>Red, green, blue and alpha from 0 to 1, multiplied with the sprite.</summary>
    public Vector4 Color
    {
        get => ScriptAPI.Image_GetColor(Entity.ID);
        set => ScriptAPI.Image_SetColor(Entity.ID, value);
    }
}
