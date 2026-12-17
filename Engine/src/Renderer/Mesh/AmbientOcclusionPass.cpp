#include "Renderer/Mesh/AmbientOcclusionPass.h"
#include "Engine/Renderer/MeshVertex.h"
#include "Engine/Renderer/Pipeline.h"
#include "Engine/Renderer/Renderer.h"
#include "Renderer/BuiltInShaders.h"

#include <glm/gtc/matrix_access.hpp>

#include <algorithm>
#include <cmath>
#include <utility>

namespace ByteForge
{
    namespace
    {
        constexpr ImageFormat AmbientOcclusionFormat = ImageFormat::RG16F;

        struct AmbientOcclusionDraw
        {
            glm::mat4 InverseProjection;
            std::array<glm::vec4, 3> ViewRows;
            glm::vec4 Params;
        };
        static_assert(sizeof(AmbientOcclusionDraw) == 128, "AmbientOcclusionDraw must fit the guaranteed push constant size");

        struct AmbientOcclusionTemporalDraw
        {
            glm::vec4 Params;
        };

        constexpr f32 AoTemporalBlend = 0.1f;
        constexpr u64 AoNoiseFrames   = 64;

        Ref<Pipeline> CreateOcclusionPipeline(const char* file)
        {
            return Pipeline::Create({
                .Shader           = Shader::Load(GetBuiltInShaderPath(file), {}),
                .VertexLayout     = MeshVertex::GetLayout(),
                .Cull             = CullMode::None,
                .ColorAttachments = { { .Format = AmbientOcclusionFormat } },
                .DepthFormat      = ImageFormat::None,
                .DepthTest        = false,
                .DepthWrite       = false
            });
        }

        Ref<RenderTarget> CreateOcclusionTarget(const glm::uvec2 size)
        {
            return RenderTarget::Create({
                .Width        = size.x,
                .Height       = size.y,
                .ColorFormats = { AmbientOcclusionFormat },
                .DepthFormat  = ImageFormat::None,
                .ClearColor   = glm::vec4(1.0f)
            });
        }

        std::array<glm::vec4, 3> ViewRows(const glm::mat4& view)
        {
            return {{ glm::row(view, 0), glm::row(view, 1), glm::row(view, 2) }};
        }
    }

    AmbientOcclusionPass::AmbientOcclusionPass(Ref<Mesh> fullscreenTriangle)
        : m_FullscreenTriangle(std::move(fullscreenTriangle))
    {
        m_Material = Material::Create(CreateOcclusionPipeline("AmbientOcclusion.hlsl"));
        m_FilterMaterial = Material::Create(CreateOcclusionPipeline("AmbientOcclusionFilter.hlsl"));

        const Ref<Pipeline> temporal = CreateOcclusionPipeline("AmbientOcclusionTemporal.hlsl");
        const Ref<Pipeline> upsample = CreateOcclusionPipeline("AmbientOcclusionUpsample.hlsl");
        for (usize i = 0; i < 2; ++i)
        {
            m_TemporalMaterials[i] = Material::Create(temporal);
            m_UpsampleMaterials[i] = Material::Create(upsample);
        }
    }

    void AmbientOcclusionPass::EnsureTargets(const RenderTarget& prepass, const bool prepassResized,
                                             const bool halfResolution)
    {
        if (!prepassResized && m_Raw && halfResolution == m_HalfResolution) return;
        m_HalfResolution = halfResolution;

        const glm::uvec2 full{ prepass.GetWidth(), prepass.GetHeight() };
        const glm::uvec2 size = halfResolution ? glm::max((full + 1u) / 2u, glm::uvec2(1)) : full;

        m_Raw = CreateOcclusionTarget(size);
        m_Filtered = CreateOcclusionTarget(size);
        for (Ref<RenderTarget>& history : m_History)
            history = CreateOcclusionTarget(size);
        m_Full = CreateOcclusionTarget(full);
        m_HistoryValid = false;

        const Ref<Texture2D> depth = prepass.GetDepthTexture();
        m_Material->SetTexture("u_Depth", depth);
        m_Material->SetTexture("u_Normals", prepass.GetColorTexture(0));
        m_FilterMaterial->SetTexture("u_Source", m_Raw->GetColorTexture(0));

        const Ref<Texture2D> filtered = m_Filtered->GetColorTexture(0);
        const Ref<Texture2D> velocity = prepass.GetColorTexture(1);
        for (usize i = 0; i < 2; ++i)
        {
            m_TemporalMaterials[i]->SetTexture("u_Current", filtered);
            m_TemporalMaterials[i]->SetTexture("u_History", m_History[i]->GetColorTexture(0, TextureFilter::Linear));
            m_TemporalMaterials[i]->SetTexture("u_Velocity", velocity);

            m_UpsampleMaterials[i]->SetTexture("u_Source", m_History[i]->GetColorTexture(0));
            m_UpsampleMaterials[i]->SetTexture("u_Depth", depth);
        }

        m_Result = m_Full->GetColorTexture(0, TextureFilter::Linear);
    }

    void AmbientOcclusionPass::Render(const PrepassCamera& camera, const AmbientOcclusionSettings& settings)
    {
        constexpr AmbientOcclusionSettings defaults;

        const f32 radius = std::isfinite(settings.Radius)
                         ? std::clamp(settings.Radius, MinAmbientOcclusionRadius, MaxAmbientOcclusionRadius)
                         : defaults.Radius;
        const f32 intensity = std::isfinite(settings.Intensity)
                            ? std::clamp(settings.Intensity, 0.0f, MaxAmbientOcclusionIntensity)
                            : defaults.Intensity;

        const u64 frame = Renderer::GetFrameNumber();
        const f32 noiseFrame = static_cast<f32>(frame % AoNoiseFrames);

        const AmbientOcclusionDraw draw{
            .InverseProjection = glm::inverse(camera.Projection),
            .ViewRows          = ViewRows(camera.View),
            .Params            = glm::vec4(radius, intensity, noiseFrame, camera.Perspective ? 1.0f : 0.0f)
        };

        Renderer::BeginRenderTarget(m_Raw);
        Renderer::Submit(m_Material, m_FullscreenTriangle, draw);
        Renderer::EndRenderTarget();

        Renderer::BeginRenderTarget(m_Filtered);
        Renderer::Submit(m_FilterMaterial, m_FullscreenTriangle);
        Renderer::EndRenderTarget();

        const u32 read = m_HistoryIndex;
        const u32 write = 1 - read;
        const bool historyValid = m_HistoryValid && m_Frame + 1 == frame;

        Renderer::BeginRenderTarget(m_History[write]);
        Renderer::Submit(m_TemporalMaterials[read], m_FullscreenTriangle, AmbientOcclusionTemporalDraw{
            .Params = glm::vec4(historyValid ? 1.0f : 0.0f, AoTemporalBlend, 0.0f, 0.0f)
        });
        Renderer::EndRenderTarget();

        m_HistoryIndex = write;
        m_HistoryValid = true;

        Renderer::BeginRenderTarget(m_Full);
        Renderer::Submit(m_UpsampleMaterials[write], m_FullscreenTriangle, draw);
        Renderer::EndRenderTarget();

        m_Frame = frame;
    }
}
