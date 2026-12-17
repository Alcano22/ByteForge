#pragma once

#include "Engine/Core/Core.h"

#include <glm/glm.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>

namespace ByteForge
{
    [[nodiscard]] inline f32 ReadFinite(const nlohmann::json& json, const char* key, const f32 fallback, const f32 min)
    {
        const auto it = json.find(key);
        const f32 value = it != json.end() && it->is_number() ? it->get<f32>() : fallback;
        return std::isfinite(value) ? std::max(value, min) : fallback;
    }

    [[nodiscard]] inline f32 ReadNonNegative(const nlohmann::json& json, const char* key, const f32 fallback)
    {
        return ReadFinite(json, key, fallback, 0.0f);
    }

    [[nodiscard]] inline glm::vec2 Vec2Or(const nlohmann::json& json, const char* key, const glm::vec2& fallback)
    {
        const auto it = json.find(key);
        if (it == json.end() || !it->is_array() || it->size() != 2 || !(*it)[0].is_number() || !(*it)[1].is_number())
            return fallback;

        return { (*it)[0].get<f32>(), (*it)[1].get<f32>() };
    }
}
