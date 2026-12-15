#include "Platform/Vulkan/VulkanDescriptorAllocator.h"
#include "Platform/Vulkan/VulkanDevice.h"
#include "Platform/Vulkan/VulkanHelpers.h"
#include "Engine/Core/Log.h"

#include <array>
#include <format>
#include <stdexcept>

namespace ByteForge
{
    VulkanDescriptorAllocator::VulkanDescriptorAllocator(const VulkanDevice& device)
        : m_Device(device) {}

    VulkanDescriptorAllocator::~VulkanDescriptorAllocator()
    {
        for (const VkDescriptorPool pool : m_Pools)
            vkDestroyDescriptorPool(m_Device.GetHandle(), pool, nullptr);
    }

    std::vector<VkDescriptorSet> VulkanDescriptorAllocator::Allocate(const VkDescriptorSetLayout layout,
                                                                     const u32 count)
    {
        if (count == 0 || count > SetsPerPool)
        {
            throw LogicError("Cannot allocate {} descriptor sets at once (maximum is {})",
                             count, SetsPerPool);
        }

        std::vector<VkDescriptorSet> sets(count);

        for (auto it = m_Pools.rbegin(); it != m_Pools.rend(); ++it)
        {
            const VkResult result = TryAllocate(*it, layout, sets);

            if (result == VK_SUCCESS)
            {
                for (const VkDescriptorSet set : sets)
                    m_PoolOfSet[set] = *it;

                return sets;
            }

            if (result != VK_ERROR_OUT_OF_POOL_MEMORY && result != VK_ERROR_FRAGMENTED_POOL)
                throw VulkanException(result, "vkAllocateDescriptorSets", __FILE__, __LINE__);
        }

        const VkDescriptorPool pool = CreatePool();
        m_Pools.push_back(pool);

        VK_CHECK(TryAllocate(pool, layout, sets));

        for (const VkDescriptorSet set : sets)
            m_PoolOfSet[set] = pool;

        return sets;
    }

    void VulkanDescriptorAllocator::Free(const std::span<const VkDescriptorSet> sets) noexcept
    {
        for (const VkDescriptorSet set : sets)
        {
            const auto it = m_PoolOfSet.find(set);
            if (it == m_PoolOfSet.end())
            {
                CORE_ERROR("VulkanDescriptorAllocator: tried to free a descriptor set that was not allocated here");
                continue;
            }

            if (const VkResult result = vkFreeDescriptorSets(m_Device.GetHandle(), it->second, 1, &set);
                result != VK_SUCCESS)
            {
                CORE_ERROR("VulkanDescriptorAllocator: vkFreeDescriptorSets failed ({})", VkResultToString(result));
            }

            m_PoolOfSet.erase(it);
        }
    }

    VkDescriptorPool VulkanDescriptorAllocator::CreatePool() const
    {
        constexpr std::array<VkDescriptorPoolSize, 5> poolSizes({
            { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, SetsPerPool * MaxUniformBuffersPerSet },
            { VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,  SetsPerPool * MaxSampledImagesPerSet  },
            { VK_DESCRIPTOR_TYPE_SAMPLER,        SetsPerPool * MaxSamplersPerSet       },
            { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SetsPerPool * MaxStorageBuffersPerSet },
            { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,  SetsPerPool * MaxStorageImagesPerSet  }
        });

        const VkDescriptorPoolCreateInfo poolInfo{
            .sType         = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
            .flags         = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT,
            .maxSets       = SetsPerPool,
            .poolSizeCount = static_cast<u32>(poolSizes.size()),
            .pPoolSizes    = poolSizes.data()
        };

        VkDescriptorPool pool = nullptr;
        VK_CHECK(vkCreateDescriptorPool(m_Device.GetHandle(), &poolInfo, nullptr, &pool));

        CORE_TRACE("Created descriptor pool for {} sets", SetsPerPool);
        return pool;
    }

    VkResult VulkanDescriptorAllocator::TryAllocate(const VkDescriptorPool pool, const VkDescriptorSetLayout layout,
                                                    std::vector<VkDescriptorSet>& sets) const
    {
        const std::vector<VkDescriptorSetLayout> layouts(sets.size(), layout);

        const VkDescriptorSetAllocateInfo allocInfo{
            .sType              = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
            .descriptorPool     = pool,
            .descriptorSetCount = static_cast<u32>(sets.size()),
            .pSetLayouts        = layouts.data()
        };

        return vkAllocateDescriptorSets(m_Device.GetHandle(), &allocInfo, sets.data());
    }
}
