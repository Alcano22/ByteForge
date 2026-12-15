#pragma once

#include "Engine/Renderer/Shader.h"
#include "Engine/Renderer/ShaderLibrary.h"
#include "Platform/Vulkan/VulkanShader.h"
#include "Platform/Vulkan/VulkanShaderReflection.h"

#include <vulkan/vulkan.h>

#include <string>

namespace ByteForge
{
    struct ShaderSource;

    class VulkanShaderProgram : public Shader
    {
    public:
        VulkanShaderProgram(const std::string& vertexSrc, const std::string& fragmentSrc);
        explicit VulkanShaderProgram(const ShaderSource& source);

        [[nodiscard]] static ShaderBinaries Compile(const ShaderSource& source);

        [[nodiscard]] VkShaderModule GetVertexModule() const { return m_Vertex.GetHandle(); }
        [[nodiscard]] VkShaderModule GetFragmentModule() const { return m_Fragment.GetHandle(); }
        [[nodiscard]] const std::string& GetVertexEntryPoint() const { return m_Vertex.GetEntryPoint(); }
        [[nodiscard]] const std::string& GetFragmentEntryPoint() const { return m_Fragment.GetEntryPoint(); }
        [[nodiscard]] const ShaderReflection& GetReflection() const { return m_Reflection; }
        [[nodiscard]] const ShaderMaterialLayout& GetMaterialLayout() const override { return m_MaterialLayout; }
        [[nodiscard]] ShaderKind GetKind() const override { return ShaderKind::Graphics; }

    private:
        VulkanShader m_Vertex;
        VulkanShader m_Fragment;
        ShaderReflection m_Reflection;
        ShaderMaterialLayout m_MaterialLayout;
    };
}
