#pragma once

#include "Engine/Core/NonCopyable.h"
#include "Engine/Renderer/StorageBuffer.h"
#include "Renderer/StorageAccess.h"
#include "Platform/Vulkan/VulkanBuffer.h"

#include <vulkan/vulkan.h>

namespace ByteForge
{
    class VulkanStorageBuffer : public StorageBuffer, NonCopyable
    {
    public:
        explicit VulkanStorageBuffer(u64 size);

        void SetDataRaw(std::span<const std::byte> data, u64 offset) override;
        [[nodiscard]] u64 GetSize() const override { return m_Buffer->GetSize(); }

        [[nodiscard]] VkBuffer GetHandle() const { return m_Buffer->GetHandle(); }
        [[nodiscard]] std::vector<std::byte> ReadData() const override;

        [[nodiscard]] StorageAccessState& GetAccessState() const { return m_Access; }

    private:
        Scope<VulkanBuffer> m_Buffer;
        mutable StorageAccessState m_Access;
    };
}
