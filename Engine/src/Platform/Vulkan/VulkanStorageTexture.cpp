#include "Platform/Vulkan/VulkanStorageTexture.h"
#include "Platform/Vulkan/VulkanContext.h"
#include "Platform/Vulkan/VulkanDevice.h"
#include "Platform/Vulkan/VulkanHelpers.h"
#include "Platform/Vulkan/VulkanSamplerCache.h"
#include "Platform/Vulkan/VulkanUploader.h"
#include "Engine/Core/Log.h"

namespace ByteForge
{
    namespace
    {
        bool IsStorageFormat(const ImageFormat format)
        {
            return format == ImageFormat::RGBA8_UNORM || format == ImageFormat::RGBA16F ||
                   format == ImageFormat::RG16F || format == ImageFormat::R32_UINT;
        }

        usize BytesPerPixel(const ImageFormat format)
        {
            return format == ImageFormat::RGBA16F ? 8 : 4;
        }
    }

    VulkanStorageTexture::VulkanStorageTexture(const StorageTextureSpec& spec)
        : m_Spec(spec)
    {
        if (spec.Width == 0 || spec.Height == 0)
            throw LogicError("StorageTexture: width and height must be greater than zero");

        if (!IsStorageFormat(spec.Format))
        {
            throw LogicError("StorageTexture: {} cannot be written by compute shaders, use RGBA8_UNORM, RGBA16F, "
                             "RG16F or R32_UINT", magic_enum::enum_name(spec.Format));
        }

        if (spec.Format == ImageFormat::R32_UINT && spec.Filter == TextureFilter::Linear)
            throw LogicError("StorageTexture: integer formats cannot be filtered, use TextureFilter::Nearest");

        VulkanContext& context = VulkanContext::Get();
        const VulkanDevice& device = context.GetDevice();
        const VkFormat format = ImageFormatToVk(spec.Format);

        VkFormatProperties formatProperties;
        vkGetPhysicalDeviceFormatProperties(device.GetPhysicalDevice(), format, &formatProperties);
        constexpr VkFormatFeatureFlags required = VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT
                                                | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
        if ((formatProperties.optimalTilingFeatures & required) != required)
        {
            throw Error("StorageTexture: this GPU cannot use {} as a storage texture",
                        magic_enum::enum_name(spec.Format));
        }

        m_Image = MakeScope<VulkanImage>(device, context.GetAllocator(), VulkanImageSpec{
            .Width           = spec.Width,
            .Height          = spec.Height,
            .Format          = format,
            .Usage           = VK_IMAGE_USAGE_STORAGE_BIT
                             | VK_IMAGE_USAGE_SAMPLED_BIT
                             | VK_IMAGE_USAGE_TRANSFER_SRC_BIT
                             | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
            .Aspect          = VK_IMAGE_ASPECT_COLOR_BIT,
            .DedicatedMemory = false
        });

        context.GetUploader().SubmitAndWait([&](const VkCommandBuffer commandBuffer)
        {
            CmdImageBarrier(commandBuffer, m_Image->GetHandle(),
                            VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
                            VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE,
                            VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);

            constexpr VkClearColorValue zero{};
            constexpr VkImageSubresourceRange range{
                .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                .levelCount = 1,
                .layerCount = 1
            };
            vkCmdClearColorImage(commandBuffer, m_Image->GetHandle(), VK_IMAGE_LAYOUT_GENERAL, &zero, 1, &range);
        });

        m_Sampler = context.GetSamplerCache().Get(spec.Filter, spec.Wrap);

        CORE_TRACE("Storage texture created ({}x{}, {})", spec.Width, spec.Height, magic_enum::enum_name(spec.Format));
    }

    std::vector<std::byte> VulkanStorageTexture::ReadPixels() const
    {
        VulkanContext& context = VulkanContext::Get();
        if (context.IsInFrame())
            throw LogicError("StorageTexture::ReadPixels: the frame's commands have not run yet, read after EndFrame");

        context.WaitIdle();
        return context.GetUploader().DownloadImage(m_Image->GetHandle(), VK_IMAGE_LAYOUT_GENERAL,
                                                   m_Spec.Width, m_Spec.Height, BytesPerPixel(m_Spec.Format));
    }
}
