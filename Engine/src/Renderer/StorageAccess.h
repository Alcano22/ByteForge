#pragma once

#include "Engine/Core/Core.h"

#include <limits>
#include <span>

namespace ByteForge
{
    struct StorageAccessState
    {
        static constexpr u64 NeverUsed = std::numeric_limits<u64>::max();

        bool PendingWrite = false;
        bool ReadByCompute = false;
        bool ReadByGraphics = false;
        u64 LastUseFrame = NeverUsed;

        [[nodiscard]] bool IsInFlight(const u64 frame, const u32 framesInFlight) const
        {
            return LastUseFrame != NeverUsed && frame - LastUseFrame <= framesInFlight;
        }
    };

    struct StorageUse
    {
        StorageAccessState* State = nullptr;
        bool Write = false;
    };

    struct ComputeHazards
    {
        bool AfterComputeWrite = false;
        bool AfterComputeRead = false;
        bool AfterGraphicsRead = false;

        [[nodiscard]] bool Any() const { return AfterComputeWrite || AfterComputeRead || AfterGraphicsRead; }
    };

    [[nodiscard]] inline ComputeHazards FindComputeHazards(const std::span<const StorageUse> uses)
    {
        ComputeHazards hazards;
        for (const StorageUse& use : uses)
        {
            hazards.AfterComputeWrite |= use.State->PendingWrite;
            if (!use.Write) continue;

            hazards.AfterComputeRead |= use.State->ReadByCompute;
            hazards.AfterGraphicsRead |= use.State->ReadByGraphics;
        }
        return hazards;
    }

    inline bool RecordComputeUses(const std::span<const StorageUse> uses, const bool synchronized, const u64 frame)
    {
        bool wrote = false;
        for (const StorageUse& use : uses)
        {
            StorageAccessState& state = *use.State;
            state.LastUseFrame = frame;

            if (use.Write)
            {
                state = { .PendingWrite = true, .LastUseFrame = frame };
                wrote = true;
                continue;
            }

            if (synchronized)
                state.PendingWrite = false;
            state.ReadByCompute = true;
        }
        return wrote;
    }

    inline void RecordGraphicsRead(StorageAccessState& state, const u64 frame)
    {
        state.ReadByGraphics = true;
        state.LastUseFrame = frame;
    }
}
