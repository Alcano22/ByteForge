using System;

namespace ByteForge;

/// <summary>
/// Functions that are called together. As a public field of a script, it can be set up in the inspector.
/// </summary>
public sealed class ScriptEvent
{
    private Action? _invoke;

    /// <summary>Handlers added by code. Remove them in OnDestroy if the event lives longer than your script.</summary>
    public event Action? Invoked;

    /// <summary>Calls the functions from the inspector first, then the handlers of Invoked.</summary>
    public void Invoke()
    {
        if (_invoke != null)
            _invoke();
        else
            Raise();
    }

    internal void Bind(Action invoke) => _invoke = invoke;

    internal void Raise() => Invoked?.Invoke();
}
