#pragma once

#include "Engine/Core/Core.h"

#include <glm/glm.hpp>
#include <nlohmann/json_fwd.hpp>

#include <vector>

namespace ByteForge
{
    struct ColorGradientKey
    {
        f32 Time = 0.0f;
        glm::vec4 Color{ 1.0f };

        bool operator==(const ColorGradientKey&) const = default;
    };

    class BYTEFORGE_API ColorGradient
    {
    public:
        ColorGradient();
        explicit ColorGradient(std::vector<ColorGradientKey> keys);

        [[nodiscard]] glm::vec4 Evaluate(f32 time) const;

        [[nodiscard]] const std::vector<ColorGradientKey>& GetKeys() const { return m_Keys; }
        void SetKeys(std::vector<ColorGradientKey> keys);

        bool operator==(const ColorGradient&) const = default;

    private:
        std::vector<ColorGradientKey> m_Keys;
    };

    [[nodiscard]] BYTEFORGE_API nlohmann::json SerializeColorGradient(const ColorGradient& gradient);
    [[nodiscard]] BYTEFORGE_API ColorGradient ParseColorGradient(const nlohmann::json& json);
}
