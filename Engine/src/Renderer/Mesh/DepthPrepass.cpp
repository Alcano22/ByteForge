#include "Renderer/Mesh/DepthPrepass.h"
#include "Engine/Renderer/MeshVertex.h"
#include "Engine/Renderer/Pipeline.h"
#include "Engine/Renderer/Renderer.h"
#include "Renderer/BuiltInShaders.h"
#include "Renderer/Mesh/MeshMaterialQueries.h"

#include <algorithm>

namespace ByteForge
{
    namespace
    {
        constexpr ImageFormat NormalFormat   = ImageFormat::RG16F;
        constexpr ImageFormat VelocityFormat = ImageFormat::RG16F;
        constexpr ImageFormat DepthFormat    = ImageFormat::Depth32F;

        struct PrepassDraw
        {
            std::array<glm::vec4, 3> ModelRows;
            std::array<glm::vec4, 3> PreviousModelRows;
        };

        struct PrepassCutoutDraw
        {
            std::array<glm::vec4, 3> ModelRows;
            std::array<glm::vec4, 3> PreviousModelRows;
            glm::vec4 UVTransform;
            glm::vec4 Cutout;
        };
        static_assert(sizeof(PrepassCutoutDraw) == 128, "PrepassCutoutDraw must fit the guaranteed push constant size");

        Ref<Pipeline> CreatePrepassPipeline(const Ref<Shader>& shader, const bool doubleSided)
        {
            return Pipeline::Create({
                .Shader           = shader,
                .VertexLayout     = MeshVertex::GetLayout(),
                .Cull             = doubleSided ? CullMode::None : CullMode::Back,
                .Front            = FrontFace::CounterClockwise,
                .ColorAttachments = { { .Format = NormalFormat }, { .Format = VelocityFormat } },
                .DepthFormat      = DepthFormat,
                .DepthTest        = true,
                .DepthWrite       = true
            });
        }
    }

    DepthPrepass::DepthPrepass()
    {
        const Ref<Shader> prepass = Shader::Load(GetBuiltInShaderPath("DepthPrepass.hlsl"), {});
        const Ref<Shader> cutout = Shader::Load(GetBuiltInShaderPath("DepthPrepass.hlsl"), { "ALPHA_CUTOUT" });

        for (usize side = 0; side < 2; ++side)
        {
            m_Materials[side] = Material::Create(CreatePrepassPipeline(prepass, side == 1));
            m_CutoutPipelines[side] = CreatePrepassPipeline(cutout, side == 1);
        }
    }

    bool DepthPrepass::EnsureTarget(const glm::uvec2 size)
    {
        if (m_Target && m_Target->GetWidth() == size.x && m_Target->GetHeight() == size.y)
            return false;

        m_Target = RenderTarget::Create({
            .Width        = size.x,
            .Height       = size.y,
            .ColorFormats = { NormalFormat, VelocityFormat },
            .DepthFormat  = DepthFormat,
            .ClearColor   = glm::vec4(0.0f)
        });
        return true;
    }

    void DepthPrepass::Begin()
    {
        m_Camera.reset();
        m_Draws = 0;

        Renderer::BeginRenderTarget(m_Target);
    }

    void DepthPrepass::End() { Renderer::EndRenderTarget(); }

    void DepthPrepass::SetCamera(const Camera& camera, const glm::vec2 jitter)
    {
        glm::mat4 offset(1.0f);
        offset[3][0] = jitter.x;
        offset[3][1] = jitter.y;

        m_Camera = PrepassCamera{
            .View        = camera.GetView(),
            .Projection  = offset * camera.GetProjection(),
            .Perspective = camera.IsPerspective()
        };
    }

    void DepthPrepass::Submit(const Ref<Mesh>& mesh, const Submesh& part, const MaterialAsset& material,
                              const std::array<glm::vec4, 3>& modelRows, const std::array<glm::vec4, 3>& previousRows)
    {
        ++m_Draws;

        const DrawRange range{ .Count = part.Count, .First = part.First };
        const bool doubleSided = material.GetData().DoubleSided;

        if (const std::optional<AlphaCutout> cutout = MeshMaterialQueries::FindAlphaCutout(&material))
        {
            if (cutout->Texture)
            {
                Renderer::Submit(GetCutout(cutout->Texture, doubleSided), mesh, PrepassCutoutDraw{
                    .ModelRows         = modelRows,
                    .PreviousModelRows = previousRows,
                    .UVTransform       = cutout->UVTransform,
                    .Cutout            = glm::vec4(cutout->Cutoff, cutout->Alpha, 0.0f, 0.0f)
                }, range);
                return;
            }

            if (cutout->Alpha < cutout->Cutoff) return;
        }

        Renderer::Submit(m_Materials[doubleSided ? 1 : 0], mesh, PrepassDraw{
            .ModelRows         = modelRows,
            .PreviousModelRows = previousRows
        }, range);
    }

    void DepthPrepass::EvictUnused()
    {
        std::erase_if(m_Cutouts, [](const auto& entry) { return entry.second.Texture.expired(); });
    }

    Ref<Material> DepthPrepass::GetCutout(const Ref<Texture2D>& texture, const bool doubleSided)
    {
        CutoutEntry& entry = m_Cutouts[texture.get()];
        if (entry.Texture.lock() != texture)
            entry = CutoutEntry{ .Texture = texture, .Instances = {} };

        const usize side = doubleSided ? 1 : 0;
        Ref<Material>& instance = entry.Instances[side];
        if (!instance)
        {
            instance = Material::Create(m_CutoutPipelines[side]);
            instance->SetTexture("u_BaseColorMap", texture);
        }
        return instance;
    }
}
