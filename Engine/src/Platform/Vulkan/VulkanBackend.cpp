#include "Platform/Vulkan/VulkanContext.h"
#include "Platform/Vulkan/VulkanObject.h"
#include "Platform/Vulkan/VulkanDevice.h"
#include "Platform/Vulkan/VulkanFrameData.h"
#include "Platform/Vulkan/VulkanRenderer.h"
#include "Platform/Vulkan/VulkanVertexBuffer.h"
#include "Platform/Vulkan/VulkanIndexBuffer.h"
#include "Platform/Vulkan/VulkanUniformBuffer.h"
#include "Platform/Vulkan/VulkanStorageBuffer.h"
#include "Platform/Vulkan/VulkanStorageTexture.h"
#include "Platform/Vulkan/VulkanShaderProgram.h"
#include "Platform/Vulkan/VulkanComputeShader.h"
#include "Platform/Vulkan/VulkanShaderCompiler.h"
#include "Platform/Vulkan/VulkanPipeline.h"
#include "Platform/Vulkan/VulkanMaterial.h"
#include "Platform/Vulkan/VulkanTexture2D.h"
#include "Platform/Vulkan/VulkanTextureCube.h"
#include "Platform/Vulkan/VulkanTextureArray.h"
#include "Platform/Vulkan/VulkanRenderTarget.h"
#include "Platform/Vulkan/VulkanImGuiRenderer.h"
#include "Platform/Vulkan/VulkanSwapchain.h"
#include "Platform/Vulkan/VulkanHelpers.h"
#include "Renderer/ShaderSource.h"

namespace ByteForge
{
    Ref<VertexBuffer> VulkanContext::CreateVertexBuffer(const u32 size)
    {
        return MakeVulkanObject<VertexBuffer, VulkanVertexBuffer>(size);
    }

    Ref<VertexBuffer> VulkanContext::CreateVertexBuffer(const void* vertices, const u32 size)
    {
        return MakeVulkanObject<VertexBuffer, VulkanVertexBuffer>(vertices, size);
    }

    Ref<IndexBuffer> VulkanContext::CreateIndexBuffer(const std::span<const u32> indices)
    {
        return MakeVulkanObject<IndexBuffer, VulkanIndexBuffer>(indices);
    }

    Ref<UniformBuffer> VulkanContext::CreateUniformBuffer(const u32 size)
    {
        return MakeVulkanObject<UniformBuffer, VulkanUniformBuffer>(size);
    }

    Ref<StorageBuffer> VulkanContext::CreateStorageBuffer(const u64 size)
    {
        return MakeVulkanObject<StorageBuffer, VulkanStorageBuffer>(size);
    }

    Ref<StorageTexture> VulkanContext::CreateStorageTexture(const StorageTextureSpec& spec)
    {
        return MakeVulkanObject<StorageTexture, VulkanStorageTexture>(spec);
    }

    Ref<Shader> VulkanContext::CreateShader(const std::string& vertexSource, const std::string& fragmentSource)
    {
        return MakeVulkanObject<Shader, VulkanShaderProgram>(vertexSource, fragmentSource);
    }

    Ref<Shader> VulkanContext::CreateShader(const ShaderSource& source)
    {
        if (source.Kind == ShaderKind::Compute)
            return MakeVulkanObject<Shader, VulkanComputeShader>(source);

        return MakeVulkanObject<Shader, VulkanShaderProgram>(source);
    }

    ShaderBinaries VulkanContext::CompileShader(const ShaderSource& source)
    {
        if (source.Kind == ShaderKind::Compute)
            return VulkanComputeShader::Compile(source);

        return VulkanShaderProgram::Compile(source);
    }

    const std::string& VulkanContext::GetShaderCompilerIdentity() const { return VulkanShaderCompiler::GetIdentity(); }

    Ref<Pipeline> VulkanContext::CreatePipeline(const PipelineSpec& spec)
    {
        return MakeVulkanObject<Pipeline, VulkanPipeline>(spec);
    }

