#include "Platform/Vulkan/VulkanRenderTarget.h"
#include "Platform/Vulkan/VulkanContext.h"
#include "Platform/Vulkan/VulkanDevice.h"
#include "Platform/Vulkan/VulkanUploader.h"
#include "Platform/Vulkan/VulkanHelpers.h"
#include "Platform/Vulkan/VulkanSamplerCache.h"
#include "Platform/Vulkan/VulkanTexture2D.h"
#include "Platform/Vulkan/VulkanDeletionQueue.h"
#include "Platform/Vulkan/VulkanRenderer.h"
#include "Engine/Core/Log.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <utility>

namespace ByteForge
{
    namespace
    {
        constexpr VkPipelineStageFlags2 DepthStages = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT
                                                    | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;

        class VulkanColorReadback final : public ColorReadback
        {
        public:
            VulkanColorReadback(Ref<VulkanBuffer> buffer, const usize size, Ref<bool> ready)
                : m_Buffer(std::move(buffer)), m_Size(size), m_Ready(std::move(ready)) {}

            ~VulkanColorReadback() override
            {
                if (!*m_Ready)
                    VulkanContext::Get().GetDeletionQueue().Push([buffer = std::move(m_Buffer)] {});
            }

            VulkanColorReadback(const VulkanColorReadback&) = delete;
            VulkanColorReadback& operator=(const VulkanColorReadback&) = delete;

            [[nodiscard]] bool IsReady() const override { return *m_Ready; }

            [[nodiscard]] std::vector<std::byte> GetPixels() const override
            {
                if (!*m_Ready)
                    throw LogicError("ColorReadback::GetPixels: the copy has not finished yet");

                std::vector<std::byte> pixels(m_Size);
                m_Buffer->GetData(pixels.data(), pixels.size());
                return pixels;
            }

        private:
            Ref<VulkanBuffer> m_Buffer;
            usize m_Size;
            Ref<bool> m_Ready;
        };
    }

    VulkanRenderTarget::VulkanRenderTarget(const RenderTargetSpec& spec)
        : m_Spec(spec)
    {
        if (spec.Width == 0 || spec.Height == 0)
            throw LogicError("RenderTargetSpec: width and height must be greater than zero");

        if (spec.ColorFormats.empty())
            throw LogicError("RenderTargetSpec: at least one color format is required");

        VulkanContext& context = VulkanContext::Get();
        const VulkanDevice& device = context.GetDevice();

        for (const ImageFormat imageFormat : spec.ColorFormats)
        {
            const VkFormat format = ImageFormatToVk(imageFormat);
            if (format == VK_FORMAT_UNDEFINED)
                throw LogicError("RenderTargetSpec: color formats must not be None");

            const bool integer = IsIntegerFormat(format);
            const VkFormat unormFormat = ToUnormEquivalent(format);

            const VkImageUsageFlags usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT
                                          | VK_IMAGE_USAGE_SAMPLED_BIT
                                          | VK_IMAGE_USAGE_TRANSFER_SRC_BIT
                                          | (integer ? VK_IMAGE_USAGE_TRANSFER_DST_BIT : 0);

            ColorAttachment& attachment = m_Colors.emplace_back(ColorAttachment{
                .Image = MakeScope<VulkanImage>(device, context.GetAllocator(), VulkanImageSpec{
                    .Width               = spec.Width,
                    .Height              = spec.Height,
                    .Format              = format,
                    .Usage               = usage,
                    .Aspect              = VK_IMAGE_ASPECT_COLOR_BIT,
                    .AlternateViewFormat = !integer && unormFormat != format ? unormFormat : VK_FORMAT_UNDEFINED
                }),
                .IsInteger = integer
            });
            attachment.Handle = attachment.Image->GetHandle();
            attachment.View = attachment.Image->GetView();

            m_ColorFormats.push_back(format);
        }

        if (spec.DepthFormat != ImageFormat::None)
        {
            VulkanDepthAttachment& depth = m_Depth.emplace();
            depth.Image = MakeScope<VulkanImage>(device, context.GetAllocator(), VulkanImageSpec{
                .Width  = spec.Width,
                .Height = spec.Height,
                .Format = ImageFormatToVk(spec.DepthFormat),
                .Usage  = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                .Aspect = VK_IMAGE_ASPECT_DEPTH_BIT
            });
            depth.Handle = depth.Image->GetHandle();
            depth.View = depth.Image->GetView();
            depth.Format = depth.Image->GetFormat();
        }

        if (std::ranges::any_of(m_Colors, &ColorAttachment::IsInteger))
        {
            m_ReadbackBuffer = MakeScope<VulkanBuffer>(context.GetAllocator(), sizeof(u32),
                                                       VK_BUFFER_USAGE_TRANSFER_DST_BIT, VulkanBufferMemory::Readback);
        }

        InitializeLayouts();

        CORE_TRACE("Render target created ({}x{}, {} color attachment(s))", spec.Width, spec.Height, m_Colors.size());
    }

