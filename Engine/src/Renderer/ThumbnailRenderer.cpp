#include "Engine/Renderer/ThumbnailRenderer.h"
#include "Engine/Renderer/MeshPrimitives.h"
#include "Engine/Renderer/MeshVertex.h"
#include "Engine/Renderer/Pipeline.h"
#include "Engine/Renderer/Renderer.h"
#include "Engine/Renderer/Shader.h"
#include "Renderer/BuiltInShaders.h"

#include <algorithm>

namespace ByteForge
{
    namespace
    {
        constexpr u32 Supersampling = 2;

        constexpr ImageFormat OutputFormat       = ImageFormat::RGBA8_SRGB;
        constexpr ImageFormat TonemapDepthFormat = ImageFormat::Depth32F;

        TonemapSettings MakeSettings()
        {
            TonemapSettings settings;
            settings.AntiAliasing  = AntiAliasingMode::None;
            settings.Bloom.Enabled = false;
            return settings;
        }
    }

    ThumbnailRenderer::ThumbnailRenderer(const u32 size)
        : m_Size(std::max(size, 1u))
    {
        const glm::uvec2 sceneSize(m_Size * Supersampling);

        m_Tonemap = MakeScope<TonemapRenderer>(TonemapRendererSpec{
            .ColorFormat = OutputFormat,
            .DepthFormat = TonemapDepthFormat
        });
        m_Tonemap->Resize(sceneSize);

        m_Meshes = MakeScope<MeshRenderer>(MeshRendererSpec{
            .ColorFormat    = TonemapRenderer::SceneColorFormat,
            .VelocityFormat = TonemapRenderer::SceneVelocityFormat,
            .DepthFormat    = TonemapRenderer::SceneDepthFormat,
            .EntityIdFormat = m_Tonemap->GetSceneEntityIdFormat()
        });

        m_Tonemapped = RenderTarget::Create({
            .Width        = sceneSize.x,
            .Height       = sceneSize.y,
            .ColorFormats = { OutputFormat },
            .DepthFormat  = TonemapDepthFormat,
            .ClearColor   = glm::vec4(0.0f)
        });

        m_Output = RenderTarget::Create({
            .Width        = m_Size,
            .Height       = m_Size,
            .ColorFormats = { OutputFormat },
            .DepthFormat  = ImageFormat::None,
            .ClearColor   = glm::vec4(0.0f)
        });

        m_Compose = Material::Create(Pipeline::Create({
            .Shader           = Shader::Load(GetBuiltInShaderPath("ThumbnailCompose.hlsl")),
            .VertexLayout     = MeshVertex::GetLayout(),
            .Cull             = CullMode::None,
            .ColorAttachments = { ColorAttachment{ .Format = OutputFormat } },
            .DepthFormat      = ImageFormat::None,
            .DepthTest        = false,
            .DepthWrite       = false
        }));

        m_Compose->SetTexture("u_Color", m_Tonemapped->GetColorTexture(0));
        m_Compose->SetTexture("u_Depth", m_Tonemap->GetSceneTarget()->GetDepthTexture());

        m_FullscreenTriangle = MeshPrimitives::CreateFullscreenTriangle();
    }

    Ref<ColorReadback> ThumbnailRenderer::Render(const MeshCallback& prepare, const MeshCallback& draw)
    {
        if (Renderer::IsFrameSkipped())
            return nullptr;

        const TonemapSettings settings = MakeSettings();
        const Ref<RenderTarget>& scene = m_Tonemap->GetSceneTarget();
        const glm::uvec2 sceneSize{ scene->GetWidth(), scene->GetHeight() };

        m_Meshes->SetTemporalJitter(false, sceneSize);
        m_Meshes->SetSceneTarget(scene);

        prepare(*m_Meshes);

        if (m_Meshes->BeginDepthPrepass(sceneSize))
        {
            draw(*m_Meshes);
            m_Meshes->EndDepthPrepass();
        }

        Renderer::BeginRenderTarget(scene);
        draw(*m_Meshes);
        Renderer::EndRenderTarget();

        m_Tonemap->Prepare(settings);
        Renderer::BeginRenderTarget(m_Tonemapped);
        m_Tonemap->Draw(settings);
        Renderer::EndRenderTarget();

        Renderer::BeginRenderTarget(m_Output);
        Renderer::Submit(m_Compose, m_FullscreenTriangle);
        Renderer::EndRenderTarget();

        return m_Output->RequestReadColor(0);
    }
}
