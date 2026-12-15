#pragma once

#include "Engine/Renderer/TextureArray.h"
#include "Platform/Vulkan/VulkanImage.h"
#include "Platform/Vulkan/VulkanSampledTexture.h"

#include <vulkan/vulkan.h>

#include <vector>

namespace ByteForge
{
    class VulkanTextureArray : public TextureArray, public VulkanSampledTexture
    {
    public:
        explicit VulkanTextureArray(const TextureArraySpec& spec);
        ~VulkanTextureArray() override;

        [[nodiscard]] u32 GetWidth() const override { return m_Spec.Width; }
        [[nodiscard]] u32 GetHeight() const override { return m_Spec.Height; }
        [[nodiscard]] u32 GetLayerCount() const override { return m_Spec.Layers; }
        [[nodiscard]] ImageFormat GetFormat() const override { return m_Spec.Format; }

        [[nodiscard]] Ref<RenderTarget> GetLayerTarget(u32 layer) override;

        [[nodiscard]] VkImageView GetSampledView() const override { return m_Image->GetView(); }
        [[nodiscard]] VkSampler GetSampler() const override { return m_Sampler; }

    private:
        TextureArraySpec m_Spec;
        Scope<VulkanImage> m_Image;
        VkSampler m_Sampler = nullptr;
        std::vector<VkImageView> m_LayerViews;
    };
}
