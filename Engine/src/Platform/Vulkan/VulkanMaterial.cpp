#include "Platform/Vulkan/VulkanMaterial.h"
#include "Platform/Vulkan/VulkanContext.h"
#include "Platform/Vulkan/VulkanDevice.h"
#include "Platform/Vulkan/VulkanDescriptorAllocator.h"
#include "Platform/Vulkan/VulkanFrameData.h"
#include "Platform/Vulkan/VulkanPipeline.h"
#include "Platform/Vulkan/VulkanTexture2D.h"
#include "Platform/Vulkan/VulkanSampledTexture.h"
#include "Platform/Vulkan/VulkanUniformBuffer.h"
#include "Platform/Vulkan/VulkanStorageBuffer.h"
#include "Platform/Vulkan/VulkanStorageTexture.h"

#include <algorithm>
#include <cstring>
#include <format>
#include <stdexcept>

namespace ByteForge
{
    VulkanMaterial::VulkanMaterial(const Ref<Pipeline>& pipeline)
        : m_Pipeline(pipeline)
    {
        if (!m_Pipeline)
            throw LogicError("Material::Create: the pipeline must not be null");

        const VulkanPipeline& vulkanPipeline = GetVulkanPipeline();
        const std::vector<ReflectedDescriptorBinding>& bindings = vulkanPipeline.GetMaterialBindings();
        if (bindings.empty()) return;

        constexpr u32 framesInFlight = VulkanContext::GetFramesInFlight();

        const ReflectedDescriptorBinding* parameterBinding = nullptr;

        for (const ReflectedDescriptorBinding& binding : bindings)
        {
            switch (binding.Type)
            {
                case VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER:
                    parameterBinding = &binding;
                    m_Members = binding.Members;
                    m_Shadow.assign(binding.Size, std::byte{ 0 });
                    m_Buffer = MakeScope<VulkanUniformBuffer>(binding.Size);
                    break;

                case VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE:
                    m_TextureSlots.push_back({ .Name = binding.Name, .ImageBinding = binding.Binding });
                    break;

                case VK_DESCRIPTOR_TYPE_STORAGE_BUFFER:
                    m_BufferSlots.push_back({ .Name = binding.Name, .Binding = binding.Binding,
                                              .ReadOnly = binding.ReadOnly });
                    break;

                case VK_DESCRIPTOR_TYPE_STORAGE_IMAGE:
                    m_ImageSlots.push_back({ .Name = binding.Name, .Binding = binding.Binding });
                    break;

                default: break;
            }
        }

        for (const ReflectedDescriptorBinding& binding : bindings)
        {
            if (binding.Type != VK_DESCRIPTOR_TYPE_SAMPLER) continue;

            const auto slot = std::ranges::find(m_TextureSlots, TextureNameOfSampler(binding.Name),
                                                &TextureSlot::Name);
            if (slot != m_TextureSlots.end())
                slot->SamplerBinding = binding.Binding;
        }

        m_FrameDirty.assign(framesInFlight, true);
        m_Sets = VulkanContext::Get().GetDescriptorAllocator().Allocate(vulkanPipeline.GetMaterialSetLayout(),
                                                                        framesInFlight);

        if (parameterBinding == nullptr) return;

        for (u32 frame = 0; frame < framesInFlight; ++frame)
        {
            const VkDescriptorBufferInfo bufferInfo{
                .buffer = m_Buffer->GetHandle(frame),
                .offset = 0,
                .range  = parameterBinding->Size
            };

            const VkWriteDescriptorSet write{
                .sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                .dstSet          = m_Sets[frame],
                .dstBinding      = parameterBinding->Binding,
                .descriptorCount = 1,
                .descriptorType  = parameterBinding->Type,
                .pBufferInfo     = &bufferInfo
            };

            vkUpdateDescriptorSets(VulkanContext::Get().GetDevice().GetHandle(), 1, &write, 0, nullptr);
        }
    }

    VulkanMaterial::~VulkanMaterial()
    {
        if (!m_Sets.empty())
            VulkanContext::Get().GetDescriptorAllocator().Free(m_Sets);
    }

    void VulkanMaterial::SetRaw(const std::string_view name, const std::span<const std::byte> data)
    {
        const auto member = std::ranges::find(m_Members, name, &ReflectedBlockMember::Name);
        if (member == m_Members.end())
            throw Error("Material has no parameter '{}'", name);

        if (data.size() != member->Size)
        {
            throw Error("Material parameter '{}' is {} bytes, but {} bytes were given",
                        name, member->Size, data.size());
        }

        std::byte* destination = m_Shadow.data() + member->Offset;
        if (std::memcmp(destination, data.data(), data.size()) == 0) return;

        if (m_LastDrawFrame == VulkanContext::Get().GetFrameData().GetFrameNumber())
        {
            throw LogicError(
                "Material parameter '{}' changed after the material was drawn in the same frame", name);
        }

        std::memcpy(destination, data.data(), data.size());
        std::ranges::fill(m_FrameDirty, true);
    }

