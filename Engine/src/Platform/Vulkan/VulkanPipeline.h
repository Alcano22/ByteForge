#pragma once

#include "Engine/Core/NonCopyable.h"
#include "Engine/Renderer/Pipeline.h"
#include "Platform/Vulkan/VulkanShaderReflection.h"

#include <vulkan/vulkan.h>

#include <array>
#include <vector>

namespace ByteForge
{
    class VulkanDevice;
    class VulkanShaderProgram;
    class VulkanComputeShader;
    class VulkanDescriptorSetLayout;
    struct ReflectedPushConstants;

    class VulkanPipeline : public Pipeline, NonCopyable
    {
    public:
        explicit VulkanPipeline(const PipelineSpec& spec);
        explicit VulkanPipeline(const ComputePipelineSpec& spec);
        ~VulkanPipeline() override;

        [[nodiscard]] VkPipeline GetHandle() const { return m_Pipeline; }
        [[nodiscard]] VkPipelineLayout GetLayoutHandle() const { return m_PipelineLayout; }

        [[nodiscard]] VkDescriptorSetLayout GetMaterialSetLayout() const;
        [[nodiscard]] const std::vector<ReflectedDescriptorBinding>& GetMaterialBindings() const
        {
            return m_MaterialBindings;
        }

        [[nodiscard]] VkShaderStageFlags GetPushConstantStages() const { return m_PushConstantStages; }
        [[nodiscard]] u32 GetPushConstantSize() const { return m_PushConstantSize; }
        [[nodiscard]] const std::vector<VkFormat>& GetColorFormats() const { return m_ColorFormats; }
        [[nodiscard]] VkFormat GetDepthFormat() const { return m_DepthFormat; }

        [[nodiscard]] ShaderKind GetKind() const override
        {
            return m_BindPoint == VK_PIPELINE_BIND_POINT_COMPUTE ? ShaderKind::Compute : ShaderKind::Graphics;
        }

        [[nodiscard]] std::array<u32, 3> GetWorkgroupSize() const override { return m_WorkgroupSize; }

        [[nodiscard]] VkPipelineBindPoint GetBindPoint() const { return m_BindPoint; }

    private:
        void CreateMaterialSetLayout(const ShaderReflection& reflection);
        void CreatePipelineLayout(const ReflectedPushConstants& pushConstants);
        void CreatePipeline(const PipelineSpec& spec, const VulkanShaderProgram& shader);
        void CreateComputePipeline(const VulkanComputeShader& shader);

    private:
        const VulkanDevice& m_Device;

        Scope<VulkanDescriptorSetLayout> m_MaterialSetLayout;
        std::vector<ReflectedDescriptorBinding> m_MaterialBindings;

        VkPipelineLayout m_PipelineLayout = nullptr;
        VkPipeline m_Pipeline = nullptr;
        VkShaderStageFlags m_PushConstantStages = 0;
        u32 m_PushConstantSize = 0;
        std::vector<VkFormat> m_ColorFormats;
        VkFormat m_DepthFormat = VK_FORMAT_UNDEFINED;
        VkPipelineBindPoint m_BindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        std::array<u32, 3> m_WorkgroupSize{ 1, 1, 1 };
    };
}
