#include "Platform/Vulkan/VulkanPipeline.h"
#include "Platform/Vulkan/VulkanContext.h"
#include "Platform/Vulkan/VulkanDevice.h"
#include "Platform/Vulkan/VulkanSwapchain.h"
#include "Platform/Vulkan/VulkanShaderProgram.h"
#include "Platform/Vulkan/VulkanComputeShader.h"
#include "Platform/Vulkan/VulkanFrameData.h"
#include "Platform/Vulkan/VulkanDescriptorSetLayout.h"
#include "Platform/Vulkan/VulkanDescriptorAllocator.h"
#include "Platform/Vulkan/VulkanHelpers.h"
#include "Engine/Core/Log.h"
#include "Engine/Renderer/SceneUniforms.h"

#include <algorithm>
#include <array>
#include <format>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace ByteForge
{
    namespace
    {
        VkPrimitiveTopology ToVk(const PrimitiveTopology topology)
        {
            switch (topology)
            {
                case PrimitiveTopology::TriangleList:  return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
                case PrimitiveTopology::TriangleStrip: return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
                case PrimitiveTopology::LineList:      return VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
            }

            throw LogicError("Unknown PrimitiveTopology");
        }

        VkCullModeFlags ToVk(const CullMode mode)
        {
            switch (mode)
            {
                case CullMode::None:  return VK_CULL_MODE_NONE;
                case CullMode::Front: return VK_CULL_MODE_FRONT_BIT;
                case CullMode::Back:  return VK_CULL_MODE_BACK_BIT;
            }

            throw LogicError("Unknown CullMode");
        }

        VkPolygonMode ToVk(const PolygonMode mode)
        {
            return mode == PolygonMode::Line ? VK_POLYGON_MODE_LINE : VK_POLYGON_MODE_FILL;
        }

        VkFrontFace ToVk(const FrontFace frontFace)
        {
            switch (frontFace)
            {
                case FrontFace::Clockwise:        return VK_FRONT_FACE_CLOCKWISE;
                case FrontFace::CounterClockwise: return VK_FRONT_FACE_COUNTER_CLOCKWISE;
            }

            throw LogicError("Unknown FrontFace");
        }

        VkCompareOp ToVk(const CompareOp compareOp)
        {
            switch (compareOp)
            {
                case CompareOp::Less:        return VK_COMPARE_OP_LESS;
                case CompareOp::LessOrEqual: return VK_COMPARE_OP_LESS_OR_EQUAL;
                case CompareOp::Always:      return VK_COMPARE_OP_ALWAYS;
            }

            throw LogicError("Unknown CompareOp");
        }

        VkPipelineColorBlendAttachmentState ToVkBlendAttachment(const BlendMode blendMode, const bool writeEnabled)
        {
            const VkColorComponentFlags writeMask = writeEnabled
                                                  ? VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT
                                                  | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT
                                                  : 0;

            switch (blendMode)
            {
                case BlendMode::None:
                    return { .blendEnable = VK_FALSE, .colorWriteMask = writeMask };

                case BlendMode::Alpha:
                    return {
                        .blendEnable         = VK_TRUE,
                        .srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA,
                        .dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
                        .colorBlendOp        = VK_BLEND_OP_ADD,
                        .srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE,
                        .dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
                        .alphaBlendOp        = VK_BLEND_OP_ADD,
                        .colorWriteMask      = writeMask
                    };

                case BlendMode::Additive:
                    return {
                        .blendEnable         = VK_TRUE,
                        .srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA,
                        .dstColorBlendFactor = VK_BLEND_FACTOR_ONE,
                        .colorBlendOp        = VK_BLEND_OP_ADD,
                        .srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO,
                        .dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE,
                        .alphaBlendOp        = VK_BLEND_OP_ADD,
                        .colorWriteMask      = writeMask
                    };

                case BlendMode::Multiply:
                    return {
                        .blendEnable         = VK_TRUE,
                        .srcColorBlendFactor = VK_BLEND_FACTOR_DST_COLOR,
                        .dstColorBlendFactor = VK_BLEND_FACTOR_ZERO,
                        .colorBlendOp        = VK_BLEND_OP_ADD,
                        .srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO,
                        .dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE,
                        .alphaBlendOp        = VK_BLEND_OP_ADD,
                        .colorWriteMask      = writeMask
                    };

                case BlendMode::Premultiplied:
                    return {
                        .blendEnable         = VK_TRUE,
                        .srcColorBlendFactor = VK_BLEND_FACTOR_ONE,
                        .dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
                        .colorBlendOp        = VK_BLEND_OP_ADD,
                        .srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE,
                        .dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
                        .alphaBlendOp        = VK_BLEND_OP_ADD,
                        .colorWriteMask      = writeMask
                    };
            }

            throw LogicError("Unknown BlendMode");
        }

        const char* DescriptorTypeName(const VkDescriptorType type)
        {
            switch (type)
            {
                case VK_DESCRIPTOR_TYPE_SAMPLER:                return "sampler";
                case VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER: return "combined image sampler";
                case VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE:          return "sampled image";
                case VK_DESCRIPTOR_TYPE_STORAGE_IMAGE:          return "storage image";
                case VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER:         return "uniform buffer";
                case VK_DESCRIPTOR_TYPE_STORAGE_BUFFER:         return "storage buffer";
                default:                                        return "descriptor";
            }
        }

        void ValidateShaderResources(const ShaderReflection& reflection, const VkPhysicalDeviceLimits& limits,
                                     const ShaderKind kind)
        {
            u32 uniformBuffers = 0;
            u32 sampledImages = 0;
            u32 samplers = 0;
            u32 storageBuffers = 0;
            u32 storageImages = 0;

            for (const ReflectedDescriptorBinding& binding : reflection.Bindings)
            {
                if (binding.Set == 0)
                {
                    if (binding.Binding == 0 && binding.Type == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER)
                    {
                        if (binding.Size > sizeof(SceneUniforms))
                        {
                            throw Error(
                                "Uniform buffer '{}' (set 0, binding 0) is {} bytes, but the camera data has only {} "
                                "bytes (see SceneUniforms.h)", binding.Name, binding.Size, sizeof(SceneUniforms));
                        }
                        continue;
                    }

                    throw Error(
                        "Unsupported shader resource '{}' ({}, set 0, binding {}): set 0 only holds the scene "
                        "uniform buffer at binding 0", binding.Name, DescriptorTypeName(binding.Type), binding.Binding);
                }

                if (binding.Set == 1)
                {
                    switch (binding.Type)
                    {
                        case VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER: ++uniformBuffers; break;
                        case VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE:  ++sampledImages;  break;
                        case VK_DESCRIPTOR_TYPE_SAMPLER:        ++samplers;       break;

                        case VK_DESCRIPTOR_TYPE_STORAGE_BUFFER:
                            if (!binding.ReadOnly && kind != ShaderKind::Compute)
                            {
                                throw Error("'{}' (set 1, binding {}) is a RWStructuredBuffer, but only compute "
                                            "shaders may write storage buffers, use StructuredBuffer here",
                                            binding.Name, binding.Binding);
                            }
                            ++storageBuffers;
                            break;

                        case VK_DESCRIPTOR_TYPE_STORAGE_IMAGE:
                            if (kind != ShaderKind::Compute)
                            {
                                throw Error("'{}' (set 1, binding {}) is a RWTexture2D, but only compute shaders "
                                            "may write textures, use Texture2D here", binding.Name, binding.Binding);
                            }
                            ++storageImages;
                            break;

                        default:
                            throw Error(
                                "Unsupported shader resource '{}' ({}, set 1, binding {}): set 1 supports one "
                                "uniform buffer, Texture2D, SamplerState, StructuredBuffer and RWTexture2D resources",
                                binding.Name, DescriptorTypeName(binding.Type), binding.Binding);
                    }
                    continue;
                }

                throw Error(
                    "Unsupported shader resource '{}' (set {}, binding {}): only set 0 (camera) and set 1 (material) "
                    "are supported", binding.Name, binding.Set, binding.Binding);
            }

            if (uniformBuffers > 1)
                throw Error("A material can have at most one uniform buffer (its parameters) in set 1");

            if (sampledImages > VulkanDescriptorAllocator::MaxSampledImagesPerSet ||
                samplers > VulkanDescriptorAllocator::MaxSamplersPerSet)
            {
                throw Error(
                    "A material supports at most {} textures and {} samplers, but the shader declares {} and {}",
                    VulkanDescriptorAllocator::MaxSampledImagesPerSet, VulkanDescriptorAllocator::MaxSamplersPerSet,
                    sampledImages, samplers);
            }

            if (sampledImages > limits.maxPerStageDescriptorSampledImages ||
                samplers > limits.maxPerStageDescriptorSamplers)
            {
                throw Error("This GPU supports {} textures and {} samplers per shader stage, but the material shader "
                            "declares {} and {}", limits.maxPerStageDescriptorSampledImages,
                            limits.maxPerStageDescriptorSamplers, sampledImages, samplers);
            }

            if (storageBuffers > VulkanDescriptorAllocator::MaxStorageBuffersPerSet)
            {
                throw Error("A shader supports at most {} storage buffers in set 1, but it declares {}",
                            VulkanDescriptorAllocator::MaxStorageBuffersPerSet, storageBuffers);
            }

            if (storageBuffers > limits.maxPerStageDescriptorStorageBuffers)
            {
                throw Error("This GPU supports {} storage buffers per shader stage, but the shader declares {}",
                            limits.maxPerStageDescriptorStorageBuffers, storageBuffers);
            }

            if (storageImages > VulkanDescriptorAllocator::MaxStorageImagesPerSet)
            {
                throw Error("A shader supports at most {} storage textures in set 1, but it declares {}",
                            VulkanDescriptorAllocator::MaxStorageImagesPerSet, storageImages);
            }

            if (storageImages > limits.maxPerStageDescriptorStorageImages)
            {
                throw Error("This GPU supports {} storage textures per shader stage, but the shader declares {}",
                            limits.maxPerStageDescriptorStorageImages, storageImages);
            }

            for (const ReflectedDescriptorBinding& sampler : reflection.Bindings)
            {
                if (sampler.Set != 1 || sampler.Type != VK_DESCRIPTOR_TYPE_SAMPLER) continue;

                const std::string_view textureName = TextureNameOfSampler(sampler.Name);
                const bool hasTexture = !textureName.empty() &&
                    std::ranges::any_of(reflection.Bindings, [&](const ReflectedDescriptorBinding& other)
                    {
                        return other.Set == 1 && other.Type == VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE
                            && other.Name == textureName;
                    });

                if (!hasTexture)
                {
                    throw Error(
                        "Sampler '{}' (set 1, binding {}) does not belong to a texture: name a sampler "
                        "after its texture plus the suffix '{}', e.g. 'u_AlbedoSampler' for 'u_Albedo'",
                        sampler.Name, sampler.Binding, SamplerNameSuffix);
                }
            }
        }

        void ValidateWorkgroupSize(const std::array<u32, 3>& size, const VkPhysicalDeviceLimits& limits)
        {
            for (u32 axis = 0; axis < 3; ++axis)
            {
                if (size[axis] != 0 && size[axis] <= limits.maxComputeWorkGroupSize[axis]) continue;

                throw Error("[numthreads({}, {}, {})] exceeds this GPU's limit of {} threads along axis {}",
                            size[0], size[1], size[2], limits.maxComputeWorkGroupSize[axis], axis);
            }

            const u64 invocations = static_cast<u64>(size[0]) * size[1] * size[2];
            if (invocations > limits.maxComputeWorkGroupInvocations)
            {
                throw Error("[numthreads({}, {}, {})] runs {} threads per group, but this GPU supports at most {}",
                            size[0], size[1], size[2], invocations, limits.maxComputeWorkGroupInvocations);
            }
        }
    }

    VulkanPipeline::VulkanPipeline(const PipelineSpec& spec)
        : m_Device(VulkanContext::Get().GetDevice())
    {
        if (!spec.Shader)
            throw LogicError("PipelineSpec::Shader must not be null");

        if (spec.Shader->GetKind() != ShaderKind::Graphics)
            throw LogicError("Pipeline::Create needs a graphics shader, use Pipeline::CreateCompute for compute shaders");

        const auto& shader = static_cast<const VulkanShaderProgram&>(*spec.Shader);
        const ShaderReflection& reflection = shader.GetReflection();
        ValidateVertexLayout(reflection, spec.VertexLayout);

        VkPhysicalDeviceProperties deviceProperties;
        vkGetPhysicalDeviceProperties(m_Device.GetPhysicalDevice(), &deviceProperties);

        ValidateShaderResources(reflection, deviceProperties.limits, ShaderKind::Graphics);
        CreateMaterialSetLayout(reflection);
        CreatePipelineLayout(reflection.PushConstants);
        CreatePipeline(spec, shader);

        CORE_TRACE("Vulkan graphics pipeline created");
    }

    VulkanPipeline::VulkanPipeline(const ComputePipelineSpec& spec)
        : m_Device(VulkanContext::Get().GetDevice()), m_BindPoint(VK_PIPELINE_BIND_POINT_COMPUTE)
    {
        if (!spec.Shader)
            throw LogicError("ComputePipelineSpec::Shader must not be null");

        if (spec.Shader->GetKind() != ShaderKind::Compute)
            throw LogicError("Pipeline::CreateCompute needs a compute shader, load it with Shader::LoadCompute");

        const auto& shader = static_cast<const VulkanComputeShader&>(*spec.Shader);
        const ShaderReflection& reflection = shader.GetReflection();

        VkPhysicalDeviceProperties deviceProperties;
        vkGetPhysicalDeviceProperties(m_Device.GetPhysicalDevice(), &deviceProperties);

        ValidateShaderResources(reflection, deviceProperties.limits, ShaderKind::Compute);
        ValidateWorkgroupSize(shader.GetWorkgroupSize(), deviceProperties.limits);
        CreateMaterialSetLayout(reflection);
        CreatePipelineLayout(reflection.PushConstants);
        CreateComputePipeline(shader);

        m_WorkgroupSize = shader.GetWorkgroupSize();

        CORE_TRACE("Vulkan compute pipeline created");
    }

    VulkanPipeline::~VulkanPipeline()
    {
        if (m_Pipeline != nullptr)
            vkDestroyPipeline(m_Device.GetHandle(), m_Pipeline, nullptr);

        if (m_PipelineLayout != nullptr)
            vkDestroyPipelineLayout(m_Device.GetHandle(), m_PipelineLayout, nullptr);
    }

    VkDescriptorSetLayout VulkanPipeline::GetMaterialSetLayout() const
    {
        return m_MaterialSetLayout ? m_MaterialSetLayout->GetHandle() : nullptr;
    }

    void VulkanPipeline::CreateMaterialSetLayout(const ShaderReflection& reflection)
    {
        std::vector<VkDescriptorSetLayoutBinding> layoutBindings;

        for (const ReflectedDescriptorBinding& binding : reflection.Bindings)
        {
            if (binding.Set != 1) continue;

            layoutBindings.push_back({
                .binding         = binding.Binding,
                .descriptorType  = binding.Type,
                .descriptorCount = 1,
                .stageFlags      = binding.Stages
            });
            m_MaterialBindings.push_back(binding);
        }

        if (layoutBindings.empty()) return;

        m_MaterialSetLayout = MakeScope<VulkanDescriptorSetLayout>(m_Device, layoutBindings);
    }

    void VulkanPipeline::CreatePipelineLayout(const ReflectedPushConstants& pushConstants)
    {
        if ((pushConstants.Size > 0) != (pushConstants.Stages != 0))
            throw LogicError("Push constant size and stage flags must be specified together");

        VkPhysicalDeviceProperties deviceProperties;
        vkGetPhysicalDeviceProperties(m_Device.GetPhysicalDevice(), &deviceProperties);
        if (pushConstants.Size > deviceProperties.limits.maxPushConstantsSize)
        {
            throw Error("Push constant block is {} bytes, but the device supports only {}",
                        pushConstants.Size, deviceProperties.limits.maxPushConstantsSize);
        }

        const bool hasPushConstants = pushConstants.Size > 0;
        m_PushConstantStages = pushConstants.Stages;
        m_PushConstantSize = pushConstants.Size;

        const VkPushConstantRange pushConstantRange{
            .stageFlags = pushConstants.Stages,
            .offset     = 0,
            .size       = pushConstants.Size
        };

        const std::array<VkDescriptorSetLayout, 2> setLayouts{
            VulkanContext::Get().GetFrameData().GetLayoutHandle(),
            GetMaterialSetLayout()
        };

        const VkPipelineLayoutCreateInfo pipelineLayoutInfo{
            .sType                  = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
            .setLayoutCount         = m_MaterialSetLayout ? 2u : 1u,
            .pSetLayouts            = setLayouts.data(),
            .pushConstantRangeCount = hasPushConstants ? 1u : 0u,
            .pPushConstantRanges    = hasPushConstants ? &pushConstantRange : nullptr
        };

        VK_CHECK(vkCreatePipelineLayout(m_Device.GetHandle(), &pipelineLayoutInfo, nullptr, &m_PipelineLayout));
    }

    void VulkanPipeline::CreatePipeline(const PipelineSpec& spec, const VulkanShaderProgram& shader)
    {
        if (spec.ColorAttachments.empty() && spec.DepthFormat == ImageFormat::None)
            throw LogicError("PipelineSpec: a pipeline needs color attachments, a DepthFormat, or both");

        m_ColorFormats.clear();
        std::vector<VkPipelineColorBlendAttachmentState> blendAttachments;
        blendAttachments.reserve(spec.ColorAttachments.size());

        for (const ColorAttachment& attachment : spec.ColorAttachments)
        {
            const VkFormat format = attachment.Format == ImageFormat::Swapchain
                                  ? VulkanContext::Get().GetSwapchain().GetImageFormat()
                                  : ImageFormatToVk(attachment.Format);

            if (format == VK_FORMAT_UNDEFINED)
                throw LogicError("PipelineSpec: color attachment formats must not be None");

            if (IsIntegerFormat(format) && attachment.Blend != BlendMode::None)
                throw LogicError("PipelineSpec: integer color attachments cannot be blended");

            m_ColorFormats.push_back(format);
            blendAttachments.push_back(ToVkBlendAttachment(attachment.Blend, attachment.WriteEnabled));
        }

        m_DepthFormat = ImageFormatToVk(spec.DepthFormat);

        if ((spec.DepthTest || spec.DepthWrite) && m_DepthFormat == VK_FORMAT_UNDEFINED)
            throw LogicError("PipelineSpec: depth test or depth write requires a DepthFormat");

        const std::array<VkPipelineShaderStageCreateInfo, 2> shaderStages{
            VkPipelineShaderStageCreateInfo{
                .sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                .stage  = VK_SHADER_STAGE_VERTEX_BIT,
                .module = shader.GetVertexModule(),
                .pName  = shader.GetVertexEntryPoint().c_str()
            },
            VkPipelineShaderStageCreateInfo{
                .sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                .stage  = VK_SHADER_STAGE_FRAGMENT_BIT,
                .module = shader.GetFragmentModule(),
                .pName  = shader.GetFragmentEntryPoint().c_str()
            }
        };

        const VkVertexInputBindingDescription bindingDescription{
            .binding   = 0,
            .stride    = spec.VertexLayout.GetStride(),
            .inputRate = VK_VERTEX_INPUT_RATE_VERTEX
        };

        std::vector<VkVertexInputAttributeDescription> attributeDescriptions;
        const std::vector<ReflectedVertexInput>& inputs = shader.GetReflection().VertexInputs;
        u32 location = 0;
        for (const auto& element : spec.VertexLayout)
        {
            const u32 current = location++;
            const bool consumed = std::ranges::any_of(inputs, [current](const ReflectedVertexInput& input)
            {
                return input.Location == current;
            });
            if (!consumed) continue;

            attributeDescriptions.push_back({
                .location = current,
                .binding  = 0,
                .format   = ShaderDataTypeToVkFormat(element.Type),
                .offset   = static_cast<u32>(element.Offset)
            });
        }

        const VkPipelineVertexInputStateCreateInfo vertexInputInfo{
            .sType                           = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
            .vertexBindingDescriptionCount   = 1,
            .pVertexBindingDescriptions      = &bindingDescription,
            .vertexAttributeDescriptionCount = static_cast<u32>(attributeDescriptions.size()),
            .pVertexAttributeDescriptions    = attributeDescriptions.data()
        };

        const VkPipelineInputAssemblyStateCreateInfo inputAssembly{
            .sType                  = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
            .topology               = ToVk(spec.Topology),
            .primitiveRestartEnable = VK_FALSE
        };

        constexpr std::array<VkDynamicState, 2> dynamicStates{
            VK_DYNAMIC_STATE_VIEWPORT,
            VK_DYNAMIC_STATE_SCISSOR
        };

        const VkPipelineDynamicStateCreateInfo dynamicState{
            .sType             = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
            .dynamicStateCount = static_cast<u32>(dynamicStates.size()),
            .pDynamicStates    = dynamicStates.data()
        };

        constexpr VkPipelineViewportStateCreateInfo viewportState{
            .sType         = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
            .viewportCount = 1,
            .scissorCount  = 1
        };

        const VkPipelineRasterizationStateCreateInfo rasterizer{
            .sType                   = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
            .depthClampEnable        = VK_FALSE,
            .rasterizerDiscardEnable = VK_FALSE,
            .polygonMode             = ToVk(spec.Polygon),
            .cullMode                = ToVk(spec.Cull),
            .frontFace               = ToVk(spec.Front),
            .depthBiasEnable         = VK_FALSE,
            .lineWidth               = 1.0f
        };

        constexpr VkPipelineMultisampleStateCreateInfo multisampling{
            .sType                = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
            .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT,
            .sampleShadingEnable  = VK_FALSE
        };

        const VkPipelineColorBlendStateCreateInfo colorBlending{
            .sType           = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
            .logicOpEnable   = VK_FALSE,
            .attachmentCount = static_cast<u32>(blendAttachments.size()),
            .pAttachments    = blendAttachments.data()
        };

        const VkPipelineDepthStencilStateCreateInfo depthStencil{
            .sType            = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
            .depthTestEnable  = spec.DepthTest ? VK_TRUE : VK_FALSE,
            .depthWriteEnable = spec.DepthWrite ? VK_TRUE : VK_FALSE,
            .depthCompareOp   = ToVk(spec.DepthCompare)
        };

        const VkPipelineRenderingCreateInfo renderingInfo{
            .sType                   = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
            .colorAttachmentCount    = static_cast<u32>(m_ColorFormats.size()),
            .pColorAttachmentFormats = m_ColorFormats.data(),
            .depthAttachmentFormat   = m_DepthFormat
        };

        const VkGraphicsPipelineCreateInfo pipelineInfo{
            .sType               = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
            .pNext               = &renderingInfo,
            .stageCount          = static_cast<u32>(shaderStages.size()),
            .pStages             = shaderStages.data(),
            .pVertexInputState   = &vertexInputInfo,
            .pInputAssemblyState = &inputAssembly,
            .pViewportState      = &viewportState,
            .pRasterizationState = &rasterizer,
            .pMultisampleState   = &multisampling,
            .pDepthStencilState  = m_DepthFormat != VK_FORMAT_UNDEFINED ? &depthStencil : nullptr,
            .pColorBlendState    = &colorBlending,
            .pDynamicState       = &dynamicState,
            .layout              = m_PipelineLayout
        };

        VK_CHECK(vkCreateGraphicsPipelines(m_Device.GetHandle(), nullptr, 1, &pipelineInfo, nullptr, &m_Pipeline));
    }

    void VulkanPipeline::CreateComputePipeline(const VulkanComputeShader& shader)
    {
        const VkComputePipelineCreateInfo pipelineInfo{
            .sType  = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
            .stage  = {
                .sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                .stage  = VK_SHADER_STAGE_COMPUTE_BIT,
                .module = shader.GetModule(),
                .pName  = shader.GetEntryPoint().c_str()
            },
            .layout = m_PipelineLayout
        };

        VK_CHECK(vkCreateComputePipelines(m_Device.GetHandle(), nullptr, 1, &pipelineInfo, nullptr, &m_Pipeline));
    }
}
