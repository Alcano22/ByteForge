#include "Engine/Renderer/OutlineRenderer.h"
#include "Engine/Renderer/MeshVertex.h"
#include "Engine/Renderer/Renderer.h"
#include "Engine/Renderer/Shader.h"
#include "Renderer/BuiltInShaders.h"
#include "Renderer/ColorSpace.h"

#include <string>
#include <vector>

namespace ByteForge
{
    namespace
    {
        constexpr ImageFormat MaskFormat      = ImageFormat::RGBA8_UNORM;
        constexpr ImageFormat MaskDepthFormat = ImageFormat::Depth32F;
        constexpr ImageFormat OverlayFormat   = ImageFormat::RGBA8_SRGB;

        constexpr glm::vec4 CoveredMask{ 0.0f, 1.0f, 0.0f, 1.0f };
        constexpr glm::vec4 VisibleMask{ 1.0f, 1.0f, 0.0f, 1.0f };

        struct MeshDraw
        {
            glm::mat4 Model;
            glm::vec4 Color;
        };

        struct SpriteDraw
        {
            glm::mat4 Model;
            glm::vec4 Color;
            glm::vec4 UVRect;
        };

        struct OutlineDraw
        {
            glm::vec4 Color;
            f32 HiddenAlpha;
            i32 Thickness;
            f32 _Pad[2];
        };

        enum class MaskPass { Occluder, Covered, Visible };

        Ref<Pipeline> MakeMaskPipeline(const Ref<Shader>& shader, const MaskPass pass)
        {
            return Pipeline::Create({
                .Shader           = shader,
                .VertexLayout     = MeshVertex::GetLayout(),
                .Cull             = CullMode::None,
                .Front            = FrontFace::CounterClockwise,
                .ColorAttachments = { ColorAttachment{ .Format = MaskFormat, .WriteEnabled = pass != MaskPass::Occluder } },
                .DepthFormat      = MaskDepthFormat,
                .DepthTest        = pass != MaskPass::Covered,
                .DepthWrite       = pass == MaskPass::Occluder,
                .DepthCompare     = pass == MaskPass::Visible ? CompareOp::LessOrEqual : CompareOp::Less
            });
        }

        Ref<Mesh> MakeQuad()
        {
            constexpr glm::vec3 normal{ 0.0f, 0.0f, 1.0f };

            const std::vector<MeshVertex> vertices{
                { .Position = { -0.5f, -0.5f, 0.0f }, .Normal = normal, .TexCoord = { 0.0f, 1.0f } },
                { .Position = {  0.5f, -0.5f, 0.0f }, .Normal = normal, .TexCoord = { 1.0f, 1.0f } },
                { .Position = {  0.5f,  0.5f, 0.0f }, .Normal = normal, .TexCoord = { 1.0f, 0.0f } },
                { .Position = { -0.5f,  0.5f, 0.0f }, .Normal = normal, .TexCoord = { 0.0f, 0.0f } }
            };
            const std::vector<u32> indices{ 0, 1, 2, 2, 3, 0 };
            return CreateMesh(vertices, indices);
        }

        Ref<Mesh> MakeFullscreenTriangle()
        {
            const std::vector<MeshVertex> vertices{
                { .Position = { -1.0f, -1.0f, 0.0f } },
                { .Position = {  3.0f, -1.0f, 0.0f } },
                { .Position = { -1.0f,  3.0f, 0.0f } }
            };
            const std::vector<u32> indices{ 0, 1, 2 };
            return CreateMesh(vertices, indices);
        }
    }

    OutlineRenderer::OutlineRenderer()
    {
        const Ref<Shader> meshShader = Shader::Load(GetBuiltInShaderPath("SelectionMask.hlsl"));
        const Ref<Shader> spriteShader = Shader::Load(GetBuiltInShaderPath("SelectionMask.hlsl"), { "SPRITE" });

        m_OccluderMaterial = Material::Create(MakeMaskPipeline(meshShader, MaskPass::Occluder));
        m_MeshCoveredMaterial = Material::Create(MakeMaskPipeline(meshShader, MaskPass::Covered));
        m_MeshVisibleMaterial = Material::Create(MakeMaskPipeline(meshShader, MaskPass::Visible));
        m_SpriteCoveredPipeline = MakeMaskPipeline(spriteShader, MaskPass::Covered);
        m_SpriteVisiblePipeline = MakeMaskPipeline(spriteShader, MaskPass::Visible);

        m_OutlineMaterial = Material::Create(Pipeline::Create({
            .Shader           = Shader::Load(GetBuiltInShaderPath("Outline.hlsl")),
            .VertexLayout     = MeshVertex::GetLayout(),
            .Cull             = CullMode::None,
            .ColorAttachments = { ColorAttachment{ .Format = OverlayFormat } }
        }));

        m_Quad = MakeQuad();
        m_FullscreenTriangle = MakeFullscreenTriangle();
    }

