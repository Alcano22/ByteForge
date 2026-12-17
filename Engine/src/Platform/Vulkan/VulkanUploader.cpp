#include "Platform/Vulkan/VulkanUploader.h"
#include "Platform/Vulkan/VulkanBuffer.h"
#include "Platform/Vulkan/VulkanDevice.h"
#include "Platform/Vulkan/VulkanImage.h"
#include "Platform/Vulkan/VulkanHelpers.h"

#include <algorithm>
#include <stdexcept>

namespace ByteForge
{
    namespace
    {
        void CmdWaitForAllWrites(const VkCommandBuffer commandBuffer)
        {
            constexpr VkMemoryBarrier2 barrier{
                .sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2,
                .srcStageMask  = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                .srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT,
                .dstStageMask  = VK_PIPELINE_STAGE_2_COPY_BIT,
                .dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT
            };
            const VkDependencyInfo dependency{
                .sType              = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
                .memoryBarrierCount = 1,
                .pMemoryBarriers    = &barrier
            };
            vkCmdPipelineBarrier2(commandBuffer, &dependency);
        }

        void CmdMakeVisibleToHost(const VkCommandBuffer commandBuffer)
        {
            constexpr VkMemoryBarrier2 barrier{
                .sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2,
                .srcStageMask  = VK_PIPELINE_STAGE_2_COPY_BIT,
                .srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT,
                .dstStageMask  = VK_PIPELINE_STAGE_2_HOST_BIT,
                .dstAccessMask = VK_ACCESS_2_HOST_READ_BIT
            };
            const VkDependencyInfo dependency{
                .sType              = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
                .memoryBarrierCount = 1,
                .pMemoryBarriers    = &barrier
            };
            vkCmdPipelineBarrier2(commandBuffer, &dependency);
        }
    }

