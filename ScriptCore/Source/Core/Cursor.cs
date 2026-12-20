using ByteForge.Interop;

namespace ByteForge;

public enum CursorMode
{
    Normal,
    Hidden,
    /// <summary>Invisible and held in place. Only Input.MouseDelta reports movement.</summary>
    Locked
}

public static class Cursor
{
    /// <summary>In the editor, Escape frees a locked cursor and a click into the game locks it again.</summary>
    public static CursorMode Mode
    {
        get => (CursorMode)ScriptAPI.Cursor_GetMode();
        set => ScriptAPI.Cursor_SetMode((int)value);
    }
}
