using ByteForge.Interop;

namespace ByteForge;

public static class Time
{
    /// <summary>Seconds since the last frame, multiplied with TimeScale. The same value OnUpdate gets.</summary>
    public static float DeltaTime => ScriptAPI.Time_DeltaTime();

    /// <summary>Scaled seconds since the scene started.</summary>
    public static float Elapsed => ScriptAPI.Time_Elapsed();

    /// <summary>Real seconds since the last frame, also while the game is paused with TimeScale 0.</summary>
    public static float UnscaledDeltaTime => ScriptAPI.Time_UnscaledDeltaTime();

    /// <summary>Real seconds since the scene started.</summary>
    public static float UnscaledElapsed => ScriptAPI.Time_UnscaledElapsed();

    public static int FrameCount => ScriptAPI.Time_FrameCount();

    /// <summary>
    /// How fast the game runs: 1 is normal, 0.5 half speed, 0 stops it. Takes effect in the next frame
    /// and goes back to 1 when a scene is loaded. Sounds keep playing at normal speed.
    /// </summary>
    public static float TimeScale
    {
        get => ScriptAPI.Time_GetTimeScale();
        set => ScriptAPI.Time_SetTimeScale(value);
    }
}
