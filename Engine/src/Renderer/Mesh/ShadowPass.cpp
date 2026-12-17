#include "Renderer/Mesh/ShadowPass.h"
#include "Engine/Assets/MaterialAsset.h"
#include "Engine/Math/Frustum.h"
#include "Engine/Renderer/MeshVertex.h"
#include "Engine/Renderer/Pipeline.h"
#include "Engine/Renderer/Renderer.h"
#include "Engine/Renderer/ShadowAtlas.h"
#include "Engine/Renderer/ShadowCascades.h"
#include "Renderer/BuiltInShaders.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <type_traits>
#include <utility>

namespace ByteForge
{
    namespace
    {
        struct ShadowDraw
        {
            glm::mat4 LightModelViewProjection;
        };

        struct ShadowCutoutDraw
        {
            glm::mat4 LightModelViewProjection;
            glm::vec4 UVTransform;
            glm::vec4 Cutout;
        };

        constexpr u32 MinShadowTile          = 128;
        constexpr u32 CubeBorderTexels       = 2;
        constexpr f32 MaxSpotShadowHalfAngle = glm::radians(80.0f);

        struct CubeFace
        {
            glm::vec3 Forward;
            glm::vec3 Up;
        };

        constexpr std::array<CubeFace, CubeFaceCount> CubeFaces{{
            { {  1.0f,  0.0f,  0.0f }, { 0.0f, 1.0f,  0.0f } },
            { { -1.0f,  0.0f,  0.0f }, { 0.0f, 1.0f,  0.0f } },
            { {  0.0f,  1.0f,  0.0f }, { 0.0f, 0.0f,  1.0f } },
            { {  0.0f, -1.0f,  0.0f }, { 0.0f, 0.0f, -1.0f } },
            { {  0.0f,  0.0f,  1.0f }, { 0.0f, 1.0f,  0.0f } },
            { {  0.0f,  0.0f, -1.0f }, { 0.0f, 1.0f,  0.0f } }
        }};

        struct ShadowView
        {
            glm::mat4 ViewProjection{ 1.0f };
            f32 TanHalfFov = 1.0f;
        };

        bool IsPointLight(const SceneLight3D& light) { return light.CosOuter < -1.5f; }

        f32 ShadowNear(const f32 range) { return std::clamp(range * 0.01f, 0.02f, 0.5f); }

        AABB LightBounds(const SceneLight3D& light)
        {
            return { .Min = light.Position - glm::vec3(light.Range), .Max = light.Position + glm::vec3(light.Range) };
        }

        bool Overlaps(const AABB& a, const AABB& b)
        {
            return glm::all(glm::lessThanEqual(a.Min, b.Max)) && glm::all(glm::lessThanEqual(b.Min, a.Max));
        }

        ShadowView SpotShadowView(const SceneLight3D& light)
        {
            const f32 half = std::min(std::acos(std::clamp(light.CosOuter, -1.0f, 1.0f)) + glm::radians(1.0f),
                                      MaxSpotShadowHalfAngle);
            const glm::vec3 up = std::abs(light.Direction.y) > 0.99f ? glm::vec3(1.0f, 0.0f, 0.0f)
                                                                     : glm::vec3(0.0f, 1.0f, 0.0f);
            const glm::mat4 view = glm::lookAt(light.Position, light.Position + light.Direction, up);
            return { glm::perspective(half * 2.0f, 1.0f, ShadowNear(light.Range), light.Range) * view, std::tan(half) };
        }

        ShadowView CubeShadowView(const SceneLight3D& light, const u32 face, const u32 size)
        {
            const f32 tanHalf = static_cast<f32>(size) / static_cast<f32>(size - 2 * CubeBorderTexels);
            const CubeFace& cube = CubeFaces[face];
            const glm::mat4 view = glm::lookAt(light.Position, light.Position + cube.Forward, cube.Up);
            return { glm::perspective(2.0f * std::atan(tanHalf), 1.0f, ShadowNear(light.Range), light.Range) * view,
                     tanHalf };
        }

        class ShadowSignature
        {
        public:
            template<typename T>
            void Add(const T& value)
            {
                static_assert(std::is_trivially_copyable_v<T>, "only plain values can be hashed by their bytes");
                const auto* bytes = reinterpret_cast<const unsigned char*>(&value);
                for (usize i = 0; i < sizeof(T); ++i)
                {
                    m_Hash ^= bytes[i];
                    m_Hash *= 1099511628211ull;
                }
            }

            [[nodiscard]] u64 Get() const { return m_Hash; }

        private:
            u64 m_Hash = 14695981039346656037ull;
        };

