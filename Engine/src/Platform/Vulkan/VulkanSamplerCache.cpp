#include "Platform/Vulkan/VulkanSamplerCache.h"
#include "Platform/Vulkan/VulkanDevice.h"
#include "Platform/Vulkan/VulkanHelpers.h"

#include <initializer_list>
#include <span>

namespace ByteForge
{
    VulkanSamplerCache::VulkanSamplerCache(const VulkanDevice& device)
        : m_Device(device) {}

    VulkanSamplerCache::~VulkanSamplerCache()
    {
        for (const auto& samplers : { std::span<const VkSampler>(m_Samplers),
                                      std::span<const VkSampler>(m_ComparisonSamplers) })
        {
            for (const VkSampler sampler : samplers)
            {
                if (sampler != nullptr)
                    vkDestroySampler(m_Device.GetHandle(), sampler, nullptr);
            }
        }
    }

    VkSampler VulkanSamplerCache::Get(const TextureFilter filter, const TextureWrap wrap)
    {
        const usize index = static_cast<usize>(filter) * WrapCount + static_cast<usize>(wrap);

        VkSampler& sampler = m_Samplers.at(index);
        if (sampler != nullptr)
            return sampler;

        const bool nearest = filter == TextureFilter::Nearest;
        const VkFilter vkFilter = nearest ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
        const VkSamplerAddressMode addressMode = wrap == TextureWrap::Repeat
                                               ? VK_SAMPLER_ADDRESS_MODE_REPEAT
                                               : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;

        const VkSamplerCreateInfo samplerInfo{
            .sType        = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
            .magFilter    = vkFilter,
            .minFilter    = vkFilter,
            .mipmapMode   = nearest ? VK_SAMPLER_MIPMAP_MODE_NEAREST : VK_SAMPLER_MIPMAP_MODE_LINEAR,
            .addressModeU = addressMode,
            .addressModeV = addressMode,
            .addressModeW = addressMode,
            .maxLod       = VK_LOD_CLAMP_NONE
        };

        VK_CHECK(vkCreateSampler(m_Device.GetHandle(), &samplerInfo, nullptr, &sampler));
        return sampler;
    }

    VkSampler VulkanSamplerCache::GetComparison(const TextureFilter filter)
    {
        VkSampler& sampler = m_ComparisonSamplers.at(static_cast<usize>(filter));
        if (sampler != nullptr)
            return sampler;

        const VkFilter vkFilter = filter == TextureFilter::Nearest ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;

        const VkSamplerCreateInfo samplerInfo{
            .sType         = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
            .magFilter     = vkFilter,
            .minFilter     = vkFilter,
            .mipmapMode    = VK_SAMPLER_MIPMAP_MODE_NEAREST,
            .addressModeU  = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
            .addressModeV  = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
            .addressModeW  = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
            .compareEnable = VK_TRUE,
            .compareOp     = VK_COMPARE_OP_LESS_OR_EQUAL,
            .maxLod        = 0.0f
        };

        VK_CHECK(vkCreateSampler(m_Device.GetHandle(), &samplerInfo, nullptr, &sampler));
        return sampler;
    }
}
