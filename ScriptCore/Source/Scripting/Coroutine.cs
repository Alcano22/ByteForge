using System;
using System.Collections;
using System.Collections.Generic;

namespace ByteForge;

/// <summary>A running coroutine. Another coroutine can yield it to wait until it ends.</summary>
public sealed class Coroutine
{
    private readonly Stack<IEnumerator> m_Routines = new();

    private int m_WaitFrame;
    private float m_Remaining;
    private bool m_Realtime;
    private Func<bool>? m_Until;
    private Coroutine? m_Awaited;

    internal Coroutine(IEnumerator routine)
    {
        m_Routines.Push(routine);
    }

    /// <summary>False once the coroutine has finished, failed or was stopped.</summary>
    public bool IsRunning { get; private set; } = true;

    public void Stop()
    {
        IsRunning = false;
        m_Routines.Clear();
        m_Until = null;
        m_Awaited = null;
    }

    /// <summary>Called once per frame. Goes on when the current wait is over.</summary>
    internal void Update(int frame, float deltaTime, float unscaledDeltaTime)
    {
        if (!IsRunning || frame <= m_WaitFrame) return;

        if (m_Remaining > 0.0f)
        {
            m_Remaining -= m_Realtime ? unscaledDeltaTime : deltaTime;
            if (m_Remaining > 0.0f) return;
        }

        if (m_Until != null)
        {
            if (!m_Until()) return;
            m_Until = null;
        }

        if (m_Awaited != null)
        {
            if (m_Awaited.IsRunning) return;
            m_Awaited = null;
        }

        Resume(frame);
    }

    /// <summary>Runs the routine up to its next wait.</summary>
    internal void Resume(int frame)
    {
        while (IsRunning)
        {
            if (!m_Routines.TryPeek(out IEnumerator? routine))
            {
                IsRunning = false;
                return;
            }

            bool hasNext = routine.MoveNext();

            if (!IsRunning) return;

            if (!hasNext)
            {
                m_Routines.Pop();
                continue;
            }

            if (Wait(routine.Current, frame)) return;
        }
    }

    /// <summary>Returns false if the coroutine goes on right away.</summary>
    private bool Wait(object? instruction, int frame)
    {
        m_WaitFrame = frame;
        m_Remaining = 0.0f;

        switch (instruction)
        {
            case null:
                return true;

            case WaitForSeconds wait:
                m_Remaining = wait.Seconds;
                m_Realtime = false;
                return true;

            case WaitForSecondsRealtime wait:
                m_Remaining = wait.Seconds;
                m_Realtime = true;
                return true;

            case WaitUntil wait:
                m_Until = wait.Condition;
                return true;

            case WaitWhile wait:
                m_Until = () => !wait.Condition();
                return true;

            case Coroutine other when other == this:
                throw new InvalidOperationException("A coroutine cannot wait for itself");

            case Coroutine other:
                m_Awaited = other;
                return true;

            case IEnumerator nested:
                m_Routines.Push(nested);
                return false;

            default:
                throw new InvalidOperationException(
                    $"A coroutine cannot wait for a {instruction.GetType().Name}; " +
                    "yield null, a Wait object, a Coroutine or an IEnumerator");
        }
    }
}
