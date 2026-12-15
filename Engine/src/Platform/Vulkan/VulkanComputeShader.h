#pragma once

#include "Engine/Renderer/Shader.h"
#include "Platform/Vulkan/VulkanShader.h"
#include "Platform/Vulkan/VulkanShaderReflection.h"

#include <vulkan/vulkan.h>

#include <array>
#include <string>

namespace ByteForge
{
    struct ShaderSource;

    class VulkanComputeShader : public Shader
    {
    public:
        explicit VulkanComputeShader(const ShaderSource& source);

        [[nodiscard]] static ShaderBinaries Compile(const ShaderSource& source);

        [[nodiscard]] VkShaderModule GetModule() const { return m_Compute.GetHandle(); }
        [[nodiscard]] const std::string& GetEntryPoint() const { return m_Compute.GetEntryPoint(); }
        [[nodiscard]] const ShaderReflection& GetReflection() const { return m_Compute.GetReflection(); }
        [[nodiscard]] const std::array<u32, 3>& GetWorkgroupSize() const { return GetReflection().WorkgroupSize; }

        [[nodiscard]] const ShaderMaterialLayout& GetMaterialLayout() const override { return m_MaterialLayout; }
        [[nodiscard]] ShaderKind GetKind() const override { return ShaderKind::Compute; }

    private:
        VulkanShader m_Compute;
        ShaderMaterialLayout m_MaterialLayout;
    };
}
