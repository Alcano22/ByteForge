#include "Platform/Vulkan/VulkanTextureArray.h"
#include "Platform/Vulkan/VulkanContext.h"
#include "Platform/Vulkan/VulkanDevice.h"
#include "Platform/Vulkan/VulkanHelpers.h"
#include "Platform/Vulkan/VulkanObject.h"
#include "Platform/Vulkan/VulkanRenderTarget.h"
#include "Platform/Vulkan/VulkanSamplerCache.h"
#include "Platform/Vulkan/VulkanUploader.h"
#include "Engine/Core/Log.h"

#include <magic_enum/magic_enum.hpp>

namespace ByteForge
{
    VulkanTextureArray::VulkanTextureArray(const TextureArraySpec& spec)
        : m_Spec(spec)
    {
        if (spec.Width == 0 || spec.Height == 0 || spec.Layers == 0)
            throw LogicError("TextureArray: width, height and layer count must be greater than zero");

        const bool depth = spec.Format == ImageFormat::Depth32F;
        if (!depth && spec.Format != ImageFormat::RGBA16F && spec.Format != ImageFormat::RGBA8_UNORM)
            throw LogicError("TextureArray: only Depth32F, RGBA16F and RGBA8_UNORM are supported");

        if (spec.CompareDepth && !depth)
            throw LogicError("TextureArray: depth comparison needs a depth format");

        const VulkanContext& context = VulkanContext::Get();
        const VulkanDevice& device = context.GetDevice();
        const VkFormat format = ImageFormatToVk(spec.Format);
        const VkImageAspectFlags aspect = depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
        const VkImageUsageFlags usage = VK_IMAGE_USAGE_SAMPLED_BIT
                                      | static_cast<VkImageUsageFlags>(depth ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT
                                                                             : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);

        m_Image = MakeScope<VulkanImage>(device, context.GetAllocator(), VulkanImageSpec{
            .Width       = spec.Width,
            .Height      = spec.Height,
            .Format      = format,
            .Usage       = usage,
            .Aspect      = aspect,
            .ArrayLayers = spec.Layers,
            .ArrayView   = true
        });

        m_LayerViews.reserve(spec.Layers);
        for (u32 layer = 0; layer < spec.Layers; ++layer)
        {
            const VkImageViewCreateInfo viewInfo{
                .sType            = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
                .image            = m_Image->GetHandle(),
                .viewType         = VK_IMAGE_VIEW_TYPE_2D,
                .format           = format,
                .subresourceRange = {
                    .aspectMask     = aspect,
                    .baseMipLevel   = 0,
                    .levelCount     = 1,
                    .baseArrayLayer = layer,
                    .layerCount     = 1
                }
            };

            VkImageView view = nullptr;
            VK_CHECK(vkCreateImageView(device.GetHandle(), &viewInfo, nullptr, &view));
            m_LayerViews.push_back(view);
        }

        context.GetUploader().SubmitAndWait([&](const VkCommandBuffer commandBuffer)
        {
            CmdImageBarrier(commandBuffer, m_Image->GetHandle(),
                            VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                            VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE,
                            VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
                            aspect, 0, 1, 0, spec.Layers);
        });

        TextureFilter filter = spec.Filter;
        if (filter == TextureFilter::Linear)
        {
            VkFormatProperties properties;
            vkGetPhysicalDeviceFormatProperties(device.GetPhysicalDevice(), format, &properties);
            if ((properties.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT) == 0)
            {
                CORE_WARN("TextureArray: this GPU cannot filter {} linearly, using nearest sampling",
                          magic_enum::enum_name(spec.Format));
                filter = TextureFilter::Nearest;
            }
        }

        m_Sampler = spec.CompareDepth ? context.GetSamplerCache().GetComparison(filter)
                                      : context.GetSamplerCache().Get(filter, TextureWrap::ClampToEdge);

        CORE_TRACE("Texture array created ({}x{}, {} layer(s), {})", spec.Width, spec.Height, spec.Layers,
                   magic_enum::enum_name(spec.Format));
    }

    VulkanTextureArray::~VulkanTextureArray()
    {
        const VkDevice device = VulkanContext::Get().GetDevice().GetHandle();
        for (const VkImageView view : m_LayerViews)
            vkDestroyImageView(device, view, nullptr);
    }

    Ref<RenderTarget> VulkanTextureArray::GetLayerTarget(const u32 layer)
    {
        if (layer >= m_Spec.Layers)
        {
            throw LogicError("TextureArray::GetLayerTarget: layer {} does not exist, the array has {}",
                             layer, m_Spec.Layers);
        }

        return MakeVulkanObject<RenderTarget, VulkanRenderTarget>(VulkanBorrowedTarget{
            .Image  = m_Image->GetHandle(),
            .View   = m_LayerViews[layer],
            .Format = m_Spec.Format,
            .Width  = m_Spec.Width,
            .Height = m_Spec.Height,
            .Layer  = layer,
            .Owner  = shared_from_this()
        });
    }
}
