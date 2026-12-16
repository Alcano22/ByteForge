#pragma once

#include "Engine/Core/NonCopyable.h"

#include <vulkan/vulkan.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace ByteForge
{
    class VulkanAllocator;
    class VulkanBuffer;
    class VulkanDevice;
    class VulkanImage;

    class VulkanUploader : NonCopyable
    {
    public:
        VulkanUploader(const VulkanDevice& device, const VulkanAllocator& allocator);
        ~VulkanUploader();

        void UploadBuffer(const VulkanBuffer& destination, const void* data, usize size, usize offset = 0);

        void UploadTexture(const VulkanImage& image, u32 width, u32 height,
                           u32 mipLevels, const void* pixels, usize size);

        void TransitionToShaderRead(VkImage image);

        void SubmitAndWait(const std::function<void(VkCommandBuffer)>& record);

        [[nodiscard]] std::vector<std::byte> DownloadBuffer(const VulkanBuffer& source);
        [[nodiscard]] std::vector<std::byte> DownloadImage(VkImage image, VkImageLayout layout,
                                                           u32 width, u32 height, usize bytesPerPixel);

    private:
        const VulkanDevice& m_Device;
        const VulkanAllocator& m_Allocator;
        VkCommandPool m_CommandPool = nullptr;
        VkCommandBuffer m_CommandBuffer = nullptr;
        VkFence m_Fence = nullptr;
    };
}