        Ref<Pipeline> CreateCasterPipeline(std::vector<std::string> defines)
        {
            return Pipeline::Create({
                .Shader           = Shader::Load(GetBuiltInShaderPath("ShadowCaster.hlsl"), std::move(defines)),
                .VertexLayout     = MeshVertex::GetLayout(),
                .Cull             = CullMode::None,
                .ColorAttachments = {},
                .DepthFormat      = ImageFormat::Depth32F,
                .DepthTest        = true,
                .DepthWrite       = true,
                .DepthCompare     = CompareOp::LessOrEqual
            });
        }
    }

    ShadowPass::ShadowPass(Ref<Mesh> fullscreenTriangle)
        : m_FullscreenTriangle(std::move(fullscreenTriangle))
    {
        m_Caster = Material::Create(CreateCasterPipeline({}));
        m_CutoutPipeline = CreateCasterPipeline({ "ALPHA_CUTOUT" });
        EnsureShadowMap(1, 1);

        m_Clear = Material::Create(Pipeline::Create({
            .Shader           = Shader::Load(GetBuiltInShaderPath("ShadowClear.hlsl"), {}),
            .VertexLayout     = MeshVertex::GetLayout(),
            .Cull             = CullMode::None,
            .ColorAttachments = {},
            .DepthFormat      = ImageFormat::Depth32F,
            .DepthTest        = true,
            .DepthWrite       = true,
            .DepthCompare     = CompareOp::Always
        }));
        EnsureLocalAtlas(1);
    }

    void ShadowPass::Render(const Camera& camera, const PreparedLights3D& lights,
                            const std::span<const ShadowCaster> casters, const RenderPipelineShadows& shadows)
    {
        Clear();

        if (!shadows.Sun && !shadows.LocalLights) return;

        const std::vector<CasterInfo> infos = DescribeCasters(casters);

        if (shadows.Sun)
        {
            if (const auto sun = std::ranges::find_if(lights.Directional, &SceneDirectionalLight::CastsShadows);
                sun != lights.Directional.end())
                RenderSun(camera, *sun, casters, infos, shadows.Quality);
        }

        if (shadows.LocalLights)
            RenderLocal(camera, lights.Lights, casters, infos, shadows.Quality);
    }

    void ShadowPass::Clear()
    {
        m_Shadows = {};
        m_LocalTiles.clear();
        m_LocalLights.clear();
    }

    void ShadowPass::AssignTiles(const std::span<SceneLight3D> lights) const
    {
        for (SceneLight3D& light : lights)
        {
            if (light.Id == 0) continue;
            if (const auto it = m_LocalLights.find(light.Id); it != m_LocalLights.end())
                light.ShadowTile = it->second;
        }
    }

    SceneLocalShadows ShadowPass::GetLocalShadows() const
    {
        return {
            .Tiles      = m_LocalTiles,
            .AtlasTexel = 1.0f / static_cast<f32>(m_LocalAtlas->GetWidth())
        };
    }

    void ShadowPass::EvictUnused()
    {
        std::erase_if(m_CutoutCasters, [](const auto& entry) { return entry.second.Texture.expired(); });
    }

    std::vector<ShadowPass::CasterInfo> ShadowPass::DescribeCasters(const std::span<const ShadowCaster> casters)
    {
        std::vector<CasterInfo> infos(casters.size());
        for (usize i = 0; i < casters.size(); ++i)
        {
            const MaterialAsset* material = casters[i].Material.get();
            if (material != nullptr && MeshMaterialQueries::IsTransparentSurface(*material) &&
                !material->GetData().TransparentShadows)
            {
                infos[i].Casts = false;
                continue;
            }
            infos[i].Cutout = MeshMaterialQueries::FindAlphaCutout(material);
        }
        return infos;
    }

    void ShadowPass::DrawCasters(const glm::mat4& viewProjection, const std::span<const ShadowCaster> casters,
                                 const std::span<const CasterInfo> infos)
    {
        const Frustum frustum = Frustum::FromViewProjection(viewProjection);

        for (usize c = 0; c < casters.size(); ++c)
        {
            const ShadowCaster& caster = casters[c];
            if (!infos[c].Casts || !caster.Geometry || caster.Submesh >= caster.Geometry->GetSubmeshes().size() ||
                !frustum.Intersects(caster.Bounds)) continue;

            const Submesh& part = caster.Geometry->GetSubmeshes()[caster.Submesh];
            const DrawRange range{ .Count = part.Count, .First = part.First };
            const glm::mat4 transform = viewProjection * caster.Transform;

            if (const std::optional<AlphaCutout>& cutout = infos[c].Cutout)
            {
                if (cutout->Texture)
                {
                    Renderer::Submit(GetCutoutCaster(cutout->Texture), caster.Geometry, ShadowCutoutDraw{
                        .LightModelViewProjection = transform,
                        .UVTransform              = cutout->UVTransform,
                        .Cutout                   = glm::vec4(cutout->Cutoff, cutout->Alpha, 0.0f, 0.0f)
                    }, range);
                    continue;
                }

                if (cutout->Alpha < cutout->Cutoff) continue;
            }

            Renderer::Submit(m_Caster, caster.Geometry, ShadowDraw{ .LightModelViewProjection = transform }, range);
        }
    }

