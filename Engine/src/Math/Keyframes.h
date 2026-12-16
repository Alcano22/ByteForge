#pragma once

#include "Engine/Core/Core.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <span>

namespace ByteForge
{
    template<typename TKey, typename TValue>
    [[nodiscard]] TValue EvaluateLinear(const std::span<const TKey> keys, f32 time, TValue TKey::* value)
    {
        if (keys.empty())
            return TValue{};

        if (!std::isfinite(time))
            time = 0.0f;

        if (time <= keys.front().Time)
            return keys.front().*value;
        if (time >= keys.back().Time)
            return keys.back().*value;

        const auto upper = std::ranges::upper_bound(keys, time, {}, &TKey::Time);

        const TKey& next = *upper;
        const TKey& previous = *std::prev(upper);

        const f32 span = next.Time - previous.Time;
        const f32 t = span > 0.0f ? (time - previous.Time) / span : 0.0f;
        return glm::mix(previous.*value, next.*value, t);
    }

    template<typename TKey>
    void NormalizeKeyTimes(std::vector<TKey>& keys)
    {
        for (TKey& key : keys)
            key.Time = std::isfinite(key.Time) ? std::clamp(key.Time, 0.0f, 1.0f) : 0.0f;

        std::ranges::stable_sort(keys, {}, &TKey::Time);
    }
}
