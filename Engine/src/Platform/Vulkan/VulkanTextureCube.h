#pragma once

#include "Engine/Renderer/TextureCube.h"
#include "Platform/Vulkan/VulkanImage.h"
#include "Platform/Vulkan/VulkanSampledTexture.h"

#include <vulkan/vulkan.h>

#include <vector>

namespace ByteForge
{
    class VulkanTextureCube : public TextureCube, public VulkanSampledTexture
    {
    public:
        explicit VulkanTextureCube(const TextureCubeSpec& spec);
        ~VulkanTextureCube() override;

        [[nodiscard]] u32 GetSize() const override { return m_Spec.Size; }
        [[nodiscard]] u32 GetMipLevels() const override { return m_MipLevels; }
        [[nodiscard]] ImageFormat GetFormat() const override { return m_Spec.Format; }

        [[nodiscard]] Ref<RenderTarget> GetFaceTarget(u32 face, u32 mipLevel) override;

        [[nodiscard]] VkImageView GetSampledView() const override { return m_Image->GetView(); }
        [[nodiscard]] VkSampler GetSampler() const override { return m_Sampler; }

    private:
        [[nodiscard]] VkImageView GetFaceView(const u32 face, const u32 mipLevel) const
        {
            return m_FaceViews[static_cast<usize>(face) * m_MipLevels + mipLevel];
        }

    private:
        TextureCubeSpec m_Spec;
        u32 m_MipLevels = 1;
        Scope<VulkanImage> m_Image;
        VkSampler m_Sampler = nullptr;
        std::vector<VkImageView> m_FaceViews;
    };
}
