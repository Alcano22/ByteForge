#include "Renderer/Mesh/SceneColorPyramid.h"
#include "Engine/Renderer/MeshVertex.h"
#include "Engine/Renderer/Pipeline.h"
#include "Engine/Renderer/Renderer.h"
#include "Renderer/BuiltInShaders.h"

#include <glm/glm.hpp>

#include <utility>

namespace ByteForge
{
    namespace
    {
        constexpr ImageFormat SceneCopyFormat = ImageFormat::RGBA16F;

        Ref<Material> CreateCopyMaterial(const char* file)
        {
            return Material::Create(Pipeline::Create({
                .Shader           = Shader::Load(GetBuiltInShaderPath(file), {}),
                .VertexLayout     = MeshVertex::GetLayout(),
                .Cull             = CullMode::None,
                .ColorAttachments = { { .Format = SceneCopyFormat } },
                .DepthFormat      = ImageFormat::None,
                .DepthTest        = false,
                .DepthWrite       = false
            }));
        }
    }

    SceneColorPyramid::SceneColorPyramid(Ref<Mesh> fullscreenTriangle)
        : m_FullscreenTriangle(std::move(fullscreenTriangle))
    {
        m_CopyMaterial = CreateCopyMaterial("Copy.hlsl");
        for (Ref<Material>& material : m_DownsampleMaterials)
            material = CreateCopyMaterial("BloomDownsample.hlsl");
    }

    void SceneColorPyramid::SetSource(const Ref<RenderTarget>& source)
    {
        if (source == m_Source) return;
        m_Source = source;

        if (!source)
        {
            m_Levels = {};
            m_Textures = {};
            return;
        }

        const glm::uvec2 size{ source->GetWidth(), source->GetHeight() };
        for (u32 i = 0; i < LevelCount; ++i)
        {
            const glm::uvec2 levelSize = glm::max(size >> i, glm::uvec2(1));
            m_Levels[i] = RenderTarget::Create({
                .Width        = levelSize.x,
                .Height       = levelSize.y,
                .ColorFormats = { SceneCopyFormat },
                .DepthFormat  = ImageFormat::None,
                .ClearColor   = glm::vec4(0.0f)
            });
            m_Textures[i] = m_Levels[i]->GetColorTexture(0, TextureFilter::Linear);
        }

        m_CopyMaterial->SetTexture("u_Source", source->GetColorTexture(0));
        for (usize i = 0; i < m_DownsampleMaterials.size(); ++i)
            m_DownsampleMaterials[i]->SetTexture("u_Source", m_Textures[i]);
    }

    void SceneColorPyramid::Capture()
    {
        Renderer::EndRenderTarget();

        Renderer::BeginRenderTarget(m_Levels[0]);
        Renderer::Submit(m_CopyMaterial, m_FullscreenTriangle);
        Renderer::EndRenderTarget();

        for (usize i = 1; i < LevelCount; ++i)
        {
            Renderer::BeginRenderTarget(m_Levels[i]);
            Renderer::Submit(m_DownsampleMaterials[i - 1], m_FullscreenTriangle);
            Renderer::EndRenderTarget();
        }

        Renderer::BeginRenderTarget(m_Source, RenderTargetLoad::Keep);
    }
}