    VulkanUploader::VulkanUploader(const VulkanDevice& device, const VulkanAllocator& allocator)
        : m_Device(device), m_Allocator(allocator)
    {
        const VkCommandPoolCreateInfo poolInfo{
            .sType            = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
            .flags            = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT
                              | VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
            .queueFamilyIndex = m_Device.GetQueueFamilyIndices().GraphicsFamily.value()
        };

        VK_CHECK(vkCreateCommandPool(m_Device.GetHandle(), &poolInfo, nullptr, &m_CommandPool));

        const VkCommandBufferAllocateInfo allocInfo{
            .sType              = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
            .commandPool        = m_CommandPool,
            .level              = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
            .commandBufferCount = 1
        };

        VK_CHECK(vkAllocateCommandBuffers(m_Device.GetHandle(), &allocInfo, &m_CommandBuffer));

        constexpr VkFenceCreateInfo fenceInfo{ .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
        VK_CHECK(vkCreateFence(m_Device.GetHandle(), &fenceInfo, nullptr, &m_Fence));
    }

    VulkanUploader::~VulkanUploader()
    {
        if (m_Fence != nullptr)
            vkDestroyFence(m_Device.GetHandle(), m_Fence, nullptr);

        if (m_CommandPool != nullptr)
            vkDestroyCommandPool(m_Device.GetHandle(), m_CommandPool, nullptr);
    }

    void VulkanUploader::UploadBuffer(const VulkanBuffer& destination, const void* data,
                                      const usize size, const usize offset)
    {
        if (size == 0) return;

        if (offset > destination.GetSize() || size > destination.GetSize() - offset)
            throw LogicError("VulkanUploader::UploadBuffer: write exceeds buffer bounds");

        const VulkanBuffer staging(m_Allocator, size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
        staging.SetData(data, size);

        SubmitAndWait([&](const VkCommandBuffer commandBuffer)
        {
            const VkBufferCopy region{
                .srcOffset = 0,
                .dstOffset = offset,
                .size      = size
            };
            vkCmdCopyBuffer(commandBuffer, staging.GetHandle(), destination.GetHandle(), 1, &region);
        });
    }

    void VulkanUploader::UploadTexture(const VulkanImage& image, const u32 width, const u32 height,
                                       const u32 mipLevels, const void* pixels, const usize size)
    {
        const VulkanBuffer staging(m_Allocator, size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
        staging.SetData(pixels, size);

        const VkImage handle = image.GetHandle();

        SubmitAndWait([&](const VkCommandBuffer commandBuffer)
        {
            CmdImageBarrier(commandBuffer, handle,
                            VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                            VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE,
                            VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                            VK_IMAGE_ASPECT_COLOR_BIT, 0, mipLevels);

            const VkBufferImageCopy region{
                .bufferOffset     = 0,
                .imageSubresource = {
                    .aspectMask     = VK_IMAGE_ASPECT_COLOR_BIT,
                    .mipLevel       = 0,
                    .baseArrayLayer = 0,
                    .layerCount     = 1
                },
                .imageExtent      = { width, height, 1 }
            };
            vkCmdCopyBufferToImage(commandBuffer, staging.GetHandle(), handle,
                                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

            i32 mipWidth = static_cast<i32>(width);
            i32 mipHeight = static_cast<i32>(height);

            for (u32 level = 1; level < mipLevels; ++level)
            {
                CmdImageBarrier(commandBuffer, handle,
                                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                                VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                                VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT,
                                VK_IMAGE_ASPECT_COLOR_BIT, level - 1, 1);

                const i32 nextWidth = std::max(mipWidth / 2, 1);
                const i32 nextHeight = std::max(mipHeight / 2, 1);

                const VkImageBlit blit{
                    .srcSubresource = {
                        .aspectMask     = VK_IMAGE_ASPECT_COLOR_BIT,
                        .mipLevel       = level - 1,
                        .baseArrayLayer = 0,
                        .layerCount     = 1
                    },
                    .srcOffsets = { { 0, 0, 0 }, { mipWidth, mipHeight, 1 } },
                    .dstSubresource = {
                        .aspectMask     = VK_IMAGE_ASPECT_COLOR_BIT,
                        .mipLevel       = level,
                        .baseArrayLayer = 0,
                        .layerCount     = 1
                    },
                    .dstOffsets = { { 0, 0, 0 }, { nextWidth, nextHeight, 1 } }
                };
                vkCmdBlitImage(commandBuffer, handle, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                               handle, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);

                CmdImageBarrier(commandBuffer, handle,
                                VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT,
                                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
                                VK_IMAGE_ASPECT_COLOR_BIT, level - 1, 1);

                mipWidth = nextWidth;
                mipHeight = nextHeight;
            }

            CmdImageBarrier(commandBuffer, handle,
                            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                            VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                            VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
                            VK_IMAGE_ASPECT_COLOR_BIT, mipLevels - 1, 1);
        });
    }

    void VulkanUploader::TransitionToShaderRead(const VkImage image)
    {
        SubmitAndWait([&](const VkCommandBuffer commandBuffer)
        {
            CmdImageBarrier(commandBuffer, image,
                            VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                            VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE,
                            VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
        });
    }

    void VulkanUploader::SubmitAndWait(const std::function<void(VkCommandBuffer)>& record)
    {
        VK_CHECK(vkResetCommandBuffer(m_CommandBuffer, 0));

        constexpr VkCommandBufferBeginInfo beginInfo{
            .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
            .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT
        };

        VK_CHECK(vkBeginCommandBuffer(m_CommandBuffer, &beginInfo));
        record(m_CommandBuffer);
        VK_CHECK(vkEndCommandBuffer(m_CommandBuffer));

        const VkCommandBufferSubmitInfo commandBufferInfo{
            .sType         = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO,
            .commandBuffer = m_CommandBuffer
        };

        const VkSubmitInfo2 submitInfo{
            .sType                  = VK_STRUCTURE_TYPE_SUBMIT_INFO_2,
            .commandBufferInfoCount = 1,
            .pCommandBufferInfos    = &commandBufferInfo
        };

        VK_CHECK(vkQueueSubmit2(m_Device.GetGraphicsQueue(), 1, &submitInfo, m_Fence));
        VK_CHECK(vkWaitForFences(m_Device.GetHandle(), 1, &m_Fence, VK_TRUE, UINT64_MAX));
        VK_CHECK(vkResetFences(m_Device.GetHandle(), 1, &m_Fence));
    }

    std::vector<std::byte> VulkanUploader::DownloadBuffer(const VulkanBuffer& source)
    {
        const VulkanBuffer staging(m_Allocator, source.GetSize(), VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                   VulkanBufferMemory::Readback);

        SubmitAndWait([&](const VkCommandBuffer commandBuffer)
        {
            CmdWaitForAllWrites(commandBuffer);

            const VkBufferCopy region{ .size = source.GetSize() };
            vkCmdCopyBuffer(commandBuffer, source.GetHandle(), staging.GetHandle(), 1, &region);

            CmdMakeVisibleToHost(commandBuffer);
        });

        std::vector<std::byte> data(source.GetSize());
        staging.GetData(data.data(), data.size());
        return data;
    }

    std::vector<std::byte> VulkanUploader::DownloadImage(const VkImage image, const VkImageLayout layout,
                                                         const u32 width, const u32 height, const usize bytesPerPixel)
    {
        const usize size = static_cast<usize>(width) * height * bytesPerPixel;
        const VulkanBuffer staging(m_Allocator, size, VK_BUFFER_USAGE_TRANSFER_DST_BIT, VulkanBufferMemory::Readback);

        SubmitAndWait([&](const VkCommandBuffer commandBuffer)
        {
            CmdWaitForAllWrites(commandBuffer);

            const VkBufferImageCopy region{
                .imageSubresource = { .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .layerCount = 1 },
                .imageExtent      = { width, height, 1 }
            };
            vkCmdCopyImageToBuffer(commandBuffer, image, layout, staging.GetHandle(), 1, &region);

            CmdMakeVisibleToHost(commandBuffer);
        });

        std::vector<std::byte> data(size);
        staging.GetData(data.data(), data.size());
        return data;
    }
}
