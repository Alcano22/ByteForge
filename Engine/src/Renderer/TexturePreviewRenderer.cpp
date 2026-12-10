#include "Engine/Renderer/TexturePreviewRenderer.h"
#include "Engine/Renderer/MeshPrimitives.h"
#include "Engine/Renderer/MeshVertex.h"
#include "Engine/Renderer/Pipeline.h"
#include "Engine/Renderer/Renderer.h"
#include "Engine/Renderer/Shader.h"
#include "Renderer/BuiltInShaders.h"

namespace ByteForge
{
    namespace
    {
        constexpr ImageFormat TargetFormat = ImageFormat::RGBA8_SRGB;

        struct PreviewData
        {
            glm::vec4 View;
            glm::vec4 Region;
            glm::vec4 Channels;
            glm::vec4 Params;
        };
    }

    TexturePreviewRenderer::TexturePreviewRenderer()
    {
        m_Material = Material::Create(Pipeline::Create({
            .Shader           = Shader::Load(GetBuiltInShaderPath("TexturePreview.hlsl")),
            .VertexLayout     = MeshVertex::GetLayout(),
            .Cull             = CullMode::None,
            .ColorAttachments = { ColorAttachment{ .Format = TargetFormat } },
            .DepthFormat      = ImageFormat::None,
            .DepthTest        = false,
            .DepthWrite       = false
        }));
        m_FullscreenTriangle = MeshPrimitives::CreateFullscreenTriangle();
    }

    void TexturePreviewRenderer::Render(const Ref<Texture2D>& texture, const glm::uvec2 size,
                                        const TexturePreviewView& view)
    {
        if (!texture || size.x == 0 || size.y == 0) return;

        EnsureTarget(size);

        if (texture != m_Texture)
        {
            m_Material->SetTexture("u_Texture", texture);
            m_Texture = texture;
        }

        const PreviewData draw{
            .View     = glm::vec4(view.ViewMin, view.ViewMax),
            .Region   = glm::vec4(view.RegionMin, view.RegionMax),
            .Channels = glm::vec4(view.Channels),
            .Params   = glm::vec4(view.Lod, view.RawData ? 1.0f : 0.0f, view.ExactTexels ? 1.0f : 0.0f,
                                  static_cast<f32>(view.Mip))
        };

        Renderer::BeginRenderTarget(m_Target);
        Renderer::Submit(m_Material, m_FullscreenTriangle, draw);
        Renderer::EndRenderTarget();
    }

    void TexturePreviewRenderer::EnsureTarget(const glm::uvec2 size)
    {
        if (m_Target && m_Target->GetWidth() == size.x && m_Target->GetHeight() == size.y) return;

        m_Target = RenderTarget::Create({
            .Width        = size.x,
            .Height       = size.y,
            .ColorFormats = { TargetFormat },
            .DepthFormat  = ImageFormat::None,
            .ClearColor   = glm::vec4(0.0f)
        });
    }
}