    VulkanRenderTarget::VulkanRenderTarget(VulkanBorrowedTarget borrowed)
        : m_Owner(std::move(borrowed.Owner))
    {
        if (borrowed.Image == nullptr || borrowed.View == nullptr)
            throw LogicError("VulkanRenderTarget: a borrowed target needs an image and a view");

        if (borrowed.Width == 0 || borrowed.Height == 0)
            throw LogicError("VulkanRenderTarget: width and height must be greater than zero");

        const VkFormat format = ImageFormatToVk(borrowed.Format);
        if (format == VK_FORMAT_UNDEFINED || IsIntegerFormat(format))
            throw LogicError("VulkanRenderTarget: a borrowed target needs a float, normalized or depth format");

        m_Spec.Width = borrowed.Width;
        m_Spec.Height = borrowed.Height;
        m_Spec.ClearColor = borrowed.ClearColor;

        if (borrowed.Format == ImageFormat::Depth32F)
        {
            if (borrowed.MipLevel != 0)
                throw LogicError("VulkanRenderTarget: depth targets render into mip level 0");

            m_Spec.ColorFormats.clear();
            m_Spec.DepthFormat = borrowed.Format;
            m_Depth = VulkanDepthAttachment{
                .Handle = borrowed.Image,
                .View   = borrowed.View,
                .Format = format,
                .Layer  = borrowed.Layer
            };
            return;
        }

        m_Spec.ColorFormats = { borrowed.Format };
        m_Spec.DepthFormat = ImageFormat::None;

        m_Colors.push_back(ColorAttachment{
            .Handle   = borrowed.Image,
            .View     = borrowed.View,
            .MipLevel = borrowed.MipLevel,
            .Layer    = borrowed.Layer
        });
        m_ColorFormats.push_back(format);
    }

    u32 VulkanRenderTarget::ReadPixel(const u32 attachment, const u32 x, const u32 y) const
    {
        if (attachment >= m_Colors.size() || !m_Colors[attachment].IsInteger)
            throw LogicError("RenderTarget::ReadPixel: only integer color attachments can be read");

        if (x >= m_Spec.Width || y >= m_Spec.Height)
            throw LogicError("RenderTarget::ReadPixel: the pixel is outside the render target");

        const VkImage image = m_Colors[attachment].Handle;
        const VkBuffer buffer = m_ReadbackBuffer->GetHandle();

        VulkanContext::Get().GetUploader().SubmitAndWait([&](const VkCommandBuffer commandBuffer)
        {
            CmdImageBarrier(commandBuffer, image,
                            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                            VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_MEMORY_WRITE_BIT,
                            VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);

            const VkBufferImageCopy region{
                .bufferOffset     = 0,
                .imageSubresource = {
                    .aspectMask     = VK_IMAGE_ASPECT_COLOR_BIT,
                    .mipLevel       = 0,
                    .baseArrayLayer = 0,
                    .layerCount     = 1
                },
                .imageOffset      = { static_cast<i32>(x), static_cast<i32>(y), 0 },
                .imageExtent      = { 1, 1, 1 }
            };
            vkCmdCopyImageToBuffer(commandBuffer, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buffer, 1, &region);

            CmdImageBarrier(commandBuffer, image,
                            VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                            VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_NONE,
                            VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);

            const VkBufferMemoryBarrier2 hostBarrier{
                .sType               = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2,
                .srcStageMask        = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
                .srcAccessMask       = VK_ACCESS_2_TRANSFER_WRITE_BIT,
                .dstStageMask        = VK_PIPELINE_STAGE_2_HOST_BIT,
                .dstAccessMask       = VK_ACCESS_2_HOST_READ_BIT,
                .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                .buffer              = buffer,
                .offset              = 0,
                .size                = VK_WHOLE_SIZE
            };

            const VkDependencyInfo dependency{
                .sType                    = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
                .bufferMemoryBarrierCount = 1,
                .pBufferMemoryBarriers    = &hostBarrier
            };
            vkCmdPipelineBarrier2(commandBuffer, &dependency);
        });

        u32 value = 0;
        m_ReadbackBuffer->GetData(&value, sizeof(value));
        return value;
    }

