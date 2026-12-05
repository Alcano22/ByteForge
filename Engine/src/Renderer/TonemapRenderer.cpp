#include "Engine/Renderer/TonemapRenderer.h"
#include "Engine/Renderer/MeshPrimitives.h"
#include "Engine/Renderer/MeshVertex.h"
#include "Engine/Renderer/Pipeline.h"
#include "Engine/Renderer/Renderer.h"
#include "Engine/Renderer/Shader.h"
#include "Renderer/BuiltInShaders.h"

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

        constexpr u32 EntityIdAttachment = 1;

        constexpr ImageFormat LdrFormat = ImageFormat::RGBA8_UNORM;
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

        m_Material = createComposite("Tonemap.hlsl");
        m_FxaaMaterial = createComposite("FXAA.hlsl");

        m_LdrMaterial = Material::Create(Pipeline::Create({
            .Shader           = Shader::Load(GetBuiltInShaderPath("Tonemap.hlsl"), { "LDR_OUTPUT" }),
            .VertexLayout     = MeshVertex::GetLayout(),
            .Cull             = CullMode::None,
            .ColorAttachments = { ColorAttachment{ .Format = LdrFormat } },
            .DepthFormat      = ImageFormat::None,
            .DepthTest        = false,
            .DepthWrite       = false
        }));

        m_FullscreenTriangle = MeshPrimitives::CreateFullscreenTriangle();
    }

    void TonemapRenderer::Resize(const glm::uvec2 size)
    {
        if (m_SceneTarget && m_SceneTarget->GetWidth() == size.x && m_SceneTarget->GetHeight() == size.y) return;

        std::vector<ImageFormat> colorFormats{ SceneColorFormat };
        if (m_Spec.EntityIds)
            colorFormats.push_back(EntityIdFormat);

        m_SceneTarget = RenderTarget::Create({
            .Width        = size.x,
            .Height       = size.y,
            .ColorFormats = std::move(colorFormats),
            .DepthFormat  = SceneDepthFormat,
            .ClearColor   = glm::vec4(0.0f)
        });

        m_LdrTarget = RenderTarget::Create({
            .Width        = size.x,
            .Height       = size.y,
            .ColorFormats = { LdrFormat },
            .DepthFormat  = ImageFormat::None,
            .ClearColor   = glm::vec4(0.0f)
        });

        const Ref<Texture2D> depth = m_SceneTarget->GetDepthTexture();

        m_Material->SetTexture("u_Scene", m_SceneTarget->GetColorTexture(0));
        m_Material->SetTexture("u_Depth", depth);

        m_LdrMaterial->SetTexture("u_Scene", m_SceneTarget->GetColorTexture(0));
        m_FxaaMaterial->SetTexture("u_Ldr", m_LdrTarget->GetColorTexture(0, TextureFilter::Linear));
        m_FxaaMaterial->SetTexture("u_Depth", depth);

        if (m_Spec.EntityIds)
        {
            const Ref<Texture2D> entityIds = m_SceneTarget->GetColorTexture(EntityIdAttachment);
            m_Material->SetTexture("u_EntityIds", entityIds);
            m_FxaaMaterial->SetTexture("u_EntityIds", entityIds);
        }
    }

    void TonemapRenderer::Draw(const TonemapSettings& settings) const
    {
        if (!m_SceneTarget)
            throw LogicError("TonemapRenderer::Draw: call Resize before drawing");

        if (settings.AntiAliasing == AntiAliasingMode::FXAA)
        {
            Renderer::Submit(m_FxaaMaterial, m_FullscreenTriangle);
            return;
        }

        Renderer::Submit(m_Material, m_FullscreenTriangle, TonemapDraw{
            .Exposure = std::exp2(settings.Exposure),
            .Mode     = static_cast<i32>(settings.Mode),
            ._Pad     = {}
        });
    }

    void TonemapRenderer::Prepare(const TonemapSettings& settings) const
    {
        if (settings.AntiAliasing != AntiAliasingMode::FXAA) return;

        if (!m_SceneTarget)
            throw LogicError("TonemapRenderer::Prepare: call Resize first");

        Renderer::BeginRenderTarget(m_LdrTarget);
        Renderer::Submit(m_LdrMaterial, m_FullscreenTriangle, TonemapDraw{
            .Exposure = std::exp2(settings.Exposure),
            .Mode     = static_cast<i32>(settings.Mode),
            ._Pad     = {}
        });
        Renderer::EndRenderTarget();
    }

    const Ref<RenderTarget>& TonemapRenderer::GetSceneTarget() const
    {
        if (!m_SceneTarget)
            throw LogicError("TonemapRenderer::GetSceneTarget: call Resize first");

        return m_SceneTarget;
    }
}