    void VulkanMaterial::SetTexture(const std::string_view name, const Ref<Texture>& texture)
    {
        const auto slot = std::ranges::find(m_TextureSlots, name, &TextureSlot::Name);
        if (slot == m_TextureSlots.end())
        {
            std::string available;
            for (const TextureSlot& other : m_TextureSlots)
            {
                if (!available.empty())
                    available += ", ";
                available += other.Name;
            }

            throw Error(
                "Material has no texture '{}' (textures of this material: {}); note that the shader compiler "
                "removes resources the shader does not use", name, available.empty() ? "none" : available);
        }

        if (!texture)
            throw LogicError("Material texture '{}' must not be null", name);

        if (slot->Texture == texture) return;

        if (WasDrawnThisFrame())
        {
            throw LogicError(
                "Material texture '{}' changed after the material was drawn in the same frame", name);
        }

        const auto* sampled = dynamic_cast<const VulkanSampledTexture*>(texture.get());
        slot->Access = sampled != nullptr ? sampled->GetAccessState() : nullptr;
        slot->Texture = texture;
        std::ranges::fill(m_FrameDirty, true);
    }

    void VulkanMaterial::SetStorageBuffer(const std::string_view name, const Ref<StorageBuffer>& buffer)
    {
        const auto slot = std::ranges::find(m_BufferSlots, name, &StorageBufferSlot::Name);
        if (slot == m_BufferSlots.end())
        {
            std::string available;
            for (const StorageBufferSlot& other : m_BufferSlots)
            {
                if (!available.empty())
                    available += ", ";
                available += other.Name;
            }

            throw Error("Shader has no storage buffer '{}' (storage buffers: {}); note that the shader compiler "
                        "removes resources the shader does not use", name, available.empty() ? "none" : available);
        }

        if (!buffer)
            throw LogicError("Storage buffer '{}' must not be null", name);

        if (slot->Buffer == buffer) return;

        if (WasDrawnThisFrame())
            throw LogicError("Storage buffer '{}' changed after it was used in the same frame", name);

        slot->Buffer = buffer;
        std::ranges::fill(m_FrameDirty, true);
    }

    void VulkanMaterial::SetStorageTexture(const std::string_view name, const Ref<StorageTexture>& texture)
    {
        const auto slot = std::ranges::find(m_ImageSlots, name, &StorageImageSlot::Name);
        if (slot == m_ImageSlots.end())
        {
            if (std::ranges::contains(m_TextureSlots, name, &TextureSlot::Name))
            {
                SetTexture(name, texture);
                return;
            }

            throw Error("Shader has neither a RWTexture2D nor a Texture2D '{}'; note that the shader compiler "
                        "removes resources the shader does not use", name);
        }

        if (!texture)
            throw LogicError("Storage texture '{}' must not be null", name);

        if (slot->Texture == texture) return;

        if (WasDrawnThisFrame())
            throw LogicError("Storage texture '{}' changed after it was used in the same frame", name);

        slot->Texture = texture;
        std::ranges::fill(m_FrameDirty, true);
    }

    void VulkanMaterial::Flush()
    {
        for (const TextureSlot& slot : m_TextureSlots)
        {
            if (!slot.Texture)
                throw LogicError("Material texture '{}' was not set before drawing", slot.Name);
        }

        for (const StorageBufferSlot& slot : m_BufferSlots)
        {
            if (!slot.Buffer)
                throw LogicError("Storage buffer '{}' was not set before use", slot.Name);
        }

        for (const StorageImageSlot& slot : m_ImageSlots)
        {
            if (!slot.Texture)
                throw LogicError("Storage texture '{}' was not set before use", slot.Name);
        }

        m_LastDrawFrame = VulkanContext::Get().GetFrameData().GetFrameNumber();

        if (m_Sets.empty()) return;

        const u32 frame = VulkanContext::Get().GetCurrentFrameIndex();
        if (!m_FrameDirty[frame]) return;

        if (m_Buffer)
            m_Buffer->SetData(m_Shadow.data(), static_cast<u32>(m_Shadow.size()));

        WriteTextureDescriptors(frame);
        WriteStorageBufferDescriptors(frame);
        WriteStorageImageDescriptors(frame);

        m_FrameDirty[frame] = false;
    }

    const VulkanPipeline& VulkanMaterial::GetVulkanPipeline() const
    {
        return static_cast<const VulkanPipeline&>(*m_Pipeline);
    }

    VkDescriptorSet VulkanMaterial::GetDescriptorSet(const u32 frameIndex) const
    {
        return m_Sets.empty() ? nullptr : m_Sets[frameIndex];
    }

