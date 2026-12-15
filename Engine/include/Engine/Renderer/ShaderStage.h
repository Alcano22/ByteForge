#pragma once

#include <span>

namespace ByteForge
{
    enum class ShaderStage { Vertex, Fragment, Compute };

    enum class ShaderKind { Graphics, Compute };

    [[nodiscard]] inline std::span<const ShaderStage> StagesOf(const ShaderKind kind)
    {
        static constexpr ShaderStage GraphicsStages[]{ ShaderStage::Vertex, ShaderStage::Fragment };
        static constexpr ShaderStage ComputeStages[]{ ShaderStage::Compute };

        if (kind == ShaderKind::Compute)
            return ComputeStages;
        return GraphicsStages;
    }

    [[nodiscard]] inline const char* StageExtension(const ShaderStage stage)
    {
        switch (stage)
        {
            case ShaderStage::Vertex:   return "vs";
            case ShaderStage::Fragment: return "ps";
            case ShaderStage::Compute:  return "cs";
        }
        return "";
    }
}
