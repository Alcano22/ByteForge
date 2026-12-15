#pragma once

#include "Renderer/StorageAccess.h"

#include <vulkan/vulkan.h>

namespace ByteForge
{
    class VulkanSampledTexture
    {
    public:
        virtual ~VulkanSampledTexture() = default;

        [[nodiscard]] virtual VkImageView GetSampledView() const = 0;
        [[nodiscard]] virtual VkSampler GetSampler() const = 0;

        [[nodiscard]] virtual VkImageLayout GetSampledLayout() const { return VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL; }

        [[nodiscard]] virtual StorageAccessState* GetAccessState() const { return nullptr; }
    };
}
