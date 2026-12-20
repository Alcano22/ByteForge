using ByteForge.Interop;

namespace ByteForge;

/// <summary>A UI element that can be clicked.</summary>
public sealed class Button : Component
{
    internal Button(Entity entity)
    {
        Entity = entity;
    }

    /// <summary>Invoke clicks the button by code, add handlers with Invoked.</summary>
    public ScriptEvent OnClick => ButtonEvents.Get(Entity.ID);

    /// <summary>Whether the player can click it.</summary>
    public bool Interactable
    {
        get => ScriptAPI.Button_IsInteractable(Entity.ID);
        set => ScriptAPI.Button_SetInteractable(Entity.ID, value);
    }

    public Vector4 NormalColor
    {
        get => ScriptAPI.Button_GetNormalColor(Entity.ID);
        set => ScriptAPI.Button_SetNormalColor(Entity.ID, value);
    }

    public Vector4 HoveredColor
    {
        get => ScriptAPI.Button_GetHoveredColor(Entity.ID);
        set => ScriptAPI.Button_SetHoveredColor(Entity.ID, value);
    }

    public Vector4 PressedColor
    {
        get => ScriptAPI.Button_GetPressedColor(Entity.ID);
        set => ScriptAPI.Button_SetPressedColor(Entity.ID, value);
    }

    public Vector4 DisabledColor
    {
        get => ScriptAPI.Button_GetDisabledColor(Entity.ID);
        set => ScriptAPI.Button_SetDisabledColor(Entity.ID, value);
    }
}
