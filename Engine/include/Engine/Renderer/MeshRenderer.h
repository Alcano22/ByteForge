#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Core/NonCopyable.h"
#include "Engine/Math/AABB.h"
#include "Engine/Assets/MaterialAsset.h"
#include "Engine/Renderer/Camera.h"
#include "Engine/Renderer/ImageFormat.h"
#include "Engine/Renderer/Light3D.h"
#include "Engine/Renderer/Material.h"
#include "Engine/Renderer/Mesh.h"
#include "Engine/Renderer/MeshPrimitives.h"
#include "Engine/Renderer/Pipeline.h"
#include "Engine/Renderer/SceneLighting.h"
#include "Engine/Renderer/Shader.h"
#include "Engine/Renderer/Texture2D.h"
#include "Engine/Renderer/TextureCube.h"
#include "Engine/Renderer/TextureArray.h"
#include "Engine/Renderer/Environment.h"
#include "Engine/Renderer/ShadowSettings.h"
#include "Engine/Renderer/ComputeKernel.h"
#include "Engine/Renderer/StorageTexture.h"

#include <glm/glm.hpp>
#include <magic_enum/magic_enum.hpp>

#include <array>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

namespace ByteForge
{
    class MaterialShaderCache;

    struct MeshRendererSpec
    {
        ImageFormat ColorFormat    = ImageFormat::Swapchain;
        ImageFormat VelocityFormat = ImageFormat::None;
        ImageFormat DepthFormat    = ImageFormat::None;
        ImageFormat EntityIdFormat = ImageFormat::None;
    };

    struct ShadowCaster
    {
        Ref<Mesh> Geometry;
        usize Submesh = 0;
        Ref<MaterialAsset> Material;
        glm::mat4 Transform{ 1.0f };
        AABB Bounds;
    };

    static constexpr ImageFormat PrepassNormalFormat   = ImageFormat::RG16F;
    static constexpr ImageFormat PrepassVelocityFormat = ImageFormat::RG16F;
    static constexpr ImageFormat PrepassDepthFormat    = ImageFormat::Depth32F;

    enum class MeshShading : u8
    {
        Wireframe,
        Flat,
        Shaded,
        Full
    };

    class BYTEFORGE_API MeshRenderer : NonCopyable
    {
    public:
        explicit MeshRenderer(const MeshRendererSpec& spec = {});
        ~MeshRenderer();

        void BeginScene(const Camera& camera, std::span<const Light3D> lights = {},
                        const EnvironmentSettings& environment = {});
        void EndScene();

        void DrawSkybox();

        void PrepareEnvironment(const EnvironmentSettings& environment);

        [[nodiscard]] static const ShadowSettings& GetShadowSettings();
        static void SetShadowSettings(const ShadowSettings& settings);

        void RenderShadows(const Camera& camera, std::span<const Light3D> lights,
                           std::span<const ShadowCaster> casters);

        void SetShadowCascadeDebug(const bool enabled) { m_ShadowCascadeDebug = enabled; }
        void SetAmbientOcclusionDebug(const bool enabled) { m_AmbientOcclusionDebug = enabled; }

        [[nodiscard]] MeshShading GetShading() const { return m_Shading; }
        void SetShading(const MeshShading shading) { m_Shading = shading; }

        void SetTemporalJitter(bool enabled, glm::uvec2 targetSize);
        [[nodiscard]] glm::vec2 GetJitterUV() const { return m_Jitter * 0.5f; }

        void SetSceneTarget(const Ref<RenderTarget>& target);

        [[nodiscard]] bool BeginDepthPrepass(glm::uvec2 size);
        void EndDepthPrepass();

        void DrawMesh(const Ref<Mesh>& mesh, const glm::mat4& transform, const Ref<MaterialAsset>& material = nullptr,
                      const glm::vec4& tint = glm::vec4(1.0f), u32 entityId = 0);

        void DrawSubmesh(const Ref<Mesh>& mesh, usize submesh, const glm::mat4& transform,
                         const Ref<MaterialAsset>& material = nullptr, const glm::vec4& tint = glm::vec4(1.0f),
                         u32 entityId = 0, bool receiveShadows = true,
                         const std::optional<glm::mat4>& previousTransform = std::nullopt);

