#include "Platform/Vulkan/VulkanComputeShader.h"
#include "Platform/Vulkan/VulkanContext.h"
#include "Platform/Vulkan/VulkanShaderCompiler.h"
#include "Renderer/ShaderSource.h"

namespace ByteForge
{
    namespace
    {
        constexpr const char* ComputeEntry = "CSMain";
    }

    VulkanComputeShader::VulkanComputeShader(const ShaderSource& source)
        : m_Compute(VulkanContext::Get().GetDevice(), source, ShaderStage::Compute, ComputeEntry),
          m_MaterialLayout(BuildMaterialLayout(m_Compute.GetReflection())) {}

    ShaderBinaries VulkanComputeShader::Compile(const ShaderSource& source)
    {
        return { .Compute = VulkanShaderCompiler::Get().Compile(source, ShaderStage::Compute, ComputeEntry) };
    }
}
