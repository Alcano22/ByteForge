#include "Engine/Renderer/TemporalJitter.h"

namespace ByteForge
{
    f32 Halton(u32 index, const u32 base)
    {
        f32 result = 0.0f;
        f32 fraction = 1.0f;
        while (index > 0)
        {
            fraction /= static_cast<f32>(base);
            result += fraction * static_cast<f32>(index % base);
            index /= base;
        }
        return result;
    }

    glm::vec2 GetTemporalJitter(const u64 frame)
    {
        const auto index = static_cast<u32>(frame % JitterSequenceLength) + 1;
        return { Halton(index, 2) - 0.5f, Halton(index, 3) - 0.5f };
    }
}
