#pragma once

#include "Engine/Core/NonCopyable.h"
#include "Engine/Renderer/StorageTexture.h"
#include "Platform/Vulkan/VulkanImage.h"
#include "Platform/Vulkan/VulkanSampledTexture.h"

#include <vulkan/vulkan.h>

namespace ByteForge
{
    class VulkanStorageTexture : public StorageTexture, public VulkanSampledTexture, NonCopyable
    {
    public:
        explicit VulkanStorageTexture(const StorageTextureSpec& spec);

        [[nodiscard]] u32 GetWidth() const override { return m_Spec.Width; }
        [[nodiscard]] u32 GetHeight() const override { return m_Spec.Height; }
        [[nodiscard]] u32 GetMipLevels() const override { return 1; }
        [[nodiscard]] TextureFilter GetFilter() const override { return m_Spec.Filter; }
        [[nodiscard]] ImageFormat GetFormat() const override { return m_Spec.Format; }
        [[nodiscard]] std::vector<std::byte> ReadPixels() const override;

        [[nodiscard]] VkImageView GetSampledView() const override { return m_Image->GetView(); }
        [[nodiscard]] VkSampler GetSampler() const override { return m_Sampler; }
        [[nodiscard]] VkImageLayout GetSampledLayout() const override { return VK_IMAGE_LAYOUT_GENERAL; }
        [[nodiscard]] StorageAccessState* GetAccessState() const override { return &m_Access; }

        [[nodiscard]] VkImage GetImage() const { return m_Image->GetHandle(); }
        [[nodiscard]] VkImageView GetStorageView() const { return m_Image->GetView(); }

    private:
        StorageTextureSpec m_Spec;
        Scope<VulkanImage> m_Image;
        VkSampler m_Sampler = nullptr;
        mutable StorageAccessState m_Access;
    };
}
