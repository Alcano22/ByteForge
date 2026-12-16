#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Assets/ParticleSystem.h"

#include <algorithm>
#include <cmath>

namespace ByteForge
{
    inline constexpr u32 MaxEmissionCyclesPerStep = 16;

    struct EmissionState
    {
        f32 Time = 0.0f;
        f32 Accumulator = 0.0f;
        bool Emitting = true;
    };

    [[nodiscard]] inline u32 AdvanceEmission(EmissionState& state, const ParticleSystemData& data, const f32 dt)
    {
        if (!state.Emitting || !(dt > 0.0f))
            return 0;

        u64 count = 0;

        const f32 active = data.Looping ? dt : std::clamp(data.Duration - state.Time, 0.0f, dt);
        state.Accumulator += active * data.RateOverTime;
        const f32 whole = std::floor(state.Accumulator);
        state.Accumulator -= whole;
        count += static_cast<u64>(whole);

        f32 start = state.Time;
        f32 end = state.Time + dt;
        u32 cycle = 0;
        for (; cycle < MaxEmissionCyclesPerStep; ++cycle)
        {
            const bool reachesEnd = end >= data.Duration;
            const f32 cycleEnd = std::min(end, data.Duration);

            for (const ParticleBurst& burst : data.Bursts)
            {
                const bool inside = burst.Time >= start &&
                                    (burst.Time < cycleEnd || (reachesEnd && burst.Time == data.Duration));
                if (inside)
                    count += burst.Count;
            }

            if (!reachesEnd)
            {
                state.Time = end;
                break;
            }

            if (!data.Looping)
            {
                state.Time = data.Duration;
                state.Emitting = false;
                break;
            }

            start = 0.0f;
            end -= data.Duration;
            state.Time = end;
        }

        if (cycle == MaxEmissionCyclesPerStep)
            state.Time = std::fmod(end, data.Duration);

        return static_cast<u32>(std::min<u64>(count, data.MaxParticles));
    }
}
