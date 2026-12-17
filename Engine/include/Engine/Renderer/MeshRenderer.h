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
    class SceneColorPyramid;
    class EnvironmentLighting;
    class ShadowPass;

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

        Ref<Material> m_Wireframe;
        MeshShading m_Shading = MeshShading::Full;
        Ref<Mesh> m_FullscreenTriangle;
        glm::mat4 m_InverseViewProjection{ 1.0f };

        Scope<EnvironmentLighting> m_Environment;

        Ref<Texture2D> m_BlackTexture;

        Scope<ShadowPass> m_ShadowPass;
        bool m_ShadowCascadeDebug = false;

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
        Scope<SceneColorPyramid> m_SceneColor;
        glm::vec3 m_CameraPosition{ 0.0f };
    };
}