    Ref<ColorReadback> VulkanRenderTarget::RequestReadColor(const u32 attachment) const
    {
        if (attachment >= m_Colors.size())
            throw LogicError("RenderTarget::RequestReadColor: attachment {} is missing", attachment);

        if (!m_Colors[attachment].Image)
            throw LogicError("RenderTarget::RequestReadColor: borrowed targets cannot be read");

        const VkFormat format = m_ColorFormats[attachment];
        if (format != VK_FORMAT_R8G8B8A8_SRGB && format != VK_FORMAT_R8G8B8A8_UNORM)
            throw LogicError("RenderTarget::RequestReadColor: only RGBA8 attachments can be read");

        const VulkanContext& context = VulkanContext::Get();
        const VulkanRenderer& renderer = context.GetRenderer();
        if (renderer.IsFrameSkipped())
            return nullptr;

        if (renderer.IsInPass())
            throw LogicError("RenderTarget::RequestReadColor: call it outside BeginRenderTarget and EndRenderTarget");

        const VkImage image = m_Colors[attachment].Handle;
        const VkDeviceSize size = static_cast<VkDeviceSize>(m_Spec.Width) * m_Spec.Height * 4;

        auto buffer = std::make_shared<VulkanBuffer>(context.GetAllocator(), size, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                                     VulkanBufferMemory::Readback);
        const VkBuffer handle = buffer->GetHandle();
        const VkCommandBuffer commandBuffer = renderer.GetCurrentCommandBuffer();

        CmdImageBarrier(commandBuffer, image,
                        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                        VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_MEMORY_WRITE_BIT,
                        VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);

        const VkBufferImageCopy region{
            .bufferOffset     = 0,
            .imageSubresource = {
                .aspectMask     = VK_IMAGE_ASPECT_COLOR_BIT,
                .mipLevel       = 0,
                .baseArrayLayer = 0,
                .layerCount     = 1
            },
            .imageOffset      = { 0, 0, 0 },
            .imageExtent      = { m_Spec.Width, m_Spec.Height, 1 }
        };
        vkCmdCopyImageToBuffer(commandBuffer, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, handle, 1, &region);

        CmdImageBarrier(commandBuffer, image,
                        VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                        VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_NONE,
                        VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);

        const VkBufferMemoryBarrier2 hostBarrier{
            .sType               = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2,
            .srcStageMask        = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
            .srcAccessMask       = VK_ACCESS_2_TRANSFER_WRITE_BIT,
            .dstStageMask        = VK_PIPELINE_STAGE_2_HOST_BIT,
            .dstAccessMask       = VK_ACCESS_2_HOST_READ_BIT,
            .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
            .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
            .buffer              = handle,
            .offset              = 0,
            .size                = VK_WHOLE_SIZE
        };

        const VkDependencyInfo dependency{
            .sType                    = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
            .bufferMemoryBarrierCount = 1,
            .pBufferMemoryBarriers    = &hostBarrier
        };
        vkCmdPipelineBarrier2(commandBuffer, &dependency);

        auto ready = std::make_shared<bool>(false);
        context.GetDeletionQueue().Push([ready] { *ready = true; });

        return MakeRef<VulkanColorReadback>(std::move(buffer), static_cast<usize>(size), std::move(ready));
    }

    Ref<Texture2D> VulkanRenderTarget::GetColorTexture(const u32 attachment, const TextureFilter filter) const
    {
        if (attachment >= m_Colors.size())
            throw LogicError("RenderTarget::GetColorTexture: attachment {} is missing", attachment);

        return MakeRef<VulkanTexture2D>(m_Colors[attachment].View, m_Spec.Width, m_Spec.Height,
                                        VulkanContext::Get().GetSamplerCache().Get(filter, TextureWrap::ClampToEdge));
    }

    Ref<Texture2D> VulkanRenderTarget::GetDepthTexture() const
    {
        if (!m_Depth)
            throw LogicError("RenderTarget::GetDepthTexture: the render target has no depth attachment");

        return MakeRef<VulkanTexture2D>(m_Depth->View, m_Spec.Width, m_Spec.Height,
                                        VulkanContext::Get().GetSamplerCache().Get(TextureFilter::Nearest,
                                                                                   TextureWrap::ClampToEdge));
    }

