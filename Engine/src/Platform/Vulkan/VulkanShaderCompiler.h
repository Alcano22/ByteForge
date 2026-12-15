#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Renderer/ShaderStage.h"

#include <cstdint>
#include <string>
#include <vector>

namespace ByteForge
{
    struct ShaderSource;

    class VulkanShaderCompiler
    {
    public:
        static VulkanShaderCompiler& Get();

        VulkanShaderCompiler(const VulkanShaderCompiler&) = delete;
        VulkanShaderCompiler& operator=(const VulkanShaderCompiler&) = delete;
        VulkanShaderCompiler(VulkanShaderCompiler&&) = delete;
        VulkanShaderCompiler& operator=(VulkanShaderCompiler&&) = delete;

        [[nodiscard]] std::vector<u32> Compile(const ShaderSource& source, ShaderStage stage,
                                                    const std::string& entryPoint) const;

        [[nodiscard]] static const std::string& GetIdentity();

    private:
        VulkanShaderCompiler();
        ~VulkanShaderCompiler();

    private:
        struct Impl;
        Scope<Impl> m_Impl;
    };
}
