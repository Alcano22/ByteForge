using System.Collections.Generic;

namespace ByteForge.Interop;

/// <summary>One click event per button, shared by every Button object of the same entity.</summary>
internal static class ButtonEvents
{
    private static readonly Dictionary<ulong, ScriptEvent> s_Events = new();

    internal static ScriptEvent Get(ulong entity)
    {
        if (!s_Events.TryGetValue(entity, out ScriptEvent? clicked))
        {
            clicked = new ScriptEvent();
            clicked.Bind(() => ScriptAPI.Button_Click(entity));
            s_Events[entity] = clicked;
        }
        return clicked;
    }

    internal static void Raise(ulong entity)
    {
        if (s_Events.TryGetValue(entity, out ScriptEvent? clicked))
            clicked.Raise();
    }

    internal static void Clear() => s_Events.Clear();
}
