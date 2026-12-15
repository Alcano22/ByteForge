#include "Platform/Vulkan/VulkanTextureCube.h"
#include "Platform/Vulkan/VulkanContext.h"
#include "Platform/Vulkan/VulkanDevice.h"
#include "Platform/Vulkan/VulkanHelpers.h"
#include "Platform/Vulkan/VulkanObject.h"
#include "Platform/Vulkan/VulkanRenderTarget.h"
#include "Platform/Vulkan/VulkanSamplerCache.h"
#include "Platform/Vulkan/VulkanUploader.h"
#include "Engine/Core/Log.h"

#include <algorithm>
#include <bit>

namespace ByteForge
{
    VulkanTextureCube::VulkanTextureCube(const TextureCubeSpec& spec)
        : m_Spec(spec)
    {
        if (spec.Size == 0)
            throw LogicError("TextureCube: the size must be greater than zero");

        if (spec.Format != ImageFormat::RGBA16F && spec.Format != ImageFormat::RGBA8_UNORM)
            throw LogicError("TextureCube: only RGBA16F and RGBA8_UNORM are supported");

        const auto fullChain = static_cast<u32>(std::bit_width(spec.Size));
        m_MipLevels = spec.MipLevels == 0 ? fullChain : std::min(spec.MipLevels, fullChain);

        VulkanContext& context = VulkanContext::Get();
        const VulkanDevice& device = context.GetDevice();
        const VkFormat format = ImageFormatToVk(spec.Format);

        m_Image = MakeScope<VulkanImage>(device, context.GetAllocator(), VulkanImageSpec{
            .Width           = spec.Size,
            .Height          = spec.Size,
            .Format          = format,
            .Usage           = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
            .Aspect          = VK_IMAGE_ASPECT_COLOR_BIT,
            .MipLevels       = m_MipLevels,
            .ArrayLayers     = CubeFaceCount,
            .CubeCompatible  = true,
            .DedicatedMemory = false
        });

        m_FaceViews.reserve(static_cast<usize>(CubeFaceCount) * m_MipLevels);
        for (u32 face = 0; face < CubeFaceCount; ++face)
        {
            for (u32 mip = 0; mip < m_MipLevels; ++mip)
            {
                const VkImageViewCreateInfo viewInfo{
                    .sType            = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
                    .image            = m_Image->GetHandle(),
                    .viewType         = VK_IMAGE_VIEW_TYPE_2D,
                    .format           = format,
                    .subresourceRange = {
                        .aspectMask     = VK_IMAGE_ASPECT_COLOR_BIT,
                        .baseMipLevel   = mip,
                        .levelCount     = 1,
                        .baseArrayLayer = face,
                        .layerCount     = 1
                    }
                };

                VkImageView view = nullptr;
                VK_CHECK(vkCreateImageView(device.GetHandle(), &viewInfo, nullptr, &view));
                m_FaceViews.push_back(view);
            }
        }

        context.GetUploader().SubmitAndWait([&](const VkCommandBuffer commandBuffer)
        {
            CmdImageBarrier(commandBuffer, m_Image->GetHandle(),
                            VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                            VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE,
                            VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
                            VK_IMAGE_ASPECT_COLOR_BIT, 0, m_MipLevels, 0, CubeFaceCount);
        });

        m_Sampler = context.GetSamplerCache().Get(spec.Filter, TextureWrap::ClampToEdge);

        CORE_TRACE("Cube map created ({}x{}, mip levels: {})", spec.Size, spec.Size, m_MipLevels);
    }

    VulkanTextureCube::~VulkanTextureCube()
    {
        const VkDevice device = VulkanContext::Get().GetDevice().GetHandle();
        for (const VkImageView view : m_FaceViews)
            vkDestroyImageView(device, view, nullptr);
    }

    Ref<RenderTarget> VulkanTextureCube::GetFaceTarget(const u32 face, const u32 mipLevel)
    {
        if (face >= CubeFaceCount)
            throw LogicError("TextureCube::GetFaceTarget: face {} does not exist, a cube has {}", face, CubeFaceCount);

        if (mipLevel >= m_MipLevels)
            throw LogicError("TextureCube::GetFaceTarget: mip level {} does not exist, the cube has {}",
                             mipLevel, m_MipLevels);

        const u32 size = std::max(1u, m_Spec.Size >> mipLevel);
        return MakeVulkanObject<RenderTarget, VulkanRenderTarget>(VulkanBorrowedTarget{
            .Image      = m_Image->GetHandle(),
            .View       = GetFaceView(face, mipLevel),
            .Format     = m_Spec.Format,
            .Width      = size,
            .Height     = size,
            .MipLevel   = mipLevel,
            .Layer      = face,
            .ClearColor = glm::vec4(0.0f),
            .Owner      = shared_from_this()
        });
    }
}
