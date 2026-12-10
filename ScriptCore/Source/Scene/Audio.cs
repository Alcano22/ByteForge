using System;
using ByteForge.Interop;

namespace ByteForge;

public static class Audio
{
    public static void PlayOneShot(AudioClip clip)
    {
        ArgumentNullException.ThrowIfNull(clip);
        ScriptAPI.Audio_PlayOneShot(clip);
    }

    /// <summary>Plays the clip once at a point in the world, fully 3D, audible up to 50 units away.</summary>
    public static void PlayClipAtPoint(AudioClip clip, Vector3 position, float volume = 1f)
    {
        ArgumentNullException.ThrowIfNull(clip);
        ScriptAPI.Audio_PlayClipAtPoint(clip, position, volume);
    }
}