    bool VulkanMaterial::WasDrawnThisFrame() const
    {
        const VulkanContext& context = VulkanContext::Get();
        return context.IsInFrame() && m_LastDrawFrame == context.GetFrameData().GetFrameNumber();
    }

    void VulkanMaterial::WriteTextureDescriptors(const u32 frame) const
    {
        if (m_TextureSlots.empty()) return;

        std::vector<VkDescriptorImageInfo> imageInfos;
        imageInfos.reserve(m_TextureSlots.size() * 2);

        std::vector<VkWriteDescriptorSet> writes;
        writes.reserve(m_TextureSlots.size() * 2);

        for (const TextureSlot& slot : m_TextureSlots)
        {
            const auto* texture = dynamic_cast<const VulkanSampledTexture*>(slot.Texture.get());
            if (texture == nullptr)
                throw LogicError("Material texture '{}' is not a Vulkan texture", slot.Name);

            imageInfos.push_back({
                .imageView   = texture->GetSampledView(),
                .imageLayout = texture->GetSampledLayout()
            });
            writes.push_back({
                .sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                .dstSet          = m_Sets[frame],
                .dstBinding      = slot.ImageBinding,
                .descriptorCount = 1,
                .descriptorType  = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
                .pImageInfo      = &imageInfos.back()
            });

            if (slot.SamplerBinding == NoBinding) continue;

            imageInfos.push_back({ .sampler = texture->GetSampler() });
            writes.push_back({
                .sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                .dstSet          = m_Sets[frame],
                .dstBinding      = slot.SamplerBinding,
                .descriptorCount = 1,
                .descriptorType  = VK_DESCRIPTOR_TYPE_SAMPLER,
                .pImageInfo      = &imageInfos.back()
            });
        }

        vkUpdateDescriptorSets(VulkanContext::Get().GetDevice().GetHandle(),
                               static_cast<u32>(writes.size()), writes.data(), 0, nullptr);
    }

    void VulkanMaterial::WriteStorageBufferDescriptors(const u32 frame) const
    {
        if (m_BufferSlots.empty()) return;

        std::vector<VkDescriptorBufferInfo> bufferInfos;
        bufferInfos.reserve(m_BufferSlots.size());

        std::vector<VkWriteDescriptorSet> writes;
        writes.reserve(m_BufferSlots.size());

        for (const StorageBufferSlot& slot : m_BufferSlots)
        {
            const auto& buffer = static_cast<const VulkanStorageBuffer&>(*slot.Buffer);

            bufferInfos.push_back({ .buffer = buffer.GetHandle(), .offset = 0, .range = VK_WHOLE_SIZE });
            writes.push_back({
                .sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                .dstSet          = m_Sets[frame],
                .dstBinding      = slot.Binding,
                .descriptorCount = 1,
                .descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                .pBufferInfo     = &bufferInfos.back()
            });
        }

        vkUpdateDescriptorSets(VulkanContext::Get().GetDevice().GetHandle(),
                               static_cast<u32>(writes.size()), writes.data(), 0, nullptr);
    }

    void VulkanMaterial::WriteStorageImageDescriptors(const u32 frame) const
    {
        if (m_ImageSlots.empty()) return;

        std::vector<VkDescriptorImageInfo> imageInfos;
        imageInfos.reserve(m_ImageSlots.size());

        std::vector<VkWriteDescriptorSet> writes;
        writes.reserve(m_ImageSlots.size());

        for (const StorageImageSlot& slot : m_ImageSlots)
        {
            const auto& texture = static_cast<const VulkanStorageTexture&>(*slot.Texture);

            imageInfos.push_back({ .imageView = texture.GetStorageView(), .imageLayout = VK_IMAGE_LAYOUT_GENERAL });
            writes.push_back({
                .sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                .dstSet          = m_Sets[frame],
                .dstBinding      = slot.Binding,
                .descriptorCount = 1,
                .descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
                .pImageInfo      = &imageInfos.back()
            });
        }

        vkUpdateDescriptorSets(VulkanContext::Get().GetDevice().GetHandle(),
                               static_cast<u32>(writes.size()), writes.data(), 0, nullptr);
    }

    void VulkanMaterial::CollectStorageUses(std::vector<StorageUse>& uses) const
    {
        for (const StorageBufferSlot& slot : m_BufferSlots)
        {
            uses.push_back({ .State = &static_cast<const VulkanStorageBuffer&>(*slot.Buffer).GetAccessState(),
                             .Write = !slot.ReadOnly });
        }

        for (const StorageImageSlot& slot : m_ImageSlots)
        {
            uses.push_back({ .State = static_cast<const VulkanStorageTexture&>(*slot.Texture).GetAccessState(),
                             .Write = true });
        }

        for (const TextureSlot& slot : m_TextureSlots)
        {
            if (slot.Access != nullptr)
                uses.push_back({ .State = slot.Access, .Write = false });
        }
    }
}
