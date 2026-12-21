using System;
using System.Collections;

namespace ByteForge;

public abstract class ScriptBehaviour : Component
{
    internal ulong ScriptID { get; set; }
    private CoroutineRunner? m_Coroutines;

    protected virtual void OnCreate() {}
    protected virtual void OnDestroy() {}

    protected virtual void OnEnable() {}
    protected virtual void OnDisable() {}

    protected virtual void OnUpdate(float deltaTime) {}
    protected virtual void OnFixedUpdate(float deltaTime) {}
    protected virtual void OnLateUpdate(float deltaTime) {}

    protected virtual void OnSensorEnter(Entity other) {}
    protected virtual void OnSensorExit(Entity other) {}
    protected virtual void OnCollisionEnter(Entity other) {}
    protected virtual void OnCollisionExit(Entity other) {}

    protected virtual void OnControllerHit(ControllerHit hit) {}

    /// <summary>
    /// Runs the routine up to its first yield right away, then once per frame after OnUpdate.
    /// All coroutines of a script end when it is disabled, removed or destroyed.
    /// </summary>
    public Coroutine StartCoroutine(IEnumerator routine)
    {
        ArgumentNullException.ThrowIfNull(routine);

        m_Coroutines ??= new CoroutineRunner();
        return m_Coroutines.Start(routine);
    }

    public void StopCoroutine(Coroutine? coroutine) => coroutine?.Stop();

    public void StopAllCoroutines() => m_Coroutines?.StopAll();

    /// <summary>Calls the action once after the given seconds. Stop the returned coroutine to cancel it.</summary>
    public Coroutine After(float seconds, Action action, bool realtime = false)
    {
        ArgumentNullException.ThrowIfNull(action);
        return StartCoroutine(RunAfter(seconds, action, realtime));
    }

    /// <summary>
    /// Calls the action every interval, the first time after one interval, until the returned coroutine is
    /// stopped. Without drift; if the interval is shorter than a frame, it is called several times per frame.
    /// </summary>
    public Coroutine Every(float interval, Action action, bool realtime = false)
    {
        ArgumentNullException.ThrowIfNull(action);
        if (!(interval > 0.0f))
            throw new ArgumentOutOfRangeException(nameof(interval), "The interval must be greater than 0");

        return StartCoroutine(RunEvery(interval, action, realtime));
    }

    private static IEnumerator RunAfter(float seconds, Action action, bool realtime)
    {
        yield return realtime ? new WaitForSecondsRealtime(seconds) : (YieldInstruction)new WaitForSeconds(seconds);
        action();
    }

    private static IEnumerator RunEvery(float interval, Action action, bool realtime)
    {
        float time = 0.0f;
        while (true)
        {
            yield return null;

            // The leftover time is kept, so the calls do not drift.
            time += realtime ? Time.UnscaledDeltaTime : Time.DeltaTime;
            while (time >= interval)
            {
                time -= interval;
                action();
            }
        }
    }

    internal void InvokeCreate() => OnCreate();

    internal void InvokeDestroy()
    {
        try
        {
            OnDestroy();
        } finally
        {
            StopAllCoroutines();
        }
    }

    internal void InvokeEnable() => OnEnable();

    internal void InvokeDisable()
    {
        try
        {
            OnDisable();
        } finally
        {
            StopAllCoroutines();
        }
    }

    internal void InvokeUpdate(float deltaTime)
    {
        try
        {
            OnUpdate(deltaTime);
        } finally
        {
            m_Coroutines?.Update(deltaTime);
        }
    }
    
    internal void InvokeFixedUpdate(float deltaTime) => OnFixedUpdate(deltaTime);
    internal void InvokeLateUpdate(float deltaTime) => OnLateUpdate(deltaTime);

    internal void InvokeContact(int contact, Entity other)
    {
        switch (contact)
        {
            case 0: OnSensorEnter(other);                               break;
            case 1: OnSensorExit(other);                                break;
            case 2: OnCollisionEnter(other);                            break;
            case 3: OnCollisionExit(other);                             break;
            case 4: OnControllerHit(ControllerHit.Read(Entity, other)); break;
        }
    }
}