    VkImageView VulkanRenderTarget::GetColorDisplayView() const
    {
        if (m_Colors.empty())
            throw LogicError("RenderTarget: a depth-only target has no color to display");

        const ColorAttachment& attachment = m_Colors.front();
        if (!attachment.Image)
            return attachment.View;

        const VulkanImage& image = *attachment.Image;
        return image.GetAlternateView() != nullptr ? image.GetAlternateView() : image.GetView();
    }

    std::vector<VkRenderingAttachmentInfo> VulkanRenderTarget::GetColorAttachmentInfos(
        const VkAttachmentLoadOp loadOp) const
    {
        const glm::vec4& color = m_Spec.ClearColor;

        std::vector<VkRenderingAttachmentInfo> infos;
        infos.reserve(m_Colors.size());

        for (const ColorAttachment& attachment : m_Colors)
        {
            const VkClearColorValue clearValue = attachment.IsInteger
                ? VkClearColorValue{ .uint32 = { 0, 0, 0, 0 } }
                : VkClearColorValue{ .float32 = { color.r, color.g, color.b, color.a } };

            infos.push_back({
                .sType       = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
                .imageView   = attachment.View,
                .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                .loadOp      = loadOp,
                .storeOp     = VK_ATTACHMENT_STORE_OP_STORE,
                .clearValue  = { .color = clearValue }
            });
        }

        return infos;
    }

    void VulkanRenderTarget::CmdTransitionForRendering(const VkCommandBuffer commandBuffer,
                                                       const bool keepContents) const
    {
        const VkImageLayout from = keepContents ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED;

        for (const ColorAttachment& attachment : m_Colors)
        {
            const VkPipelineStageFlags2 previousReads = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT
                | (attachment.IsInteger ? VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT : VK_PIPELINE_STAGE_2_NONE);

            CmdImageBarrier(commandBuffer, attachment.Handle,
                            from, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                            previousReads | VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                            VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                            VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                            VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                            VK_IMAGE_ASPECT_COLOR_BIT, attachment.MipLevel, 1, attachment.Layer, 1);
        }

        if (m_Depth)
        {
            CmdImageBarrier(commandBuffer, m_Depth->Handle,
                            from, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                            DepthStages | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                            VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                            DepthStages, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT
                                       | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                            VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, m_Depth->Layer, 1);
        }
    }

    void VulkanRenderTarget::CmdTransitionAfterRendering(const VkCommandBuffer commandBuffer) const
    {
        for (const ColorAttachment& attachment : m_Colors)
        {
            CmdImageBarrier(commandBuffer, attachment.Handle,
                            VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                            VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                            VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
                            VK_IMAGE_ASPECT_COLOR_BIT, attachment.MipLevel, 1, attachment.Layer, 1);
        }

        if (m_Depth)
        {
            CmdImageBarrier(commandBuffer, m_Depth->Handle,
                            VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                            VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                            VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
                            VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, m_Depth->Layer, 1);
        }
    }

    void VulkanRenderTarget::InitializeLayouts() const
    {
        VulkanContext::Get().GetUploader().SubmitAndWait([&](const VkCommandBuffer commandBuffer)
        {
            for (const ColorAttachment& attachment : m_Colors)
            {
                const VkImage image = attachment.Handle;

                if (!attachment.IsInteger)
                {
                    CmdImageBarrier(commandBuffer, image,
                                    VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                    VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE,
                                    VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
                    continue;
                }

                CmdImageBarrier(commandBuffer, image,
                                VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE,
                                VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);

                constexpr VkClearColorValue zero{ .uint32 = { 0, 0, 0, 0 } };
                constexpr VkImageSubresourceRange range{
                    .aspectMask     = VK_IMAGE_ASPECT_COLOR_BIT,
                    .baseMipLevel   = 0,
                    .levelCount     = 1,
                    .baseArrayLayer = 0,
                    .layerCount     = 1
                };
                vkCmdClearColorImage(commandBuffer, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zero, 1, &range);

                CmdImageBarrier(commandBuffer, image,
                                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
                                VK_ACCESS_2_SHADER_SAMPLED_READ_BIT | VK_ACCESS_2_TRANSFER_READ_BIT);
            }

            if (m_Depth)
            {
                CmdImageBarrier(commandBuffer, m_Depth->Handle,
                                VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE,
                                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
                                VK_IMAGE_ASPECT_DEPTH_BIT);
            }
        });
    }
}
