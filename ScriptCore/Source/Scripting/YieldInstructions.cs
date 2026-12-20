using System;

namespace ByteForge;


/// <summary>Something a coroutine can wait for. It can also yield null, a Coroutine or an IEnumerator.</summary>
public abstract class YieldInstruction
{
    private protected YieldInstruction() {}
}

/// <summary>Waits in game time, so it stands still while TimeScale is 0. Can be kept and yielded again.</summary>
public sealed class WaitForSeconds(float seconds) : YieldInstruction
{
    public float Seconds { get; } = seconds;
}

/// <summary>Waits in real time, also while the game is paused with TimeScale 0.</summary>
public sealed class WaitForSecondsRealtime(float seconds) : YieldInstruction
{
    public float Seconds { get; } = seconds;
}

/// <summary>Waits until the condition is true. It is checked once per frame.</summary>
public sealed class WaitUntil(Func<bool> condition) : YieldInstruction
{
    public Func<bool> Condition { get; } = condition ?? throw new ArgumentNullException(nameof(condition));
}

/// <summary>Waits as long as the condition is true. It is checked once per frame.</summary>
public sealed class WaitWhile(Func<bool> condition) : YieldInstruction
{
    public Func<bool> Condition { get; } = condition ?? throw new ArgumentNullException(nameof(condition));
}
