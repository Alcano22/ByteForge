#include "Platform/Vulkan/VulkanShaderReflection.h"
#include "Platform/Vulkan/VulkanHelpers.h"

#include <spirv-reflect/spirv_reflect.h>

#include <algorithm>
#include <format>
#include <stdexcept>
#include <utility>

namespace ByteForge
{
    namespace
    {
        VkShaderStageFlagBits ToVkShaderStage(const ShaderStage stage)
        {
            switch (stage)
            {
                case ShaderStage::Vertex:   return VK_SHADER_STAGE_VERTEX_BIT;
                case ShaderStage::Fragment: return VK_SHADER_STAGE_FRAGMENT_BIT;
                case ShaderStage::Compute:  return VK_SHADER_STAGE_COMPUTE_BIT;
            }

            throw LogicError("Unknown ShaderStage");
        }

        const char* FormatToString(const VkFormat format)
        {
            switch (format)
            {
                case VK_FORMAT_R32_SFLOAT:          return "Float";
                case VK_FORMAT_R32G32_SFLOAT:       return "Float2";
                case VK_FORMAT_R32G32B32_SFLOAT:    return "Float3";
                case VK_FORMAT_R32G32B32A32_SFLOAT: return "Float4";
                case VK_FORMAT_R32_SINT:            return "Int";
                case VK_FORMAT_R32G32_SINT:         return "Int2";
                case VK_FORMAT_R32G32B32_SINT:      return "Int3";
                case VK_FORMAT_R32G32B32A32_SINT:   return "Int4";
                case VK_FORMAT_R8_UINT:             return "Bool";
                default:                            return "an unsupported format";
            }
        }

        ShaderDataType ToShaderDataType(const SpvReflectTypeDescription* type)
        {
            if (type == nullptr)
                return ShaderDataType::None;

            const SpvReflectTypeFlags flags = type->type_flags;
            if ((flags & (SPV_REFLECT_TYPE_FLAG_ARRAY | SPV_REFLECT_TYPE_FLAG_STRUCT)) != 0)
                return ShaderDataType::None;

            if ((flags & SPV_REFLECT_TYPE_FLAG_MATRIX) != 0)
            {
                const auto& matrix = type->traits.numeric.matrix;
                if (matrix.column_count == 4 && matrix.row_count == 4) return ShaderDataType::Mat4;
                if (matrix.column_count == 3 && matrix.row_count == 3) return ShaderDataType::Mat3;
                return ShaderDataType::None;
            }

            const u32 components = (flags & SPV_REFLECT_TYPE_FLAG_VECTOR) != 0
                                 ? type->traits.numeric.vector.component_count : 1;

            if ((flags & SPV_REFLECT_TYPE_FLAG_FLOAT) != 0)
            {
                switch (components)
                {
                    case 1: return ShaderDataType::Float;
                    case 2: return ShaderDataType::Float2;
                    case 3: return ShaderDataType::Float3;
                    case 4: return ShaderDataType::Float4;
                    default: return ShaderDataType::None;
                }
            }

            if ((flags & SPV_REFLECT_TYPE_FLAG_INT) != 0)
            {
                const bool isSigned = type->traits.numeric.scalar.signedness != 0;
                switch (components)
                {
                    case 1: return isSigned ? ShaderDataType::Int  : ShaderDataType::UInt;
                    case 2: return isSigned ? ShaderDataType::Int2 : ShaderDataType::UInt2;
                    case 3: return isSigned ? ShaderDataType::Int3 : ShaderDataType::UInt3;
                    case 4: return isSigned ? ShaderDataType::Int4 : ShaderDataType::UInt4;
                    default: return ShaderDataType::None;
                }
            }

            if ((flags & SPV_REFLECT_TYPE_FLAG_BOOL) != 0)
                return ShaderDataType::Bool;

            return ShaderDataType::None;
        }

