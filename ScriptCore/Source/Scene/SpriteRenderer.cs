using ByteForge.Interop;

namespace ByteForge;

public sealed class SpriteRenderer : Component
{
    internal SpriteRenderer(Entity entity)
    {
        Entity = entity;
    }

    public int SortingLayer
    {
        get => ScriptAPI.SpriteRenderer_GetSortingLayer(Entity.ID);
        set => ScriptAPI.SpriteRenderer_SetSortingLayer(Entity.ID, value);
    }

    /// <summary>The image to show, null for a plain white square. A playing Animator replaces it every frame.</summary>
    public Sprite? Sprite
    {
        get => ScriptAPI.SpriteRenderer_GetSprite(Entity.ID);
        set => ScriptAPI.SpriteRenderer_SetSprite(Entity.ID, value);
    }

    /// <summary>Red, green, blue and alpha from 0 to 1, multiplied with the sprite.</summary>
    public Vector4 Color
    {
        get => ScriptAPI.SpriteRenderer_GetColor(Entity.ID);
        set => ScriptAPI.SpriteRenderer_SetColor(Entity.ID, value);
    }

    /// <summary>Mirrors the sprite horizontally around its pivot.</summary>
    public bool FlipX
    {
        get => ScriptAPI.SpriteRenderer_GetFlipX(Entity.ID);
        set => ScriptAPI.SpriteRenderer_SetFlipX(Entity.ID, value);
    }

    /// <summary>Mirrors the sprite vertically around its pivot.</summary>
    public bool FlipY
    {
        get => ScriptAPI.SpriteRenderer_GetFlipY(Entity.ID);
        set => ScriptAPI.SpriteRenderer_SetFlipY(Entity.ID, value);
    }
}
