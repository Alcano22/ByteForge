#include "Platform/Vulkan/VulkanTexture2D.h"
#include "Platform/Vulkan/VulkanContext.h"
#include "Platform/Vulkan/VulkanDevice.h"
#include "Platform/Vulkan/VulkanSamplerCache.h"
#include "Platform/Vulkan/VulkanUploader.h"
#include "Platform/Vulkan/VulkanHelpers.h"
#include "Engine/Core/Log.h"

#include <algorithm>
#include <bit>
#include <format>
#include <stdexcept>

namespace ByteForge
{
    VulkanTexture2D::VulkanTexture2D(const u32 width, const u32 height,
                                     const std::span<const std::byte> pixels, const TextureSettings& settings)
        : m_Width(width), m_Height(height), m_Filter(settings.Filter)
    {
        if (width == 0 || height == 0)
            throw LogicError("Texture2D: width and height must be greater than zero");

        if (settings.Format != ImageFormat::RGBA8_SRGB && settings.Format != ImageFormat::RGBA8_UNORM &&
            settings.Format != ImageFormat::RGBA16F)
            throw LogicError("Texture2D: only RGBA8_SRGB, RGBA8_UNORM and RGBA16F are supported");

        const usize bytesPerPixel = settings.Format == ImageFormat::RGBA16F ? 8 : 4;
        const usize expectedSize = static_cast<usize>(width) * height * bytesPerPixel;
        if (pixels.size() != expectedSize)
        {
            throw LogicError("Texture2D: {}x{} {} needs {} bytes of pixel data, got {}",
                             width, height, magic_enum::enum_name(settings.Format), expectedSize, pixels.size());
        }

        VulkanContext& context = VulkanContext::Get();
        const VulkanDevice& device = context.GetDevice();

        VkPhysicalDeviceProperties deviceProps;
        vkGetPhysicalDeviceProperties(device.GetPhysicalDevice(), &deviceProps);
        const u32 maxDimension = deviceProps.limits.maxImageDimension2D;
        if (width > maxDimension || height > maxDimension)
        {
            throw Error("Texture2D: {}x{} exceeds the maximum image size of this GPU ({})",
                        width, height, maxDimension);
        }

        m_MipLevels = settings.GenerateMips ? static_cast<u32>(std::bit_width(std::max(width, height))) : 1u;

        const VkFormat format = ImageFormatToVk(settings.Format);
        const VkFormat unormFormat = ToUnormEquivalent(format);

        m_Image = MakeScope<VulkanImage>(device, context.GetAllocator(), VulkanImageSpec{
            .Width               = width,
            .Height              = height,
            .Format              = format,
            .Usage               = VK_IMAGE_USAGE_SAMPLED_BIT
                                 | VK_IMAGE_USAGE_TRANSFER_SRC_BIT
                                 | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
            .Aspect              = VK_IMAGE_ASPECT_COLOR_BIT,
            .AlternateViewFormat = unormFormat != format ? unormFormat : VK_FORMAT_UNDEFINED,
            .MipLevels           = m_MipLevels,
            .DedicatedMemory     = false
        });

        context.GetUploader().UploadTexture(*m_Image, width, height, m_MipLevels, pixels.data(), pixels.size());
        m_Sampler = context.GetSamplerCache().Get(settings.Filter, settings.Wrap);

        CORE_TRACE("Texture created ({}x{}, mip levels: {})", width, height, m_MipLevels);
    }

    VulkanTexture2D::VulkanTexture2D(const VkImageView view, const u32 width,
                                     const u32 height, const VkSampler sampler)
        : m_Width(width), m_Height(height), m_Filter(TextureFilter::Nearest), m_Sampler(sampler), m_View(view)
    {
        if (view == nullptr)
            throw LogicError("Texture2D: the wrapped image view must not be null");
    }
}
