#include "Platform/Vulkan/VulkanStorageBuffer.h"
#include "Platform/Vulkan/VulkanContext.h"
#include "Platform/Vulkan/VulkanDevice.h"
#include "Platform/Vulkan/VulkanFrameData.h"
#include "Platform/Vulkan/VulkanUploader.h"

namespace ByteForge
{
    namespace
    {
        constexpr VkBufferUsageFlags StorageBufferUsage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT
                                                        | VK_BUFFER_USAGE_TRANSFER_SRC_BIT
                                                        | VK_BUFFER_USAGE_TRANSFER_DST_BIT
                                                        | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT
                                                        | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT
                                                        | VK_BUFFER_USAGE_INDEX_BUFFER_BIT;
    }

    VulkanStorageBuffer::VulkanStorageBuffer(const u64 size)
    {
        const VulkanContext& context = VulkanContext::Get();

        if (size == 0)
            throw LogicError("StorageBuffer::Create: the size must not be zero");

        VkPhysicalDeviceProperties properties;
        vkGetPhysicalDeviceProperties(context.GetDevice().GetPhysicalDevice(), &properties);
        if (size > properties.limits.maxStorageBufferRange)
        {
            throw Error("StorageBuffer::Create: {} bytes exceed this GPU's storage buffer limit of {} bytes",
                        size, properties.limits.maxStorageBufferRange);
        }

        m_Buffer = MakeScope<VulkanBuffer>(context.GetAllocator(), size, StorageBufferUsage,
                                           VulkanBufferMemory::DeviceLocal);

        context.GetUploader().SubmitAndWait([&](const VkCommandBuffer commandBuffer)
        {
            vkCmdFillBuffer(commandBuffer, m_Buffer->GetHandle(), 0, VK_WHOLE_SIZE, 0);
        });
    }

    void VulkanStorageBuffer::SetDataRaw(const std::span<const std::byte> data, const u64 offset)
    {
        if (offset > GetSize() || data.size() > GetSize() - offset)
        {
            throw LogicError("StorageBuffer::SetData: {} bytes at offset {} exceed the buffer's {} bytes",
                             data.size(), offset, GetSize());
        }

        const u64 frame = VulkanContext::Get().GetFrameData().GetFrameNumber();
        if (m_Access.IsInFlight(frame, VulkanContext::GetFramesInFlight()))
        {
            throw LogicError("StorageBuffer::SetData: a frame in flight still uses the buffer; upload before the "
                             "buffer is used, or write it with a compute kernel");
        }

        VulkanContext::Get().GetUploader().UploadBuffer(*m_Buffer, data.data(), data.size(), offset);
        m_Access = {};
    }

    std::vector<std::byte> VulkanStorageBuffer::ReadData() const
    {
        VulkanContext& context = VulkanContext::Get();
        if (context.IsInFrame())
            throw LogicError("StorageBuffer::ReadData: the frame's commands have not run yet, read after EndFrame");

        context.WaitIdle();
        return context.GetUploader().DownloadBuffer(*m_Buffer);
    }
}
