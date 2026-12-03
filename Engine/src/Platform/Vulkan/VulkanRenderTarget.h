#pragma once

#include "Engine/Renderer/RenderTarget.h"
#include "Platform/Vulkan/VulkanBuffer.h"
#include "Platform/Vulkan/VulkanImage.h"

#include <vulkan/vulkan.h>

#include <vector>

namespace ByteForge
{
    class VulkanRenderTarget : public RenderTarget
    {
    public:
        explicit VulkanRenderTarget(const RenderTargetSpec& spec);

        [[nodiscard]] u32 GetWidth() const override { return m_Spec.Width; }
        [[nodiscard]] u32 GetHeight() const override { return m_Spec.Height; }
        [[nodiscard]] VkExtent2D GetExtent() const { return { m_Spec.Width, m_Spec.Height }; }

        [[nodiscard]] u32 ReadPixel(u32 attachment, u32 x, u32 y) const override;

        [[nodiscard]] Ref<Texture2D> GetColorTexture(u32 attachment) const override;
        [[nodiscard]] Ref<Texture2D> GetDepthTexture() const override;

        [[nodiscard]] const std::vector<VkFormat>& GetColorFormats() const { return m_ColorFormats; }
        [[nodiscard]] VkImageView GetDepthView() const { return m_Depth ? m_Depth->GetView() : nullptr; }
        [[nodiscard]] VkFormat GetDepthFormat() const { return m_Depth ? m_Depth->GetFormat() : VK_FORMAT_UNDEFINED; }

        [[nodiscard]] VkImageView GetColorDisplayView() const;

        [[nodiscard]] std::vector<VkRenderingAttachmentInfo> GetColorAttachmentInfos() const;

        void CmdTransitionForRendering(VkCommandBuffer commandBuffer) const;
        void CmdTransitionAfterRendering(VkCommandBuffer commandBuffer) const;

    private:
        void InitializeLayouts() const;

    private:
        struct ColorAttachment
        {
            Scope<VulkanImage> Image;
            bool IsInteger = false;
        };

        RenderTargetSpec m_Spec;
        std::vector<ColorAttachment> m_Colors;
        std::vector<VkFormat> m_ColorFormats;
        Scope<VulkanImage> m_Depth;
        Scope<VulkanBuffer> m_ReadbackBuffer;
    };
}
