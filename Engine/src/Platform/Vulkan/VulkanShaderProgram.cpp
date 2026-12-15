#include "Platform/Vulkan/VulkanShaderProgram.h"
#include "Platform/Vulkan/VulkanContext.h"
#include "Platform/Vulkan/VulkanShaderCompiler.h"
#include "Renderer/ShaderSource.h"

namespace ByteForge
{
    namespace
    {
        constexpr const char* InlineEntryPoint  = "main";
        constexpr const char* FileVertexEntry   = "VSMain";
        constexpr const char* FileFragmentEntry = "PSMain";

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

    VulkanShaderProgram::VulkanShaderProgram(const std::string& vertexSrc, const std::string& fragmentSrc)
        : m_Vertex(VulkanContext::Get().GetDevice(), ShaderSource{ .Code = vertexSrc },
                   ShaderStage::Vertex, InlineEntryPoint),
          m_Fragment(VulkanContext::Get().GetDevice(), ShaderSource{ .Code = fragmentSrc },
                     ShaderStage::Fragment, InlineEntryPoint),
          m_Reflection(ShaderReflection::Merge(m_Vertex.GetReflection(), m_Fragment.GetReflection())),
          m_MaterialLayout(BuildMaterialLayout(m_Reflection)) {}

    VulkanShaderProgram::VulkanShaderProgram(const ShaderSource& source)
        : m_Vertex(VulkanContext::Get().GetDevice(), source, ShaderStage::Vertex, FileVertexEntry),
          m_Fragment(VulkanContext::Get().GetDevice(), source, ShaderStage::Fragment, FileFragmentEntry),
          m_Reflection(ShaderReflection::Merge(m_Vertex.GetReflection(), m_Fragment.GetReflection())),
          m_MaterialLayout(BuildMaterialLayout(m_Reflection)) {}

    ShaderBinaries VulkanShaderProgram::Compile(const ShaderSource& source)
    {
        const VulkanShaderCompiler& compiler = VulkanShaderCompiler::Get();
        return {
            .Vertex   = compiler.Compile(source, ShaderStage::Vertex, FileVertexEntry),
            .Fragment = compiler.Compile(source, ShaderStage::Fragment, FileFragmentEntry)
        };
    }
}
