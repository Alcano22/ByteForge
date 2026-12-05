#include "Engine/Renderer/TonemapRenderer.h"
#include "Engine/Renderer/MeshPrimitives.h"
#include "Engine/Renderer/MeshVertex.h"
#include "Engine/Renderer/Pipeline.h"
#include "Engine/Renderer/Renderer.h"
#include "Engine/Renderer/Shader.h"
#include "Renderer/BuiltInShaders.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace ByteForge
{
    namespace
    {
        struct TonemapDraw
        {
            f32 Exposure;
            i32 Mode;
            f32 _Pad[2];
        };

        struct ParamsDraw
        {
            glm::vec4 Params;
        };

        constexpr u32 VelocityAttachment = 1;
        constexpr u32 EntityIdAttachment = 2;

        constexpr ImageFormat LdrFormat = ImageFormat::RGBA8_UNORM;

        constexpr f32 TemporalBlend = 0.1f;

        TonemapDraw MakeTonemapDraw(const TonemapSettings& settings)
        {
            return {
                .Exposure = std::exp2(settings.Exposure),
                .Mode     = static_cast<i32>(settings.Mode),
                ._Pad     = {}
            };
        }

        Ref<Pipeline> CreateOffscreenPipeline(const char* file, std::vector<std::string> defines,
                                              const ImageFormat format)
        {
            return Pipeline::Create({
                .Shader           = Shader::Load(GetBuiltInShaderPath(file), std::move(defines)),
                .VertexLayout     = MeshVertex::GetLayout(),
                .Cull             = CullMode::None,
                .ColorAttachments = { ColorAttachment{ .Format = format } },
                .DepthFormat      = ImageFormat::None,
                .DepthTest        = false,
                .DepthWrite       = false
            });
        }
    }

    TonemapRenderer::TonemapRenderer(const TonemapRendererSpec& spec)
        : m_Spec(spec)
    {
        if (spec.ColorFormat == ImageFormat::None)
            throw LogicError("TonemapRendererSpec: a color format is required");

        const bool hasDepth = spec.DepthFormat != ImageFormat::None;

        const auto createComposite = [&](const char* file)
        {
            std::vector<ColorAttachment> attachments{
                ColorAttachment{ .Format = spec.ColorFormat, .Blend = BlendMode::Alpha }
            };
            std::vector<std::string> defines;
            if (spec.EntityIds)
            {
                attachments.push_back(ColorAttachment{ .Format = EntityIdFormat });
                defines.emplace_back("ENTITY_IDS");
            }

            return Material::Create(Pipeline::Create({
                .Shader           = Shader::Load(GetBuiltInShaderPath(file), std::move(defines)),
                .VertexLayout     = MeshVertex::GetLayout(),
                .Cull             = CullMode::None,
                .ColorAttachments = std::move(attachments),
                .DepthFormat      = spec.DepthFormat,
                .DepthTest        = hasDepth,
                .DepthWrite       = hasDepth,
                .DepthCompare     = CompareOp::Always
            }));
        };

        m_Material        = createComposite("Tonemap.hlsl");
        m_FxaaMaterial    = createComposite("FXAA.hlsl");
        m_SharpenMaterial = createComposite("Sharpen.hlsl");
        m_MotionMaterial  = createComposite("MotionDebug.hlsl");

        const Ref<Pipeline> ldrPipeline = CreateOffscreenPipeline("Tonemap.hlsl", { "LDR_OUTPUT" }, LdrFormat);
        m_LdrMaterial = Material::Create(ldrPipeline);
        for (Ref<Material>& material : m_ResolvedLdrMaterials)
            material = Material::Create(ldrPipeline);

        const Ref<Pipeline> resolvePipeline = CreateOffscreenPipeline("TemporalResolve.hlsl", {}, SceneColorFormat);
        for (Ref<Material>& material : m_ResolveMaterials)
            material = Material::Create(resolvePipeline);

        m_FullscreenTriangle = MeshPrimitives::CreateFullscreenTriangle();
    }

    void TonemapRenderer::Resize(const glm::uvec2 size)
    {
        if (m_SceneTarget && m_SceneTarget->GetWidth() == size.x && m_SceneTarget->GetHeight() == size.y) return;

        std::vector<ImageFormat> colorFormats{ SceneColorFormat, SceneVelocityFormat };
        if (m_Spec.EntityIds)
            colorFormats.push_back(EntityIdFormat);

        m_SceneTarget = RenderTarget::Create({
            .Width        = size.x,
            .Height       = size.y,
            .ColorFormats = std::move(colorFormats),
            .DepthFormat  = SceneDepthFormat,
            .ClearColor   = glm::vec4(0.0f)
        });

        const auto createOffscreen = [&](const ImageFormat format)
        {
            return RenderTarget::Create({
                .Width        = size.x,
                .Height       = size.y,
                .ColorFormats = { format },
                .DepthFormat  = ImageFormat::None,
                .ClearColor   = glm::vec4(0.0f)
            });
        };

        m_LdrTarget = createOffscreen(LdrFormat);
        for (Ref<RenderTarget>& history : m_History)
            history = createOffscreen(SceneColorFormat);
        m_HistoryValid = false;

        const Ref<Texture2D> color = m_SceneTarget->GetColorTexture(0);
        const Ref<Texture2D> velocity = m_SceneTarget->GetColorTexture(VelocityAttachment);
        const Ref<Texture2D> depth = m_SceneTarget->GetDepthTexture();
        const Ref<Texture2D> ldr = m_LdrTarget->GetColorTexture(0, TextureFilter::Linear);

        m_Material->SetTexture("u_Scene", color);
        m_Material->SetTexture("u_Depth", depth);

        m_LdrMaterial->SetTexture("u_Scene", color);
        m_FxaaMaterial->SetTexture("u_Ldr", ldr);
        m_FxaaMaterial->SetTexture("u_Depth", depth);

        for (u32 i = 0; i < 2; ++i)
        {
            m_ResolveMaterials[i]->SetTexture("u_Current", color);
            m_ResolveMaterials[i]->SetTexture("u_Velocity", velocity);
            m_ResolveMaterials[i]->SetTexture("u_Depth", depth);
            m_ResolveMaterials[i]->SetTexture("u_History", m_History[i]->GetColorTexture(0, TextureFilter::Linear));
            m_ResolvedLdrMaterials[i]->SetTexture("u_Scene", m_History[i]->GetColorTexture(0));
        }

        m_SharpenMaterial->SetTexture("u_Ldr", ldr);
        m_SharpenMaterial->SetTexture("u_Depth", depth);

        m_MotionMaterial->SetTexture("u_Scene", color);
        m_MotionMaterial->SetTexture("u_Velocity", velocity);
        m_MotionMaterial->SetTexture("u_Depth", depth);

        if (m_Spec.EntityIds)
        {
            const Ref<Texture2D> entityIds = m_SceneTarget->GetColorTexture(EntityIdAttachment);
            m_Material->SetTexture("u_EntityIds", entityIds);
            m_FxaaMaterial->SetTexture("u_EntityIds", entityIds);
            m_SharpenMaterial->SetTexture("u_EntityIds", entityIds);
            m_MotionMaterial->SetTexture("u_EntityIds", entityIds);
        }
    }

    void TonemapRenderer::Prepare(const TonemapSettings& settings)
    {
        if (!m_SceneTarget)
            throw LogicError("TonemapRenderer::Prepare: call Resize first");

        if (settings.AntiAliasing == AntiAliasingMode::TAA)
        {
            const u32 read = m_HistoryIndex;
            const u32 write = 1 - read;

            Renderer::BeginRenderTarget(m_History[write]);
            Renderer::Submit(m_ResolveMaterials[read], m_FullscreenTriangle, ParamsDraw{
                .Params = glm::vec4(m_HistoryValid ? 1.0f : 0.0f, TemporalBlend, 0.0f, 0.0f)
            });
            Renderer::EndRenderTarget();

            Renderer::BeginRenderTarget(m_LdrTarget);
            Renderer::Submit(m_ResolvedLdrMaterials[write], m_FullscreenTriangle, MakeTonemapDraw(settings));
            Renderer::EndRenderTarget();

            m_HistoryIndex = write;
            m_HistoryValid = true;
            return;
        }

        m_HistoryValid = false;

        if (settings.AntiAliasing != AntiAliasingMode::FXAA) return;

        Renderer::BeginRenderTarget(m_LdrTarget);
        Renderer::Submit(m_LdrMaterial, m_FullscreenTriangle, MakeTonemapDraw(settings));
        Renderer::EndRenderTarget();
    }

    void TonemapRenderer::Draw(const TonemapSettings& settings) const
    {
        if (!m_SceneTarget)
            throw LogicError("TonemapRenderer::Draw: call Resize before drawing");

        if (m_ShowMotion)
        {
            Renderer::Submit(m_MotionMaterial, m_FullscreenTriangle);
            return;
        }

        switch (settings.AntiAliasing)
        {
            case AntiAliasingMode::TAA:
                Renderer::Submit(m_SharpenMaterial, m_FullscreenTriangle, ParamsDraw{
                    .Params = glm::vec4(std::clamp(settings.Sharpness, 0.0f, 1.0f), 0.0f, 0.0f, 0.0f)
                });
                return;
            case AntiAliasingMode::FXAA:
                Renderer::Submit(m_FxaaMaterial, m_FullscreenTriangle);
                return;
            case AntiAliasingMode::None:
                break;
        }

        Renderer::Submit(m_Material, m_FullscreenTriangle, MakeTonemapDraw(settings));
    }

    const Ref<RenderTarget>& TonemapRenderer::GetSceneTarget() const
    {
        if (!m_SceneTarget)
            throw LogicError("TonemapRenderer::GetSceneTarget: call Resize first");

        return m_SceneTarget;
    }
}
