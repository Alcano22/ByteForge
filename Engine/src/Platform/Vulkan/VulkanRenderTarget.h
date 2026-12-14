#pragma once

#include "Engine/Renderer/RenderTarget.h"
#include "Platform/Vulkan/VulkanBuffer.h"
#include "Platform/Vulkan/VulkanImage.h"

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include <optional>
#include <vector>

namespace ByteForge
{
    struct VulkanBorrowedTarget
    {
        VkImage Image = nullptr;
        VkImageView View = nullptr;
        ImageFormat Format = ImageFormat::None;
        u32 Width = 0;
        u32 Height = 0;
        u32 MipLevel = 0;
        u32 Layer = 0;
        glm::vec4 ClearColor{ 0.0f };
        Ref<const void> Owner;
    };

    struct VulkanDepthAttachment
    {
        Scope<VulkanImage> Image;
        VkImage Handle = nullptr;
        VkImageView View = nullptr;
        VkFormat Format = VK_FORMAT_UNDEFINED;
        u32 Layer = 0;
    };

    class VulkanRenderTarget : public RenderTarget
    {
    public:
        explicit VulkanRenderTarget(const RenderTargetSpec& spec);
        explicit VulkanRenderTarget(VulkanBorrowedTarget borrowed);

        [[nodiscard]] u32 GetWidth() const override { return m_Spec.Width; }
        [[nodiscard]] u32 GetHeight() const override { return m_Spec.Height; }
        [[nodiscard]] VkExtent2D GetExtent() const { return { m_Spec.Width, m_Spec.Height }; }

        [[nodiscard]] u32 ReadPixel(u32 attachment, u32 x, u32 y) const override;
        [[nodiscard]] Ref<ColorReadback> RequestReadColor(u32 attachment) const override;

        [[nodiscard]] Ref<Texture2D> GetColorTexture(u32 attachment, TextureFilter filter) const override;
        [[nodiscard]] Ref<Texture2D> GetDepthTexture() const override;

        [[nodiscard]] const std::vector<VkFormat>& GetColorFormats() const { return m_ColorFormats; }
        [[nodiscard]] VkImageView GetDepthView() const { return m_Depth ? m_Depth->View : nullptr; }
        [[nodiscard]] VkFormat GetDepthFormat() const { return m_Depth ? m_Depth->Format : VK_FORMAT_UNDEFINED; }

        [[nodiscard]] VkImageView GetColorDisplayView() const;

        [[nodiscard]] std::vector<VkRenderingAttachmentInfo> GetColorAttachmentInfos(
            VkAttachmentLoadOp loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR) const;

        void CmdTransitionForRendering(VkCommandBuffer commandBuffer, bool keepContents = false) const;
        void CmdTransitionAfterRendering(VkCommandBuffer commandBuffer) const;

    private:
        void InitializeLayouts() const;

    private:
        struct ColorAttachment
        {
            Scope<VulkanImage> Image;
            VkImage Handle = nullptr;
            VkImageView View = nullptr;
            u32 MipLevel = 0;
            u32 Layer = 0;
            bool IsInteger = false;
        };

        RenderTargetSpec m_Spec;
        std::vector<ColorAttachment> m_Colors;
        std::vector<VkFormat> m_ColorFormats;
        std::optional<VulkanDepthAttachment> m_Depth;
        Scope<VulkanBuffer> m_ReadbackBuffer;
        Ref<const void> m_Owner;
    };
}
