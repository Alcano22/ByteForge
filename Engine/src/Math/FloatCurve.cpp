#include "Engine/Math/FloatCurve.h"
#include "Math/Keyframes.h"

#include <nlohmann/json.hpp>

#include <cmath>
#include <span>
#include <utility>

namespace ByteForge
{
    FloatCurve::FloatCurve()
        : m_Keys{ { .Time = 0.0f, .Value = 1.0f }, { .Time = 1.0f, .Value = 1.0f } } {}

    FloatCurve::FloatCurve(std::vector<FloatCurveKey> keys) { SetKeys(std::move(keys)); }

    f32 FloatCurve::Evaluate(const f32 time) const
    {
        return EvaluateLinear(std::span<const FloatCurveKey>(m_Keys), time, &FloatCurveKey::Value);
    }

    void FloatCurve::SetKeys(std::vector<FloatCurveKey> keys)
    {
        if (keys.empty())
            keys.push_back({ .Time = 0.0f, .Value = 1.0f });

        for (FloatCurveKey& key : keys)
        {
            if (!std::isfinite(key.Value))
                key.Value = 0.0f;
        }

        NormalizeKeyTimes(keys);
        m_Keys = std::move(keys);
    }

    nlohmann::json SerializeFloatCurve(const FloatCurve& curve)
    {
        nlohmann::json keys = nlohmann::json::array();
        for (const FloatCurveKey& key : curve.GetKeys())
            keys.push_back({ { "time", key.Time }, { "value", key.Value } });
        return keys;
    }

    FloatCurve ParseFloatCurve(const nlohmann::json& json)
    {
        if (!json.is_array())
            return {};

        std::vector<FloatCurveKey> keys;
        for (const nlohmann::json& entry : json)
        {
            if (!entry.is_object()) continue;

            const auto time = entry.find("time");
            const auto value = entry.find("value");
            if (time == entry.end() || !time->is_number() || value == entry.end() || !value->is_number())
                continue;

            keys.push_back({ .Time = time->get<f32>(), .Value = value->get<f32>() });
        }
        return FloatCurve(std::move(keys));
    }
}