    Ref<Pipeline> VulkanContext::CreateComputePipeline(const ComputePipelineSpec& spec)
    {
        return MakeVulkanObject<Pipeline, VulkanPipeline>(spec);
    }

    Ref<Material> VulkanContext::CreateMaterial(const Ref<Pipeline>& pipeline)
    {
        return MakeVulkanObject<Material, VulkanMaterial>(pipeline);
    }

    Ref<Texture2D> VulkanContext::CreateTexture2D(const u32 width, const u32 height,
                                                  const std::span<const std::byte> pixels,
                                                  const TextureSettings& settings)
    {
        return MakeVulkanObject<Texture2D, VulkanTexture2D>(width, height, pixels, settings);
    }

    Ref<TextureCube> VulkanContext::CreateTextureCube(const TextureCubeSpec& spec)
    {
        return MakeVulkanObject<TextureCube, VulkanTextureCube>(spec);
    }

    Ref<TextureArray> VulkanContext::CreateTextureArray(const TextureArraySpec& spec)
    {
        return MakeVulkanObject<TextureArray, VulkanTextureArray>(spec);
    }

    Ref<RenderTarget> VulkanContext::CreateRenderTarget(const RenderTargetSpec& spec)
    {
        return MakeVulkanObject<RenderTarget, VulkanRenderTarget>(spec);
    }

    Scope<ImGuiRenderer> VulkanContext::CreateImGuiRenderer()
    {
        return MakeScope<VulkanImGuiRenderer>();
    }

    void VulkanContext::BeginScene(const SceneUniforms& uniforms)
    {
        m_FrameData->BeginScene(uniforms);
    }

    void VulkanContext::Submit(Material& material, const Mesh& mesh, const std::span<const std::byte> pushConstants,
                               const DrawRange& range)
    {
        m_Renderer->Submit(material, mesh, pushConstants, range);
    }

    void VulkanContext::SubmitIndirect(Material& material, const Mesh& mesh, const std::span<const std::byte> pushConstants,
                                       const StorageBuffer& arguments, const u64 offset)
    {
        m_Renderer->SubmitIndirect(material, mesh, pushConstants, arguments, offset);
    }

    void VulkanContext::Dispatch(Material& material, const DispatchSize& groups,
                                 const std::span<const std::byte> pushConstants)
    {
        m_Renderer->Dispatch(material, groups, pushConstants);
    }

    void VulkanContext::DispatchIndirect(Material& material, const std::span<const std::byte> pushConstants,
                                         const StorageBuffer& arguments, const u64 offset)
    {
        m_Renderer->DispatchIndirect(material, pushConstants, arguments, offset);
    }

    void VulkanContext::DispatchAndWait(Material& material, const DispatchSize& groups,
                                        const std::span<const std::byte> pushConstants)
    {
        if (m_InFrame)
        {
            throw LogicError("Renderer::DispatchAndWait: call it outside BeginFrame / EndFrame, "
                             "use Renderer::Dispatch inside frames");
        }

        m_Device->WaitIdle();
        m_Renderer->DispatchAndWait(material, groups, pushConstants, *m_Uploader);
    }

    void VulkanContext::BeginRenderTarget(const RenderTarget& target, const RenderTargetLoad load)
    {
        m_Renderer->BeginRenderTarget(target, load);
    }

    void VulkanContext::EndRenderTarget()
    {
        m_Renderer->EndRenderTarget();
    }

    void VulkanContext::WaitIdle()
    {
        m_Device->WaitIdle();
    }

    u64 VulkanContext::GetFrameNumber() const
    {
        return m_FrameData->GetFrameNumber();
    }

    bool VulkanContext::IsFrameSkipped() const
    {
        return m_Renderer->IsFrameSkipped();
    }

    bool VulkanContext::IsSwapchainSrgb() const
    {
        return IsSrgbFormat(m_Swapchain->GetImageFormat());
    }
}
