using System;
using System.Collections;
using System.Collections.Generic;
using ByteForge.Interop;

namespace ByteForge;

/// <summary>The coroutines of one script.</summary>
internal sealed class CoroutineRunner
{
    private readonly List<Coroutine> m_Coroutines = [];
    private bool m_Updating;

    public Coroutine Start(IEnumerator routine)
    {
        var coroutine = new Coroutine(routine);
        m_Coroutines.Add(coroutine);

        try
        {
            coroutine.Resume(Time.FrameCount);
        } catch
        {
            coroutine.Stop();
            throw;
        }
        return coroutine;
    }

    public void Update(float deltaTime)
    {
        if (m_Coroutines.Count == 0) return;

        int frame = Time.FrameCount;
        float unscaledDeltaTime = Time.UnscaledDeltaTime;

        m_Updating = true;
        try
        {
            for (int i = 0; i < m_Coroutines.Count; i++)
            {
                Coroutine coroutine = m_Coroutines[i];
                try
                {
                    coroutine.Update(frame, deltaTime, unscaledDeltaTime);
                } catch (Exception e)
                {
                    coroutine.Stop();
                    Native.ReportException(e);
                }
            }
        } finally
        {
            m_Updating = false;
        }

        m_Coroutines.RemoveAll(static coroutine => !coroutine.IsRunning);
    }

    public void StopAll()
    {
        foreach (Coroutine coroutine in m_Coroutines)
            coroutine.Stop();

        if (!m_Updating)
            m_Coroutines.Clear();
    }
}