        void CheckReflect(const SpvReflectResult result, const char* what)
        {
            if (result != SPV_REFLECT_RESULT_SUCCESS)
                throw Error("SPIRV-Reflect failed to {} (SpvReflectResult {})", what, static_cast<i32>(result));
        }

        template<typename T, typename Fn>
        std::vector<T*> Enumerate(Fn&& enumerate, const char* what)
        {
            u32 count = 0;
            CheckReflect(enumerate(&count, nullptr), what);

            std::vector<T*> items(count);
            CheckReflect(enumerate(&count, items.data()), what);
            return items;
        }
    }

    ShaderReflection ShaderReflection::Reflect(const std::span<const u32> spirv, const ShaderStage stage)
    {
        const spv_reflect::ShaderModule module(spirv.size_bytes(), spirv.data());
        CheckReflect(module.GetResult(), "parse SPIR-V");

        const VkShaderStageFlags vkStage = ToVkShaderStage(stage);
        ShaderReflection result;

        const auto bindings = Enumerate<SpvReflectDescriptorBinding>(
            [&](u32* count, SpvReflectDescriptorBinding** out)
            {
                return module.EnumerateDescriptorBindings(count, out);
            }, "enumerate descriptor bindings");

        for (const SpvReflectDescriptorBinding* binding : bindings)
        {
            if (binding->count != 1)
                throw Error("Descriptor arrays are not supported yet");

            if (binding->descriptor_type == SPV_REFLECT_DESCRIPTOR_TYPE_STORAGE_IMAGE &&
                binding->image.image_format == SpvImageFormatUnknown)
            {
                throw Error("RWTexture2D '{}' needs a format, e.g. [[vk::image_format(\"rgba16f\")]] "
                            "RWTexture2D<float4> {};", binding->name, binding->name);
            }

            ReflectedDescriptorBinding reflected{
                .Name     = binding->name != nullptr ? binding->name : "",
                .Set      = binding->set,
                .Binding  = binding->binding,
                .Type     = static_cast<VkDescriptorType>(binding->descriptor_type),
                .Stages   = vkStage,
                .Size     = binding->block.size,
                .ReadOnly = binding->resource_type == SPV_REFLECT_RESOURCE_FLAG_SRV ||
                            (binding->decoration_flags & SPV_REFLECT_DECORATION_NON_WRITABLE) != 0 ||
                            (binding->block.decoration_flags & SPV_REFLECT_DECORATION_NON_WRITABLE) != 0
            };

            for (u32 i = 0; i < binding->block.member_count; ++i)
            {
                const SpvReflectBlockVariable& member = binding->block.members[i];
                reflected.Members.push_back({
                    .Name   = member.name != nullptr ? member.name : "",
                    .Offset = member.offset,
                    .Size   = member.size,
                    .Type   = ToShaderDataType(member.type_description)
                });
            }

            result.Bindings.push_back(std::move(reflected));
        }

        const auto pushConstantBlocks = Enumerate<SpvReflectBlockVariable>(
            [&](u32* count, SpvReflectBlockVariable** out)
            {
                return module.EnumeratePushConstantBlocks(count, out);
            }, "enumerate push constant blocks");

        if (pushConstantBlocks.size() > 1)
            throw Error("A shader stage may declare at most one push constant block");

        if (!pushConstantBlocks.empty())
        {
            const SpvReflectBlockVariable* block = pushConstantBlocks.front();
            if (block->offset != 0)
                throw Error("Push constant blocks must start at offset 0");

            result.PushConstants = { .Stages = vkStage, .Size = block->size };
        }

        if (stage == ShaderStage::Compute)
        {
            const SpvReflectShaderModule& raw = module.GetShaderModule();
            if (raw.entry_point_count == 0)
                throw Error("A compute shader needs an entry point");

            const auto& size = raw.entry_points[0].local_size;
            result.WorkgroupSize = { size.x, size.y, size.z };
        }

        if (stage == ShaderStage::Vertex)
        {
            const auto inputs = Enumerate<SpvReflectInterfaceVariable>(
                [&](u32* count, SpvReflectInterfaceVariable** out)
                {
                    return module.EnumerateInputVariables(count, out);
                }, "enumerate input variables");

            for (const SpvReflectInterfaceVariable* input : inputs)
            {
                if (input->decoration_flags & SPV_REFLECT_DECORATION_BUILT_IN) continue;

                std::string name = input->name != nullptr ? input->name : "";
                if (name.starts_with("in.var."))
                    name.erase(0, 7);

                result.VertexInputs.push_back({
                    .Name     = std::move(name),
                    .Location = input->location,
                    .Format   = static_cast<VkFormat>(input->format)
                });
            }

            std::ranges::sort(result.VertexInputs, {}, &ReflectedVertexInput::Location);
        }

        return result;
    }