    void OutlineRenderer::Begin(const Camera& camera, const glm::uvec2 size)
    {
        m_Camera = &camera;
        m_Size = size;
        m_Occluders.clear();
        m_Meshes.clear();
        m_Sprites.clear();
        m_Collecting = true;
    }

    bool OutlineRenderer::End(const glm::vec4& color, const f32 hiddenAlpha, const i32 thickness)
    {
        if (!m_Collecting)
            throw LogicError("OutlineRenderer::End: Begin has not been called");
        m_Collecting = false;

        if ((m_Meshes.empty() && m_Sprites.empty()) || m_Size.x == 0 || m_Size.y == 0)
            return false;

        EnsureTargets(m_Size);

        Renderer::BeginRenderTarget(m_Mask);
        Renderer::BeginScene(*m_Camera);

        for (const MeshItem& item : m_Occluders)
            Renderer::Submit(m_OccluderMaterial, item.Mesh, MeshDraw{ item.Transform, glm::vec4(0.0f) });

        const auto drawTargets = [this](const Ref<Material>& meshMaterial, const Ref<Pipeline>& spritePipeline,
                                        MaterialCache& spriteMaterials, const glm::vec4& mask)
        {
            for (const MeshItem& item : m_Meshes)
                Renderer::Submit(meshMaterial, item.Mesh, MeshDraw{ item.Transform, mask });

            for (const SpriteItem& item : m_Sprites)
            {
                const SpriteDraw draw{ item.Transform, mask, glm::vec4(item.UVMin, item.UVMax) };
                Renderer::Submit(GetSpriteMaterial(spriteMaterials, spritePipeline, item.Texture), m_Quad, draw);
            }
        };

        drawTargets(m_MeshCoveredMaterial, m_SpriteCoveredPipeline, m_SpriteCoveredMaterials, CoveredMask);
        drawTargets(m_MeshVisibleMaterial, m_SpriteVisiblePipeline, m_SpriteVisibleMaterials, VisibleMask);

        Renderer::EndRenderTarget();

        Renderer::BeginRenderTarget(m_Overlay);
        Renderer::BeginScene(*m_Camera);
        Renderer::Submit(m_OutlineMaterial, m_FullscreenTriangle, OutlineDraw{
            .Color       = SrgbToLinear(color),
            .HiddenAlpha = hiddenAlpha,
            .Thickness   = thickness,
            ._Pad        = {}
        });
        Renderer::EndRenderTarget();

        return true;
    }

    void OutlineRenderer::AddOccluder(const Ref<Mesh>& mesh, const glm::mat4& transform)
    {
        if (mesh)
            m_Occluders.push_back({ mesh, transform });
    }

    void OutlineRenderer::AddMesh(const Ref<Mesh>& mesh, const glm::mat4& transform)
    {
        if (mesh)
            m_Meshes.push_back({ mesh, transform });
    }

    void OutlineRenderer::AddSprite(const Ref<Texture2D>& texture, const glm::vec2& uvMin,
                                    const glm::vec2& uvMax, const glm::mat4& transform)
    {
        if (!texture)
            m_Meshes.push_back({ m_Quad, transform });
        else
            m_Sprites.push_back({ texture, uvMin, uvMax, transform });
    }

    void OutlineRenderer::EnsureTargets(const glm::uvec2 size)
    {
        if (m_Mask && m_Mask->GetWidth() == size.x && m_Mask->GetHeight() == size.y) return;

        m_Mask = RenderTarget::Create({
            .Width        = size.x,
            .Height       = size.y,
            .ColorFormats = { MaskFormat },
            .DepthFormat  = MaskDepthFormat,
            .ClearColor   = glm::vec4(0.0f)
        });

        m_Overlay = RenderTarget::Create({
            .Width        = size.x,
            .Height       = size.y,
            .ColorFormats = { OverlayFormat },
            .DepthFormat  = ImageFormat::None,
            .ClearColor   = glm::vec4(0.0f)
        });

        m_OutlineMaterial->SetTexture("u_Mask", m_Mask->GetColorTexture(0));
    }

    const Ref<Material>& OutlineRenderer::GetSpriteMaterial(MaterialCache& cache, const Ref<Pipeline>& pipeline,
                                                            const Ref<Texture2D>& texture)
    {
        const auto [it, inserted] = cache.try_emplace(texture.get());
        if (inserted)
        {
            it->second = Material::Create(pipeline);
            it->second->SetTexture("u_Texture", texture);
        }
        return it->second;
    }
}
