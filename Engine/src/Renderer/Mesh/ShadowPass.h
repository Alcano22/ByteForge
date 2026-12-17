#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Core/NonCopyable.h"
#include "Engine/Assets/RenderPipeline.h"
#include "Engine/Renderer/Camera.h"
#include "Engine/Renderer/Light3D.h"
#include "Engine/Renderer/Material.h"
#include "Engine/Renderer/Mesh.h"
#include "Engine/Renderer/MeshRendererTypes.h"
#include "Engine/Renderer/Pipeline.h"
#include "Engine/Renderer/SceneLighting.h"
#include "Engine/Renderer/ShadowSettings.h"
#include "Engine/Renderer/Texture2D.h"
#include "Engine/Renderer/TextureArray.h"
#include "Renderer/Mesh/MeshMaterialQueries.h"

#include <glm/glm.hpp>

#include <memory>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

namespace ByteForge
{
    class ShadowPass : NonCopyable
    {
    public:
        explicit ShadowPass(Ref<Mesh> fullscreenTriangle);

        void Render(const Camera& camera, const PreparedLights3D& lights,
                    std::span<const ShadowCaster> casters, const RenderPipelineShadows& shadows);
        void Clear();

        void AssignTiles(std::span<SceneLight3D> lights) const;

        [[nodiscard]] const SceneShadows& GetSceneShadows() const { return m_Shadows; }
        [[nodiscard]] SceneLocalShadows GetLocalShadows() const;

        [[nodiscard]] const Ref<TextureArray>& GetShadowMap() const { return m_ShadowMap; }
        [[nodiscard]] const Ref<TextureArray>& GetLocalAtlas() const { return m_LocalAtlas; }

        void EvictUnused();

    private:
        struct CasterInfo
        {
            bool Casts = true;
            std::optional<AlphaCutout> Cutout;
        };

        [[nodiscard]] static std::vector<CasterInfo> DescribeCasters(std::span<const ShadowCaster> casters);

        void DrawCasters(const glm::mat4& viewProjection, std::span<const ShadowCaster> casters,
                         std::span<const CasterInfo> infos);
        void RenderSun(const Camera& camera, const SceneDirectionalLight& sun, std::span<const ShadowCaster> casters,
                       std::span<const CasterInfo> infos, const ShadowSettings& settings);
        void RenderLocal(const Camera& camera, std::span<const SceneLight3D> lights,
                         std::span<const ShadowCaster> casters, std::span<const CasterInfo> infos,
                         const ShadowSettings& settings);

        void EnsureShadowMap(u32 resolution, u32 cascades);
        void EnsureLocalAtlas(u32 resolution);

        [[nodiscard]] Ref<Material> GetCutoutCaster(const Ref<Texture2D>& texture);

    private:
        struct CutoutCasterEntry
        {
            std::weak_ptr<Texture2D> Texture;
            Ref<Material> Instance;
        };

        Ref<Mesh> m_FullscreenTriangle;

        Ref<TextureArray> m_ShadowMap;
        Ref<Material> m_Caster;
        Ref<Pipeline> m_CutoutPipeline;
        std::unordered_map<const Texture2D*, CutoutCasterEntry> m_CutoutCasters;
        SceneShadows m_Shadows;

        Ref<TextureArray> m_LocalAtlas;
        Ref<Material> m_Clear;
        std::vector<SceneShadowTile> m_LocalTiles;
        std::unordered_map<u64, i32> m_LocalLights;
        std::unordered_map<u64, u64> m_LocalCache;
    };
}
