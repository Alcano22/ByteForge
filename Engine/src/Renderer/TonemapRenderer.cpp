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
    }

    TonemapRenderer::TonemapRenderer(const TonemapRendererSpec& spec)
        : m_Spec(spec)
    {
        if (spec.ColorFormat == ImageFormat::None)
            throw LogicError("TonemapRendererSpec: a color format is required");

        const bool hasDepth = spec.DepthFormat != ImageFormat::None;

        std::vector<ColorAttachment> attachments{
            ColorAttachment{ .Format = spec.ColorFormat, .Blend = BlendMode::Alpha }
        };
        std::vector<std::string> defines;
        if (spec.EntityIds)
        {
            attachments.push_back(ColorAttachment{ .Format = EntityIdFormat });
            defines.emplace_back("ENTITY_IDS");
        }

        m_Material = Material::Create(Pipeline::Create({
            .Shader           = Shader::Load(GetBuiltInShaderPath("Tonemap.hlsl"), std::move(defines)),
            .VertexLayout     = MeshVertex::GetLayout(),
            .Cull             = CullMode::None,
            .ColorAttachments = std::move(attachments),
            .DepthFormat      = spec.DepthFormat,
            .DepthTest        = hasDepth,
            .DepthWrite       = hasDepth,
            .DepthCompare     = CompareOp::Always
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

        m_Material->SetTexture("u_Scene", m_SceneTarget->GetColorTexture(0));
        m_Material->SetTexture("u_Depth", m_SceneTarget->GetDepthTexture());
        if (m_Spec.EntityIds)
            m_Material->SetTexture("u_EntityIds", m_SceneTarget->GetColorTexture(EntityIdAttachment));
    }

    void TonemapRenderer::Draw(const TonemapSettings& settings) const
    {
        if (!m_SceneTarget)
            throw LogicError("TonemapRenderer::Draw: call Resize before drawing");

        Renderer::Submit(m_Material, m_FullscreenTriangle, TonemapDraw{
            .Exposure = std::exp2(settings.Exposure),
            .Mode     = static_cast<i32>(settings.Mode),
            ._Pad     = {}
        });
    }

    const Ref<RenderTarget>& TonemapRenderer::GetSceneTarget() const
    {
        if (!m_SceneTarget)
            throw LogicError("TonemapRenderer::GetSceneTarget: call Resize first");

        return m_SceneTarget;
    }
}
