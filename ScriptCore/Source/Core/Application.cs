using ByteForge.Interop;

namespace ByteForge;

public static class Application
{
    /// <summary>Closes the game after this frame. In the editor it stops play mode.</summary>
    public static void Quit() => ScriptAPI.Application_Quit();
}
