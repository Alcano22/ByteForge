#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Core/Timestep.h"

namespace ByteForge
{
    class SceneTime
    {
    public:
        static constexpr f32 MaxTimeScale = 100.0f;

        void Reset() { *this = SceneTime(); }

        void Advance(const Timestep ts)
        {
            const f32 seconds = ts.GetSeconds();
            m_UnscaledDeltaTime = seconds > 0.0f ? seconds : 0.0f;
            m_DeltaTime = m_UnscaledDeltaTime * m_TimeScale;

            m_UnscaledElapsed += m_UnscaledDeltaTime;
            m_Elapsed += m_DeltaTime;
            ++m_FrameCount;
        }

        void BeginFixedStep(const f32 seconds) { m_FixedDeltaTime = seconds; }
        void EndFixedStep() { m_FixedDeltaTime = 0.0f; }

        [[nodiscard]] f32 GetTimeScale() const { return m_TimeScale; }
        void SetTimeScale(const f32 scale)
        {
            m_TimeScale = scale > 0.0f ? (scale < MaxTimeScale ? scale : MaxTimeScale) : 0.0f;
        }

        [[nodiscard]] f32 GetDeltaTime() const { return m_FixedDeltaTime > 0.0f ? m_FixedDeltaTime : m_DeltaTime; }
        [[nodiscard]] f64 GetElapsed() const { return m_Elapsed; }
        [[nodiscard]] f32 GetUnscaledDeltaTime() const { return m_UnscaledDeltaTime; }
        [[nodiscard]] f64 GetUnscaledElapsed() const { return m_UnscaledElapsed; }
        [[nodiscard]] u64 GetFrameCount() const { return m_FrameCount; }

    private:
        f32 m_DeltaTime = 0.0f;
        f32 m_FixedDeltaTime = 0.0f;
        f64 m_Elapsed = 0.0f;
        f32 m_TimeScale = 1.0f;
        f32 m_UnscaledDeltaTime = 0.0f;
        f64 m_UnscaledElapsed = 0.0f;
        u64 m_FrameCount = 0;
    };
}
