#include "Engine/Renderer/TonemapRenderer.h"
#include "Engine/Renderer/MeshPrimitives.h"
#include "Engine/Renderer/MeshVertex.h"
#include "Engine/Renderer/Pipeline.h"
#include "Engine/Renderer/Renderer.h"
#include "Engine/Renderer/Shader.h"
#include "Renderer/BuiltInShaders.h"

#include <glm/common.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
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
            f32 BloomIntensity;
            f32 LensDirtIntensity;
            glm::vec4 BloomTint;
        };

        struct ParamsDraw
        {
            glm::vec4 Params;
        };

        constexpr u32 VelocityAttachment = 1;
        constexpr u32 EntityIdAttachment = 2;

        constexpr ImageFormat LdrFormat = ImageFormat::RGBA8_UNORM;

        constexpr f32 TemporalBlend = 0.1f;

        constexpr u32 MaxBloomLevels = 7;

        bool IsBloomActive(const BloomSettings& bloom)
        {
            return bloom.Enabled && bloom.Intensity > 0.0f;
        }

        u32 BloomLevelCount(const glm::uvec2 size)
        {
            const u32 shortest = std::min(size.x, size.y);
            u32 count = 0;
            while (count < MaxBloomLevels && (shortest >> (count + 1)) >= 2)
                ++count;
            return std::max(count, 2u);
        }

        TonemapDraw MakeTonemapDraw(const TonemapSettings& settings)
        {
            const bool bloom = IsBloomActive(settings.Bloom);
            const f32 dirt = settings.Bloom.LensDirtIntensity;
            return {
                .Exposure          = std::exp2(settings.Exposure),
                .Mode              = static_cast<i32>(settings.Mode),
                .BloomIntensity    = bloom ? std::clamp(settings.Bloom.Intensity, 0.0f, 1.0f) : 0.0f,
                .LensDirtIntensity = std::isfinite(dirt) ? std::clamp(dirt, 0.0f, MaxLensDirtIntensity) : 0.0f,
                .BloomTint         = glm::vec4(glm::max(settings.Bloom.Tint, glm::vec3(0.0f)), 0.0f)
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

        m_Material = createComposite("Tonemap.hlsl");
        m_FxaaMaterial = createComposite("FXAA.hlsl");
        m_SharpenMaterial = createComposite("Sharpen.hlsl");
        m_MotionMaterial = createComposite("MotionDebug.hlsl");

        const Ref<Pipeline> ldrPipeline = CreateOffscreenPipeline("Tonemap.hlsl", { "LDR_OUTPUT" }, LdrFormat);
        m_LdrMaterial = Material::Create(ldrPipeline);
        for (Ref<Material>& material : m_ResolvedLdrMaterials)
            material = Material::Create(ldrPipeline);

        const Ref<Pipeline> resolvePipeline = CreateOffscreenPipeline("TemporalResolve.hlsl", {}, SceneColorFormat);
        for (Ref<Material>& material : m_ResolveMaterials)
            material = Material::Create(resolvePipeline);

        m_BloomFirstPipeline = CreateOffscreenPipeline("BloomDownsample.hlsl", { "KARIS_AVERAGE" }, SceneColorFormat);
        m_BloomDownPipeline = CreateOffscreenPipeline("BloomDownsample.hlsl", {}, SceneColorFormat);
        m_BloomUpPipeline = CreateOffscreenPipeline("BloomUpsample.hlsl", {}, SceneColorFormat);
        for (Ref<Material>& material : m_BloomFirstMaterials)
            material = Material::Create(m_BloomFirstPipeline);

        constexpr std::array<std::byte, 4> black{};
        m_BlackTexture = Texture2D::Create(1, 1, black, {
            .Format       = ImageFormat::RGBA8_UNORM,
            .Filter       = TextureFilter::Linear,
            .Wrap         = TextureWrap::ClampToEdge,
            .GenerateMips = false
        });
        SetLensDirt(nullptr);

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

        const auto createOffscreen = [](const ImageFormat format, const glm::uvec2 targetSize)
        {
            return RenderTarget::Create({
                .Width        = targetSize.x,
                .Height       = targetSize.y,
                .ColorFormats = { format },
                .DepthFormat  = ImageFormat::None,
                .ClearColor   = glm::vec4(0.0f)
            });
        };

        m_LdrTarget = createOffscreen(LdrFormat, size);
        for (Ref<RenderTarget>& history : m_History)
            history = createOffscreen(SceneColorFormat, size);
        m_HistoryValid = false;

        const u32 levels = BloomLevelCount(size);
        m_BloomDown.clear();
        m_BloomUp.clear();
        m_BloomDownMaterials.clear();
        m_BloomUpMaterials.clear();
        for (u32 i = 0; i < levels; ++i)
        {
            const glm::uvec2 levelSize = glm::max(size >> (i + 1), glm::uvec2(1));
            m_BloomDown.push_back(createOffscreen(SceneColorFormat, levelSize));
            if (i + 1 < levels)
                m_BloomUp.push_back(createOffscreen(SceneColorFormat, levelSize));
        }
        m_BloomCleared = false;

        const Ref<Texture2D> color = m_SceneTarget->GetColorTexture(0);
        const Ref<Texture2D> velocity = m_SceneTarget->GetColorTexture(VelocityAttachment);
        const Ref<Texture2D> depth = m_SceneTarget->GetDepthTexture();
        const Ref<Texture2D> ldr = m_LdrTarget->GetColorTexture(0, TextureFilter::Linear);
        const Ref<Texture2D> bloom = m_BloomUp.front()->GetColorTexture(0, TextureFilter::Linear);

        m_Material->SetTexture("u_Scene", color);
        m_Material->SetTexture("u_Depth", depth);
        m_Material->SetTexture("u_Bloom", bloom);

        m_LdrMaterial->SetTexture("u_Scene", color);
        m_LdrMaterial->SetTexture("u_Bloom", bloom);
        m_FxaaMaterial->SetTexture("u_Ldr", ldr);
        m_FxaaMaterial->SetTexture("u_Depth", depth);

        for (u32 i = 0; i < 2; ++i)
        {
            m_ResolveMaterials[i]->SetTexture("u_Current", color);
            m_ResolveMaterials[i]->SetTexture("u_Velocity", velocity);
            m_ResolveMaterials[i]->SetTexture("u_Depth", depth);
            m_ResolveMaterials[i]->SetTexture("u_History", m_History[i]->GetColorTexture(0, TextureFilter::Linear));
            m_ResolvedLdrMaterials[i]->SetTexture("u_Scene", m_History[i]->GetColorTexture(0));
            m_ResolvedLdrMaterials[i]->SetTexture("u_Bloom", bloom);
        }

        m_BloomFirstMaterials[0]->SetTexture("u_Source", m_SceneTarget->GetColorTexture(0, TextureFilter::Linear));
        for (u32 i = 0; i < 2; ++i)
            m_BloomFirstMaterials[1 + i]->SetTexture("u_Source", m_History[i]->GetColorTexture(0, TextureFilter::Linear));

        for (u32 i = 1; i < levels; ++i)
        {
            Ref<Material> material = Material::Create(m_BloomDownPipeline);
            material->SetTexture("u_Source", m_BloomDown[i - 1]->GetColorTexture(0, TextureFilter::Linear));
            m_BloomDownMaterials.push_back(std::move(material));
        }

        for (u32 i = 0; i + 1 < levels; ++i)
        {
            const Ref<RenderTarget>& lower = i + 2 == levels ? m_BloomDown[i + 1] : m_BloomUp[i + 1];

            Ref<Material> material = Material::Create(m_BloomUpPipeline);
            material->SetTexture("u_Current", m_BloomDown[i]->GetColorTexture(0));
            material->SetTexture("u_Lower", lower->GetColorTexture(0, TextureFilter::Linear));
            m_BloomUpMaterials.push_back(std::move(material));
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

    void TonemapRenderer::SetLensDirt(const Ref<Texture2D>& texture)
    {
        const Ref<Texture2D>& dirt = texture ? texture : m_BlackTexture;
        if (dirt == m_LensDirt) return;

        m_LensDirt = dirt;
        m_Material->SetTexture("u_LensDirt", m_LensDirt);
        m_LdrMaterial->SetTexture("u_LensDirt", m_LensDirt);
        for (const Ref<Material>& material : m_ResolvedLdrMaterials)
            material->SetTexture("u_LensDirt", m_LensDirt);
    }

    void TonemapRenderer::Prepare(const TonemapSettings& settings)
    {
        if (!m_SceneTarget)
            throw LogicError("TonemapRenderer::Prepare: call Resize first");

        const bool temporal = settings.AntiAliasing == AntiAliasingMode::TAA;

        usize bloomSource = 0;

        if (temporal)
        {
            const u32 read = m_HistoryIndex;
            const u32 write = 1 - read;

            Renderer::BeginRenderTarget(m_History[write]);
            Renderer::Submit(m_ResolveMaterials[read], m_FullscreenTriangle, ParamsDraw{
                .Params = glm::vec4(m_HistoryValid ? 1.0f : 0.0f, TemporalBlend, 0.0f, 0.0f)
            });
            Renderer::EndRenderTarget();

            m_HistoryIndex = write;
            m_HistoryValid = true;
            bloomSource = 1 + write;
        }
        else
            m_HistoryValid = false;

        RenderBloom(settings.Bloom, bloomSource);

        if (temporal)
        {
            Renderer::BeginRenderTarget(m_LdrTarget);
            Renderer::Submit(m_ResolvedLdrMaterials[m_HistoryIndex], m_FullscreenTriangle, MakeTonemapDraw(settings));
            Renderer::EndRenderTarget();
        }
        else if (settings.AntiAliasing == AntiAliasingMode::FXAA)
        {
            Renderer::BeginRenderTarget(m_LdrTarget);
            Renderer::Submit(m_LdrMaterial, m_FullscreenTriangle, MakeTonemapDraw(settings));
            Renderer::EndRenderTarget();
        }
    }

    void TonemapRenderer::RenderBloom(const BloomSettings& bloom, const usize source)
    {
        if (!IsBloomActive(bloom))
        {
            if (!m_BloomCleared)
            {
                Renderer::BeginRenderTarget(m_BloomUp.front());
                Renderer::EndRenderTarget();
                m_BloomCleared = true;
            }
            return;
        }

        m_BloomCleared = false;

        Renderer::BeginRenderTarget(m_BloomDown.front());
        Renderer::Submit(m_BloomFirstMaterials[source], m_FullscreenTriangle);
        Renderer::EndRenderTarget();

        for (usize i = 1; i < m_BloomDown.size(); ++i)
        {
            Renderer::BeginRenderTarget(m_BloomDown[i]);
            Renderer::Submit(m_BloomDownMaterials[i - 1], m_FullscreenTriangle);
            Renderer::EndRenderTarget();
        }

        const ParamsDraw params{ .Params = glm::vec4(std::clamp(bloom.Radius, 0.0f, 1.0f), 0.0f, 0.0f, 0.0f) };
        for (usize i = m_BloomUp.size(); i-- > 0;)
        {
            Renderer::BeginRenderTarget(m_BloomUp[i]);
            Renderer::Submit(m_BloomUpMaterials[i], m_FullscreenTriangle, params);
            Renderer::EndRenderTarget();
        }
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
