#pragma once

#include "Engine/Core/Core.h"

#include <nlohmann/json_fwd.hpp>

#include <vector>

namespace ByteForge
{
    struct FloatCurveKey
    {
        f32 Time = 0.0f;
        f32 Value = 1.0f;

        bool operator==(const FloatCurveKey&) const = default;
    };

    class BYTEFORGE_API FloatCurve
    {
    public:
        FloatCurve();
        explicit FloatCurve(std::vector<FloatCurveKey> keys);

        [[nodiscard]] f32 Evaluate(f32 time) const;

        [[nodiscard]] const std::vector<FloatCurveKey>& GetKeys() const { return m_Keys; }
        void SetKeys(std::vector<FloatCurveKey> keys);

        bool operator==(const FloatCurve&) const = default;

    private:
        std::vector<FloatCurveKey> m_Keys;
    };

    [[nodiscard]] BYTEFORGE_API nlohmann::json SerializeFloatCurve(const FloatCurve& curve);
    [[nodiscard]] BYTEFORGE_API FloatCurve ParseFloatCurve(const nlohmann::json& json);
}