    void ShadowPass::RenderSun(const Camera& camera, const SceneDirectionalLight& sun,
                               const std::span<const ShadowCaster> casters, const std::span<const CasterInfo> infos,
                               const ShadowSettings& settings)
    {
        f32 casterMinDepth = std::numeric_limits<f32>::max();
        for (const ShadowCaster& caster : casters)
        {
            const glm::vec3 nearest(sun.Direction.x >= 0.0f ? caster.Bounds.Min.x : caster.Bounds.Max.x,
                                    sun.Direction.y >= 0.0f ? caster.Bounds.Min.y : caster.Bounds.Max.y,
                                    sun.Direction.z >= 0.0f ? caster.Bounds.Min.z : caster.Bounds.Max.z);
            casterMinDepth = std::min(casterMinDepth, glm::dot(nearest, sun.Direction));
        }

        const ShadowCascadeSet cascades = ComputeShadowCascades({
            .CameraViewProjection = camera.GetViewProjection(),
            .CameraPosition       = camera.GetPosition(),
            .LightDirection       = sun.Direction,
            .CasterMinDepth       = casterMinDepth,
            .Settings             = settings
        });
        if (cascades.Cascades.empty()) return;

        const auto count = static_cast<u32>(cascades.Cascades.size());
        EnsureShadowMap(settings.Resolution, count);

        for (u32 i = 0; i < count; ++i)
        {
            const ShadowCascade& cascade = cascades.Cascades[i];

            Renderer::BeginRenderTarget(m_ShadowMap->GetLayerTarget(i));
            DrawCasters(cascade.ViewProjection, casters, infos);
            Renderer::EndRenderTarget();

            m_Shadows.Matrices[i] = cascade.ViewProjection;
            m_Shadows.Cascades[i] = glm::vec4(cascade.FarDepth, cascade.TexelSize, cascade.DepthRange, 0.0f);
        }

        m_Shadows.Params = glm::vec4(static_cast<f32>(count), sun.ShadowStrength, sun.ShadowDepthBias,
                                     sun.ShadowNormalBias);
        m_Shadows.Camera = glm::vec4(cascades.CameraForward, cascades.Distance);
        m_Shadows.Map = glm::vec4(1.0f / static_cast<f32>(settings.Resolution), ShadowBlendFraction,
                                  ShadowFadeStart, 0.0f);
    }

