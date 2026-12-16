#include "Renderer/ParticleRenderer.h"
#include "Engine/Renderer/Material.h"
#include "Engine/Renderer/Mesh.h"
#include "Engine/Renderer/MeshVertex.h"
#include "Engine/Renderer/Pipeline.h"
#include "Engine/Renderer/Renderer.h"
#include "Engine/Renderer/Shader.h"
#include "Renderer/BuiltInShaders.h"
#include "Renderer/ParticleSimulation.h"

#include <algorithm>
#include <string>
#include <vector>

namespace ByteForge
{
    ParticleRenderer::ParticleRenderer(const ParticleRendererSpec& spec)
        : m_Spec(spec)
    {
        const bool ids = spec.EntityIdFormat != ImageFormat::None;
        const Ref<Shader> shader = Shader::Load(GetBuiltInShaderPath("ParticleRender.hlsl"),
                                                ids ? std::vector<std::string>{ "ENTITY_ID" }
                                                    : std::vector<std::string>{});

        for (const ParticleBlend blend : { ParticleBlend::Additive, ParticleBlend::Alpha })
        {
            std::vector<ColorAttachment> attachments{{
                .Format = spec.ColorFormat,
                .Blend  = blend == ParticleBlend::Additive ? BlendMode::Additive : BlendMode::Alpha
            }};
            if (ids)
                attachments.push_back({ .Format = spec.EntityIdFormat });

            m_Pipelines[static_cast<usize>(blend)] = Pipeline::Create({
                .Shader           = shader,
                .VertexLayout     = MeshVertex::GetLayout(),
                .ColorAttachments = std::move(attachments),
                .DepthFormat      = spec.DepthFormat,
                .DepthTest        = spec.DepthFormat != ImageFormat::None,
                .DepthWrite       = false
            });
        }

        const std::array<MeshVertex, 4> corners{ {
            { .Position = { -1.0f, -1.0f, 0.0f } },
            { .Position = {  1.0f, -1.0f, 0.0f } },
            { .Position = {  1.0f,  1.0f, 0.0f } },
            { .Position = { -1.0f,  1.0f, 0.0f } }
        } };
        constexpr std::array<u32, 6> indices{ 0, 1, 2, 2, 3, 0 };
        m_Quad = CreateMesh(corners, indices);
    }

    ParticleRenderer::~ParticleRenderer() = default;

    void ParticleRenderer::Draw(const entt::entity emitter, const ParticleSimulation& simulation,
                                const ParticleSystemData& data, const glm::mat4& emitterTransform,
                                const Ref<Texture2D>& texture, const u32 pickingId)
    {
        const u64 frame = Renderer::GetFrameNumber();
        if (frame != m_Frame)
        {
            std::erase_if(m_Materials, [frame](const auto& entry) { return entry.second.Frame + 1 < frame; });
            m_Frame = frame;
        }

        Entry& entry = m_Materials[emitter];
        if (!entry.Instance || entry.Blend != data.Blend)
        {
            entry.Instance = Material::Create(m_Pipelines[static_cast<usize>(data.Blend)]);
            entry.Blend = data.Blend;
        }
        entry.Frame = frame;

        std::array<glm::vec4, GradientSamples> colors{};
        std::array<glm::vec4, GradientSamples / 4> sizes{};
        for (u32 i = 0; i < GradientSamples; ++i)
        {
            const f32 t = static_cast<f32>(i) / static_cast<f32>(GradientSamples - 1);
            colors[i] = data.ColorOverLifetime.Evaluate(t);
            sizes[i / 4][i % 4] = data.SizeOverLifetime.Evaluate(t);
        }

        Material& material = *entry.Instance;
        material.Set("u_Particles", simulation.GetParticles());
        material.Set("u_AliveLists", simulation.GetAliveLists());
        material.Set("u_Texture", texture);
        material.Set("u_EmitterTransform", data.Space == ParticleSpace::Local ? emitterTransform : glm::mat4(1.0f));
        material.Set("u_Flipbook", glm::vec4(static_cast<f32>(data.FlipbookColumns),
                                             static_cast<f32>(data.FlipbookRows), data.FlipbookCycles, 0.0f));
        material.Set("u_Draw", glm::uvec4(simulation.GetAliveOffset(), pickingId, 0, 0));
        material.Set("u_ColorOverLifetime", colors);
        material.Set("u_SizeOverLifetime", sizes);

        Renderer::SubmitIndirect(entry.Instance, m_Quad, simulation.GetArguments(),
                                 ParticleSimulation::DrawArgumentsOffset);
    }
}
