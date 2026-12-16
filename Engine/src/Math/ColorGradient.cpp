#include "Engine/Math/ColorGradient.h"
#include "Math/Keyframes.h"

#include <nlohmann/json.hpp>

#include <span>
#include <utility>

namespace ByteForge
{
    ColorGradient::ColorGradient()
        : m_Keys{ { .Time = 0.0f, .Color = glm::vec4(1.0f) }, { .Time = 1.0f, .Color = glm::vec4(1.0f) } } {}

    ColorGradient::ColorGradient(std::vector<ColorGradientKey> keys) { SetKeys(std::move(keys)); }

    glm::vec4 ColorGradient::Evaluate(const f32 time) const
    {
        return EvaluateLinear(std::span<const ColorGradientKey>(m_Keys), time, &ColorGradientKey::Color);
    }

    void ColorGradient::SetKeys(std::vector<ColorGradientKey> keys)
    {
        if (keys.empty())
            keys.push_back({ .Time = 0.0f, .Color = glm::vec4(1.0f) });

        NormalizeKeyTimes(keys);
        m_Keys = std::move(keys);
    }

    nlohmann::json SerializeColorGradient(const ColorGradient& gradient)
    {
        nlohmann::json keys = nlohmann::json::array();
        for (const ColorGradientKey& key : gradient.GetKeys())
        {
            keys.push_back({
                { "time",  key.Time                                               },
                { "color", { key.Color.r, key.Color.g, key.Color.b, key.Color.a } }
            });
        }
        return keys;
    }

    ColorGradient ParseColorGradient(const nlohmann::json& json)
    {
        if (!json.is_array())
            return {};

        std::vector<ColorGradientKey> keys;
        for (const nlohmann::json& entry : json)
        {
            if (!entry.is_object()) continue;

            const auto time = entry.find("time");
            const auto color = entry.find("color");
            if (time == entry.end() || !time->is_number() || color == entry.end() ||
                !color->is_array() || color->size() != 4)
                continue;

            keys.push_back({
                .Time  = time->get<f32>(),
                .Color = { color->at(0).get<f32>(), color->at(1).get<f32>(),
                           color->at(2).get<f32>(), color->at(3).get<f32>() }
            });
        }
        return ColorGradient(std::move(keys));
    }
}