    void ShadowPass::RenderLocal(const Camera& camera, const std::span<const SceneLight3D> lights,
                                 const std::span<const ShadowCaster> casters, const std::span<const CasterInfo> infos,
                                 const ShadowSettings& settings)
    {
        const u32 atlasSize = settings.LocalResolution;
        EnsureLocalAtlas(atlasSize);

        struct Candidate
        {
            usize Light = 0;
            ShadowAtlasRequest Request;
        };

        const Frustum view = Frustum::FromViewProjection(camera.GetViewProjection());
        std::vector<Candidate> candidates;
        for (usize i = 0; i < lights.size(); ++i)
        {
            const SceneLight3D& light = lights[i];
            if (!light.CastsShadows || light.Id == 0 || light.ShadowStrength <= 0.0f) continue;
            if (!view.Intersects(LightBounds(light))) continue;

            const f32 distance = glm::distance(camera.GetPosition(), light.Position);
            const bool point = IsPointLight(light);
            candidates.push_back({ i, {
                .Importance = distance <= light.Range ? 1.0f : light.Range / distance,
                .Faces      = point ? CubeFaceCount : 1u,
                .MaxSize    = point ? atlasSize / 8 : atlasSize / 4
            } });
        }

        std::ranges::stable_sort(candidates, std::ranges::greater{},
                                 [](const Candidate& candidate) { return candidate.Request.Importance; });

        std::vector<ShadowAtlasRequest> requests;
        requests.reserve(candidates.size());
        for (const Candidate& candidate : candidates)
            requests.push_back(candidate.Request);

        const std::vector<std::vector<ShadowAtlasTile>> layout =
            LayoutShadowAtlas(requests, atlasSize, MinShadowTile, MaxShadowTiles);

        const f32 texel = 1.0f / static_cast<f32>(atlasSize);
        bool rendering = false;

        for (usize r = 0; r < candidates.size(); ++r)
        {
            const std::vector<ShadowAtlasTile>& tiles = layout[r];
            if (tiles.empty()) continue;

            const SceneLight3D& light = lights[candidates[r].Light];
            const bool point = IsPointLight(light);
            const auto first = static_cast<i32>(m_LocalTiles.size());

            ShadowSignature signature;
            signature.Add(light.Position);
            signature.Add(light.Direction);
            signature.Add(light.Range);
            signature.Add(light.CosOuter);

            for (u32 face = 0; face < tiles.size(); ++face)
            {
                const ShadowAtlasTile& tile = tiles[face];
                const ShadowView shadowView = point ? CubeShadowView(light, face, tile.Size) : SpotShadowView(light);
                const auto size = static_cast<f32>(tile.Size);

                m_LocalTiles.push_back({
                    .ViewProjection = shadowView.ViewProjection,
                    .Rect           = glm::vec4(glm::vec2(tile.Offset) * texel, size * texel,
                                                2.0f * shadowView.TanHalfFov / size)
                });
                signature.Add(tile.Offset);
                signature.Add(tile.Size);
            }

            const AABB reach = LightBounds(light);
            for (usize c = 0; c < casters.size(); ++c)
            {
                const ShadowCaster& caster = casters[c];
                if (!infos[c].Casts || !Overlaps(reach, caster.Bounds)) continue;

                signature.Add(caster.Geometry.get());
                signature.Add(caster.Submesh);
                signature.Add(caster.Material.get());
                signature.Add(caster.Transform);
            }

            m_LocalLights[light.Id] = first;

            u64& cached = m_LocalCache[light.Id];
            if (cached == signature.Get()) continue;
            cached = signature.Get();

            if (!rendering)
            {
                Renderer::BeginRenderTarget(m_LocalAtlas->GetLayerTarget(0), RenderTargetLoad::Keep);
                rendering = true;
            }

            for (u32 face = 0; face < tiles.size(); ++face)
            {
                const ShadowAtlasTile& tile = tiles[face];
                Renderer::SetTargetViewport({
                    .X      = static_cast<i32>(tile.Offset.x),
                    .Y      = static_cast<i32>(tile.Offset.y),
                    .Width  = tile.Size,
                    .Height = tile.Size
                });
                Renderer::Submit(m_Clear, m_FullscreenTriangle);
                DrawCasters(m_LocalTiles[static_cast<usize>(first) + face].ViewProjection, casters, infos);
            }
        }

        if (rendering)
            Renderer::EndRenderTarget();

        std::erase_if(m_LocalCache, [this](const auto& entry)
        {
            return !m_LocalLights.contains(entry.first);
        });
    }

    void ShadowPass::EnsureShadowMap(const u32 resolution, const u32 cascades)
    {
        if (m_ShadowMap && m_ShadowMap->GetWidth() == resolution && m_ShadowMap->GetLayerCount() == cascades) return;

        m_ShadowMap = TextureArray::Create({
            .Width        = resolution,
            .Height       = resolution,
            .Layers       = cascades,
            .Format       = ImageFormat::Depth32F,
            .Filter       = TextureFilter::Linear,
            .CompareDepth = true
        });
    }

    void ShadowPass::EnsureLocalAtlas(const u32 resolution)
    {
        if (m_LocalAtlas && m_LocalAtlas->GetWidth() == resolution) return;

        m_LocalAtlas = TextureArray::Create({
            .Width        = resolution,
            .Height       = resolution,
            .Layers       = 1,
            .Format       = ImageFormat::Depth32F,
            .Filter       = TextureFilter::Linear,
            .CompareDepth = true
        });
        m_LocalCache.clear();
    }

    Ref<Material> ShadowPass::GetCutoutCaster(const Ref<Texture2D>& texture)
    {
        if (const auto it = m_CutoutCasters.find(texture.get());
            it != m_CutoutCasters.end() && it->second.Texture.lock() == texture)
            return it->second.Instance;

        Ref<Material> material = Material::Create(m_CutoutPipeline);
        material->SetTexture("u_BaseColorMap", texture);
        m_CutoutCasters.insert_or_assign(texture.get(), CutoutCasterEntry{ .Texture = texture, .Instance = material });
        return material;
    }
}
