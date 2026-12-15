#pragma once

#include <vulkan/vulkan.h>

namespace ByteForge
{
    class VulkanSampledTexture
    {
    public:
        virtual ~VulkanSampledTexture() = default;

        [[nodiscard]] virtual VkImageView GetSampledView() const = 0;
        [[nodiscard]] virtual VkSampler GetSampler() const = 0;
    };
}
