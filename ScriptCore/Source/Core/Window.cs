using ByteForge.Interop;

namespace ByteForge;

public static class Window
{
    /// <summary>Borderless fullscreen. Has no effect in the editor.</summary>
    public static bool IsFullscreen
    {
        get => ScriptAPI.Window_IsFullscreen();
        set => ScriptAPI.Window_SetFullscreen(value);
    }
}