        [[nodiscard]] const Ref<Mesh>& GetPrimitive(PrimitiveShape shape);

    private:
        [[nodiscard]] Ref<Pipeline> CreatePipeline(const Ref<Shader>& program, BlendMode blend, bool doubleSided) const;
        [[nodiscard]] Ref<Material> GetMaterial(const Ref<MaterialAsset>& asset);

        void FilterEnvironment(const EnvironmentSettings& environment, const Ref<Texture2D>& map);

        void EnsureShadowMap(u32 resolution, u32 cascades);

        struct AlphaCutout
        {
            Ref<Texture2D> Texture;
            glm::vec4 UVTransform{ 1.0f, 1.0f, 0.0f, 0.0f };
            f32 Cutoff = 0.0f;
            f32 Alpha = 1.0f;
        };

        struct ShadowCasterInfo
        {
            bool Casts = true;
            std::optional<AlphaCutout> Cutout;
        };

        [[nodiscard]] static std::vector<ShadowCasterInfo> DescribeCasters(std::span<const ShadowCaster> casters);
        void DrawShadowCasters(const glm::mat4& viewProjection, std::span<const ShadowCaster> casters,
                               std::span<const ShadowCasterInfo> infos);
        void RenderSunShadows(const Camera& camera, const SceneDirectionalLight& sun,
                              std::span<const ShadowCaster> casters, std::span<const ShadowCasterInfo> infos);
        void RenderLocalShadows(const Camera& camera, std::span<const SceneLight3D> lights,
                                std::span<const ShadowCaster> casters, std::span<const ShadowCasterInfo> infos);
        void EnsureLocalShadowAtlas(u32 resolution);

        [[nodiscard]] static std::optional<AlphaCutout> FindAlphaCutout(const MaterialAsset* material);
        [[nodiscard]] static bool IsTransparentSurface(const MaterialAsset& material);
        [[nodiscard]] Ref<Material> GetCutoutCaster(const Ref<Texture2D>& texture);
        [[nodiscard]] static bool UsesTransmission(const MaterialAsset& material);
        void CopySceneColor();

        void SubmitPrepass(const Ref<Mesh>& mesh, const Submesh& part, const MaterialAsset& material,
                           const std::array<glm::vec4, 3>& modelRows, const std::array<glm::vec4, 3>& previousRows);
        [[nodiscard]] Ref<Material> GetPrepassCutout(const Ref<Texture2D>& texture, bool doubleSided);

        struct PrepassCamera
        {
            glm::mat4 View{ 1.0f };
            glm::mat4 Projection{ 1.0f };
            bool Perspective = true;
        };

        void EnsureAmbientOcclusionTargets(bool prepassResized);
        void RenderAmbientOcclusion(const PrepassCamera& camera);

        void EnsureBrdfLut();

        void EvictUnusedMaterials();

    private:
        struct DrawData
        {
            std::array<glm::vec4, 3> ModelRows;
            std::array<glm::vec4, 3> PreviousModelRows;
            glm::vec4 Tint;
            u32 EntityId;
            u32 Flags;
            u32 _Pad[2];
        };
        static_assert(sizeof(DrawData) == 128, "DrawData must fit the guaranteed push constant size");

        struct MaterialEntry
        {
            std::weak_ptr<MaterialAsset> Asset;
            std::weak_ptr<Shader> Program;
            std::weak_ptr<Pipeline> Pipeline;
            Ref<Material> Instance;
        };

        MeshRendererSpec m_Spec;
        Ref<Texture2D> m_WhiteTexture;
        Scope<MaterialShaderCache> m_Shaders;
        std::unordered_map<const MaterialAsset*, MaterialEntry> m_Materials;
        std::array<Ref<Mesh>, magic_enum::enum_count<PrimitiveShape>()> m_Primitives;

        Ref<Material> m_Skybox;
        Ref<Material> m_Wireframe;
        MeshShading m_Shading = MeshShading::Full;
        Ref<Mesh> m_FullscreenTriangle;
        glm::mat4 m_InverseViewProjection{ 1.0f };

        EnvironmentSettings m_EnvironmentSettings;
        SkyGradient m_Sky;
        AmbientSH m_AmbientSH{};
        bool m_EnvironmentReady = false;

