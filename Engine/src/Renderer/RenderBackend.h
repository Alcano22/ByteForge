#pragma once

#include "Engine/Core/Core.h"
#include "Engine/ImGui/ImGuiRenderer.h"
#include "Engine/Renderer/Buffer.h"
#include "Engine/Renderer/SceneUniforms.h"
#include "Engine/Renderer/DrawRange.h"
#include "Engine/Renderer/GraphicsContext.h"
#include "Engine/Renderer/Material.h"
#include "Engine/Renderer/Mesh.h"
#include "Engine/Renderer/Pipeline.h"
#include "Engine/Renderer/RenderTarget.h"
#include "Engine/Renderer/Shader.h"
#include "Engine/Renderer/Texture2D.h"
#include "Engine/Renderer/TextureCube.h"
#include "Engine/Renderer/TextureArray.h"
#include "Engine/Renderer/UniformBuffer.h"
#include "Engine/Renderer/ViewportRect.h"
#include "Engine/Renderer/DispatchSize.h"
#include "Engine/Renderer/StorageBuffer.h"
#include "Engine/Renderer/StorageTexture.h"
#include "Renderer/ShaderSource.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>

namespace ByteForge
{
    class RenderBackend : public GraphicsContext
    {
    public:
        [[nodiscard]] virtual Ref<VertexBuffer> CreateVertexBuffer(u32 size) = 0;
        [[nodiscard]] virtual Ref<VertexBuffer> CreateVertexBuffer(const void* vertices, u32 size) = 0;

        [[nodiscard]] virtual Ref<IndexBuffer> CreateIndexBuffer(std::span<const u32> indices) = 0;

        [[nodiscard]] virtual Ref<UniformBuffer> CreateUniformBuffer(u32 size) = 0;

        [[nodiscard]] virtual Ref<StorageBuffer> CreateStorageBuffer(u64 size) = 0;
        [[nodiscard]] virtual Ref<StorageTexture> CreateStorageTexture(const StorageTextureSpec& spec) = 0;

        [[nodiscard]] virtual Ref<Shader> CreateShader(const std::string& vertexSource,
                                                       const std::string& fragmentSource) = 0;
        [[nodiscard]] virtual Ref<Shader> CreateShader(const ShaderSource& source) = 0;

        [[nodiscard]] virtual ShaderBinaries CompileShader(const ShaderSource& source) = 0;
        [[nodiscard]] virtual const std::string& GetShaderCompilerIdentity() const = 0;

        [[nodiscard]] virtual Ref<Pipeline> CreatePipeline(const PipelineSpec& spec) = 0;
        [[nodiscard]] virtual Ref<Pipeline> CreateComputePipeline(const ComputePipelineSpec& spec) = 0;

        [[nodiscard]] virtual Ref<Material> CreateMaterial(const Ref<Pipeline>& pipeline) = 0;

        [[nodiscard]] virtual Ref<Texture2D> CreateTexture2D(u32 width, u32 height,
                                                             std::span<const std::byte> pixels,
                                                             const TextureSettings& settings) = 0;

        [[nodiscard]] virtual Ref<TextureCube> CreateTextureCube(const TextureCubeSpec& spec) = 0;

        [[nodiscard]] virtual Ref<TextureArray> CreateTextureArray(const TextureArraySpec& spec) = 0;

        [[nodiscard]] virtual Ref<RenderTarget> CreateRenderTarget(const RenderTargetSpec& spec) = 0;

        [[nodiscard]] virtual Scope<ImGuiRenderer> CreateImGuiRenderer() = 0;

        virtual void BeginFrame() = 0;
        virtual void EndFrame() = 0;
        virtual void BeginScene(const SceneUniforms& uniforms) = 0;
        virtual void Submit(Material& material, const Mesh& mesh, std::span<const std::byte> pushConstants,
                            const DrawRange& range) = 0;
        virtual void SubmitIndirect(Material& material, const Mesh& mesh, std::span<const std::byte> pushConstants,
                                    const StorageBuffer& arguments, u64 offset) = 0;
        virtual void Dispatch(Material& material, const DispatchSize& groups,
                              std::span<const std::byte> pushConstants) = 0;
        virtual void DispatchIndirect(Material& material, std::span<const std::byte> pushConstants,
                                      const StorageBuffer& arguments, u64 offset) = 0;
        virtual void DispatchAndWait(Material& material, const DispatchSize& groups,
                                     std::span<const std::byte> pushConstants) = 0;
        virtual void BeginRenderTarget(const RenderTarget& target, RenderTargetLoad load) = 0;
        virtual void EndRenderTarget() = 0;
        virtual void SetViewport(const std::optional<ViewportRect>& rect) = 0;
        virtual void SetTargetViewport(const ViewportRect& rect) = 0;
        virtual void OnFramebufferResized() = 0;
        virtual void WaitIdle() = 0;
        [[nodiscard]] virtual u64 GetFrameNumber() const = 0;
        [[nodiscard]] virtual bool IsFrameSkipped() const = 0;
        [[nodiscard]] virtual bool IsSwapchainSrgb() const = 0;

        [[nodiscard]] static RenderBackend& Get();
        [[nodiscard]] static RenderBackend* TryGet() { return s_Active; }

    protected:
        static void SetActive(RenderBackend* backend) { s_Active = backend; }

    private:
        static RenderBackend* s_Active;
    };
}
