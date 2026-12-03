#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Core/NonCopyable.h"
#include "Engine/Renderer/Camera.h"
#include "Engine/Renderer/Material.h"
#include "Engine/Renderer/Mesh.h"
#include "Engine/Renderer/Pipeline.h"
#include "Engine/Renderer/RenderTarget.h"
#include "Engine/Renderer/Texture2D.h"

#include <glm/glm.hpp>

#include <unordered_map>
#include <vector>

namespace ByteForge
{
    class BYTEFORGE_API OutlineRenderer : NonCopyable
    {
    public:
        OutlineRenderer();

        void Begin(const Camera& camera, glm::uvec2 size);
        bool End(const glm::vec4& color, f32 hiddenAlpha = 0.35f, i32 thickness = 2);

        void AddOccluder(const Ref<Mesh>& mesh, const glm::mat4& transform);
        void AddMesh(const Ref<Mesh>& mesh, const glm::mat4& transform);
        void AddSprite(const Ref<Texture2D>& texture, const glm::vec2& uvMin,
                       const glm::vec2& uvMax, const glm::mat4& transform);

        [[nodiscard]] const Ref<RenderTarget>& GetOverlay() const { return m_Overlay; }

    private:
        using MaterialCache = std::unordered_map<const Texture2D*, Ref<Material>>;

        void EnsureTargets(glm::uvec2 size);

        [[nodiscard]] static const Ref<Material>& GetSpriteMaterial(MaterialCache& cache, const Ref<Pipeline>& pipeline,
                                                                    const Ref<Texture2D>& texture);

    private:
        struct MeshItem
        {
            Ref<ByteForge::Mesh> Mesh;
            glm::mat4 Transform{ 1.0f };
        };

        struct SpriteItem
        {
            Ref<Texture2D> Texture;
            glm::vec2 UVMin{ 0.0f };
            glm::vec2 UVMax{ 1.0f };
            glm::mat4 Transform{ 1.0f };
        };

        Ref<Material> m_OccluderMaterial;
        Ref<Material> m_MeshCoveredMaterial;
        Ref<Material> m_MeshVisibleMaterial;
        Ref<Pipeline> m_SpriteCoveredPipeline;
        Ref<Pipeline> m_SpriteVisiblePipeline;
        MaterialCache m_SpriteCoveredMaterials;
        MaterialCache m_SpriteVisibleMaterials;
        Ref<Material> m_OutlineMaterial;

        Ref<Mesh> m_Quad;
        Ref<Mesh> m_FullscreenTriangle;

        Ref<RenderTarget> m_Mask;
        Ref<RenderTarget> m_Overlay;

        const Camera* m_Camera = nullptr;
        glm::uvec2 m_Size{ 0 };
        std::vector<MeshItem> m_Occluders;
        std::vector<MeshItem> m_Meshes;
        std::vector<SpriteItem> m_Sprites;
        bool m_Collecting = false;
    };
}