        Ref<Texture2D> m_BlackTexture;
        Ref<Texture2D> m_SkyboxTexture;
        Ref<Texture2D> m_SkyboxMap;
        glm::vec4 m_SkyboxMapParams{ 0.0f };
        u64 m_EnvironmentMapRevision = 0;

        Ref<TextureCube> m_EnvironmentSpecular;
        Ref<StorageTexture> m_BrdfLut;
        Ref<ComputeKernel> m_BrdfKernel;
        bool m_BrdfLutReady = false;
        Ref<Material> m_Prefilter;
        Ref<Texture2D> m_PrefilterSource;
        EnvironmentSettings m_FilteredEnvironment;
        u64 m_FilteredMapRevision = 0;
        bool m_SpecularReady = false;

        Ref<TextureArray> m_ShadowMap;
        Ref<Material> m_ShadowCaster;
        SceneShadows m_Shadows;

        struct CutoutCasterEntry
        {
            std::weak_ptr<Texture2D> Texture;
            Ref<Material> Instance;
        };

        Ref<Pipeline> m_CutoutCasterPipeline;
        std::unordered_map<const Texture2D*, CutoutCasterEntry> m_CutoutCasters;
        bool m_ShadowCascadeDebug = false;

        Ref<TextureArray> m_LocalShadowAtlas;
        Ref<Material> m_ShadowClear;
        std::vector<SceneShadowTile> m_LocalShadowTiles;
        std::unordered_map<u64, i32> m_LocalShadowLights;
        std::unordered_map<u64, u64> m_LocalShadowCache;

        enum class MeshPass : u8
        {
            Main,
            DepthPrepass
        };

        struct PrepassCutoutEntry
        {
            std::weak_ptr<Texture2D> Texture;
            std::array<Ref<Material>, 2> Instances;
        };

        MeshPass m_Pass = MeshPass::Main;
        Ref<RenderTarget> m_Prepass;
        std::array<Ref<Material>, 2> m_PrepassMaterials;
        std::array<Ref<Pipeline>, 2> m_PrepassCutoutPipelines;
        std::unordered_map<const Texture2D*, PrepassCutoutEntry> m_PrepassCutouts;

        AmbientOcclusionSettings m_AmbientOcclusion;
        std::optional<PrepassCamera> m_PrepassCamera;
        u32 m_PrepassDraws = 0;
        Ref<Material> m_AoMaterial;
        Ref<Material> m_AoFilterMaterial;
        std::array<Ref<Material>, 2> m_AoTemporalMaterials;
        std::array<Ref<Material>, 2> m_AoUpsampleMaterials;
        std::array<Ref<RenderTarget>, 2> m_AoHistory;
        u32 m_AoHistoryIndex = 0;
        bool m_AoHistoryValid = false;
        Ref<RenderTarget> m_AoRaw;
        Ref<RenderTarget> m_AoFiltered;
        Ref<RenderTarget> m_AoFull;
        Ref<Texture2D> m_AoResult;
        u64 m_AoFrame = std::numeric_limits<u64>::max();
        bool m_AoHalfResolution = false;
        bool m_AoActive = false;
        bool m_AmbientOcclusionDebug = false;

        glm::vec2 m_Jitter{ 0.0f };
        glm::mat4 m_CurrentViewProjection{ 1.0f };
        glm::mat4 m_PreviousViewProjection{ 1.0f };
        bool m_HasViewProjection = false;

        u64 m_Frame = std::numeric_limits<u64>::max();
        bool m_InScene = false;
        bool m_LinearizeColors = false;
        bool m_LightOverflowReported = false;

        struct TransparentDraw
        {
            Ref<Mesh> Geometry;
            Submesh Part;
            Ref<MaterialAsset> Material;
            DrawData Data;
            f32 DistanceSquared = 0.0f;
        };

        std::vector<TransparentDraw> m_TransparentDraws;
        Ref<RenderTarget> m_SceneTarget;
        std::array<Ref<RenderTarget>, 3> m_SceneColor;
        std::array<Ref<Texture2D>, 3> m_SceneColorTextures;
        Ref<Material> m_SceneCopyMaterial;
        std::array<Ref<Material>, 2> m_SceneDownsampleMaterials;
        glm::vec3 m_CameraPosition{ 0.0f };
    };
}