    ShaderReflection ShaderReflection::Merge(const ShaderReflection& vertex, const ShaderReflection& fragment)
    {
        ShaderReflection merged;
        merged.Bindings = vertex.Bindings;
        merged.VertexInputs = vertex.VertexInputs;

        for (const ReflectedDescriptorBinding& binding : fragment.Bindings)
        {
            const auto existing = std::ranges::find_if(merged.Bindings, [&](const auto& other)
            {
                return other.Set == binding.Set && other.Binding == binding.Binding;
            });

            if (existing == merged.Bindings.end())
            {
                merged.Bindings.push_back(binding);
                continue;
            }

            if (existing->Type != binding.Type || existing->Size != binding.Size)
            {
                throw Error("Descriptor (set {}, binding {}) is declared differently in the vertex and fragment shader",
                            binding.Set, binding.Binding);
            }

            existing->ReadOnly = existing->ReadOnly && binding.ReadOnly;
            existing->Stages |= binding.Stages;
        }

        merged.PushConstants.Stages = vertex.PushConstants.Stages | fragment.PushConstants.Stages;
        merged.PushConstants.Size = std::max(vertex.PushConstants.Size, fragment.PushConstants.Size);

        return merged;
    }

    void ValidateVertexLayout(const ShaderReflection& reflection, const BufferLayout& layout)
    {
        const auto& elements = layout.GetElements();

        for (const ReflectedVertexInput& input : reflection.VertexInputs)
        {
            if (input.Location >= elements.size())
            {
                throw Error("Vertex shader input '{}' (location {}) has no element in the vertex layout ({} elements)",
                            input.Name, input.Location, elements.size());
            }

            const BufferElement& element = elements[input.Location];
            const VkFormat provided = ShaderDataTypeToVkFormat(element.Type);

            if (input.Format != provided)
            {
                throw Error("Vertex shader input '{}' (location {}) expects {}, but layout element '{}' provides {}",
                            input.Name, input.Location, FormatToString(input.Format),
                            element.Name, FormatToString(provided));
            }
        }
    }

    ShaderMaterialLayout BuildMaterialLayout(const ShaderReflection& reflection)
    {
        ShaderMaterialLayout layout;
        std::vector<std::pair<u32, std::string>> textures;

        for (const ReflectedDescriptorBinding& binding : reflection.Bindings)
        {
            if (binding.Set != Shader::MaterialSet) continue;

            switch (binding.Type)
            {
                case VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER:
                    ++layout.UniformBlockCount;
                    for (const ReflectedBlockMember& member : binding.Members)
                        layout.Values.push_back({ member.Name, member.Type, member.Offset, member.Size });
                    break;

                case VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE:
                case VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:
                    textures.emplace_back(binding.Binding, binding.Name);
                    break;

                default:
                    break;
            }
        }

        std::ranges::sort(layout.Values, {}, &ShaderMaterialValue::Offset);
        std::ranges::sort(textures, {}, &std::pair<u32, std::string>::first);
        for (auto& [binding, name] : textures)
            layout.Textures.push_back(std::move(name));

        return layout;
    }
}
