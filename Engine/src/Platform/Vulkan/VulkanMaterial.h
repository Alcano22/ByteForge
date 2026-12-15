#pragma once

#include "Engine/Core/NonCopyable.h"
#include "Engine/Renderer/Material.h"
#include "Renderer/StorageAccess.h"
#include "Platform/Vulkan/VulkanShaderReflection.h"

#include <vulkan/vulkan.h>

#include <cstdint>
#include <limits>
#include <string>
#include <vector>

namespace ByteForge
{
    class VulkanPipeline;
    class VulkanUniformBuffer;

    class VulkanMaterial : public Material, NonCopyable
    {
    public:
        explicit VulkanMaterial(const Ref<Pipeline>& pipeline);
        ~VulkanMaterial() override;

        [[nodiscard]] const Ref<Pipeline>& GetPipeline() const override { return m_Pipeline; }

        void SetRaw(std::string_view name, std::span<const std::byte> data) override;
        void SetTexture(std::string_view name, const Ref<Texture>& texture) override;
        void SetStorageBuffer(std::string_view name, const Ref<StorageBuffer>& buffer) override;
        void SetStorageTexture(std::string_view name, const Ref<StorageTexture>& texture) override;

        void CollectStorageUses(std::vector<StorageUse>& uses) const;

        void Flush();

        [[nodiscard]] const VulkanPipeline& GetVulkanPipeline() const;

        [[nodiscard]] VkDescriptorSet GetDescriptorSet(u32 frameIndex) const;

    private:
        [[nodiscard]] bool WasDrawnThisFrame() const;

        void WriteTextureDescriptors(u32 frame) const;
        void WriteStorageBufferDescriptors(u32 frame) const;
        void WriteStorageImageDescriptors(u32 frame) const;

    private:
        static constexpr u32 NoBinding = std::numeric_limits<u32>::max();

        struct TextureSlot
        {
            std::string Name;
            u32 ImageBinding = 0;
            u32 SamplerBinding = NoBinding;
            Ref<Texture> Texture;
            StorageAccessState* Access = nullptr;
        };

        struct StorageBufferSlot
        {
            std::string Name;
            u32 Binding = 0;
            bool ReadOnly = true;
            Ref<StorageBuffer> Buffer;
        };

        struct StorageImageSlot
        {
            std::string Name;
            u32 Binding = 0;
            Ref<StorageTexture> Texture;
        };

        Ref<Pipeline> m_Pipeline;

        std::vector<ReflectedBlockMember> m_Members;
        std::vector<std::byte> m_Shadow;
        std::vector<TextureSlot> m_TextureSlots;
        std::vector<StorageBufferSlot> m_BufferSlots;
        std::vector<StorageImageSlot> m_ImageSlots;
        std::vector<bool> m_FrameDirty;
        Scope<VulkanUniformBuffer> m_Buffer;
        std::vector<VkDescriptorSet> m_Sets;

        u64 m_LastDrawFrame = std::numeric_limits<u64>::max();
    };
}
