#include "Engine/Renderer/MeshRenderer.h"
#include "Engine/Core/Log.h"
#include "Engine/Math/Frustum.h"
#include "Engine/Assets/AssetManager.h"
#include "Engine/Renderer/MeshVertex.h"
#include "Engine/Renderer/Renderer.h"
#include "Engine/Renderer/ShadowCascades.h"
#include "Engine/Renderer/TemporalJitter.h"
#include "Renderer/BuiltInShaders.h"
#include "Renderer/ColorSpace.h"
#include "Renderer/MaterialShaderCache.h"

#include <glm/gtc/matrix_access.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/packing.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <vector>

namespace ByteForge
{
    namespace
    {
        struct SkyboxDraw
        {
            glm::mat4 InverseViewProjection;
            glm::vec4 Map;
        };

        constexpr u32 EnvironmentSpecularSize = 256;
        constexpr u32 EnvironmentSpecularMips = 7;
        constexpr u32 PrefilterSamples        = 128;
        constexpr u32 BrdfLutSize             = 64;
        constexpr u32 BrdfLutSamples          = 512;

        struct PrefilterDraw
        {
            glm::vec4 Params;
            glm::vec4 Source;
            glm::vec4 SkyColor;
            glm::vec4 HorizonColor;
            glm::vec4 GroundColor;
        };

        const std::vector<glm::vec2>& BrdfLutData()
        {
            static const std::vector<glm::vec2> lut = ComputeBrdfLut(BrdfLutSize, BrdfLutSamples);
            return lut;
        }

        Ref<Texture2D> CreateBrdfLutTexture()
        {
            const std::vector<glm::vec2>& lut = BrdfLutData();

            std::vector<std::byte> bytes(lut.size() * 4 * sizeof(u16));
            auto* halves = reinterpret_cast<u16*>(bytes.data());
            for (usize i = 0; i < lut.size(); ++i)
            {
                halves[i * 4 + 0] = glm::packHalf1x16(lut[i].x);
                halves[i * 4 + 1] = glm::packHalf1x16(lut[i].y);
                halves[i * 4 + 2] = glm::packHalf1x16(0.0f);
                halves[i * 4 + 3] = glm::packHalf1x16(1.0f);
            }

            return Texture2D::Create(BrdfLutSize, BrdfLutSize, bytes, {
                .Format       = ImageFormat::RGBA16F,
                .Filter       = TextureFilter::Linear,
                .Wrap         = TextureWrap::ClampToEdge,
                .GenerateMips = false
            });
        }

        ShadowSettings s_ShadowSettings;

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

        constexpr ImageFormat AmbientOcclusionFormat = ImageFormat::RG16F;

        struct AmbientOcclusionDraw
        {
            glm::mat4 InverseProjection;
            std::array<glm::vec4, 3> ViewRows;
            glm::vec4 Params;
        };
        static_assert(sizeof(AmbientOcclusionDraw) == 128, "AmbientOcclusionDraw must fit the guaranteed push constant size");

        struct AmbientOcclusionTemporalDraw
        {
            glm::vec4 Params;
        };

        constexpr f32 AoTemporalBlend = 0.1f;
        constexpr u64 AoNoiseFrames   = 64;

        std::array<glm::vec4, 3> ToRows(const glm::mat4& matrix)
        {
            return {{ glm::row(matrix, 0), glm::row(matrix, 1), glm::row(matrix, 2) }};
        }
    }

    MeshRenderer::MeshRenderer(const MeshRendererSpec& spec)
        : m_Spec(spec)
    {
        if (spec.VelocityFormat == ImageFormat::None)
            throw LogicError("MeshRendererSpec: a velocity format is required, mesh shaders write motion vectors");

        m_LinearizeColors = Renderer::StoresLinearColor(spec.ColorFormat);

        constexpr std::array<std::byte, 4> white{ std::byte{ 255 }, std::byte{ 255 },
                                                  std::byte{ 255 }, std::byte{ 255 } };
        m_WhiteTexture = Texture2D::Create(1, 1, white, { .Filter = TextureFilter::Nearest, .GenerateMips = false });

        m_Shaders = MakeScope<MaterialShaderCache>(
            "MeshRenderer", ShaderDomain::Mesh, spec.EntityIdFormat != ImageFormat::None, m_LinearizeColors,
            [this](const Ref<Shader>& program, const BlendMode blend, const bool doubleSided)
            {
                return CreatePipeline(program, blend, doubleSided);
            },
            GetBuiltInShaderPath("MeshError.hlsl"), m_WhiteTexture);

        std::vector<ColorAttachment> skyboxAttachments{
            { .Format = spec.ColorFormat    },
            { .Format = spec.VelocityFormat }
        };
        std::vector<std::string> skyboxDefines;
        if (spec.EntityIdFormat != ImageFormat::None)
        {
            skyboxAttachments.push_back({ .Format = spec.EntityIdFormat });
            skyboxDefines.emplace_back("ENTITY_ID");
        }

        m_Skybox = Material::Create(Pipeline::Create({
            .Shader           = Shader::Load(GetBuiltInShaderPath("Skybox.hlsl"), std::move(skyboxDefines)),
            .VertexLayout     = MeshVertex::GetLayout(),
            .Cull             = CullMode::None,
            .ColorAttachments = std::move(skyboxAttachments),
            .DepthFormat      = spec.DepthFormat,
            .DepthTest        = false,
            .DepthWrite       = false
        }));
        m_FullscreenTriangle = MeshPrimitives::CreateFullscreenTriangle();

        constexpr std::array<std::byte, 4> black{ std::byte{ 0 }, std::byte{ 0 },
                                                  std::byte{ 0 }, std::byte{ 255 } };
        m_BlackTexture = Texture2D::Create(1, 1, black, {
            .Format       = ImageFormat::RGBA8_UNORM,
            .Filter       = TextureFilter::Nearest,
            .GenerateMips = false
        });
        m_Skybox->SetTexture("u_EnvironmentMap", m_BlackTexture);
        m_SkyboxTexture = m_BlackTexture;

        m_EnvironmentSpecular = TextureCube::Create({
            .Size      = EnvironmentSpecularSize,
            .Format    = ImageFormat::RGBA16F,
            .MipLevels = EnvironmentSpecularMips,
            .Filter    = TextureFilter::Linear
        });
        m_BrdfLut = CreateBrdfLutTexture();

        m_Prefilter = Material::Create(Pipeline::Create({
            .Shader           = Shader::Load(GetBuiltInShaderPath("EnvironmentPrefilter.hlsl"), {}),
            .VertexLayout     = MeshVertex::GetLayout(),
            .Cull             = CullMode::None,
            .ColorAttachments = { { .Format = ImageFormat::RGBA16F } },
            .DepthFormat      = ImageFormat::None,
            .DepthTest        = false,
            .DepthWrite       = false
        }));
        m_Prefilter->SetTexture("u_Source", m_BlackTexture);
        m_PrefilterSource = m_BlackTexture;

        const auto createCaster = [](std::vector<std::string> defines)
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
        };
        m_ShadowCaster = Material::Create(createCaster({}));
        m_CutoutCasterPipeline = createCaster({ "ALPHA_CUTOUT" });
        EnsureShadowMap(1, 1);

        const auto createPrepass = [](const Ref<Shader>& shader, const bool doubleSided)
        {
            return Pipeline::Create({
                .Shader           = shader,
                .VertexLayout     = MeshVertex::GetLayout(),
                .Cull             = doubleSided ? CullMode::None : CullMode::Back,
                .Front            = FrontFace::CounterClockwise,
                .ColorAttachments = { { .Format = PrepassNormalFormat }, { .Format = PrepassVelocityFormat } },
                .DepthFormat      = PrepassDepthFormat,
                .DepthTest        = true,
                .DepthWrite       = true
            });
        };

        const Ref<Shader> prepass = Shader::Load(GetBuiltInShaderPath("DepthPrepass.hlsl"), {});
        const Ref<Shader> prepassCutout = Shader::Load(GetBuiltInShaderPath("DepthPrepass.hlsl"), { "ALPHA_CUTOUT" });
        for (usize side = 0; side < 2; ++side)
        {
            m_PrepassMaterials[side] = Material::Create(createPrepass(prepass, side == 1));
            m_PrepassCutoutPipelines[side] = createPrepass(prepassCutout, side == 1);
        }

        const auto createAmbientOcclusion = [](const char* file)
        {
            return Pipeline::Create({
                .Shader           = Shader::Load(GetBuiltInShaderPath(file), {}),
                .VertexLayout     = MeshVertex::GetLayout(),
                .Cull             = CullMode::None,
                .ColorAttachments = { { .Format = AmbientOcclusionFormat } },
                .DepthFormat      = ImageFormat::None,
                .DepthTest        = false,
                .DepthWrite       = false
            });
        };
        m_AoMaterial = Material::Create(createAmbientOcclusion("AmbientOcclusion.hlsl"));
        m_AoFilterMaterial = Material::Create(createAmbientOcclusion("AmbientOcclusionFilter.hlsl"));

        const Ref<Pipeline> temporal = createAmbientOcclusion("AmbientOcclusionTemporal.hlsl");
        const Ref<Pipeline> upsample = createAmbientOcclusion("AmbientOcclusionUpsample.hlsl");
        for (usize i = 0; i < 2; ++i)
        {
            m_AoTemporalMaterials[i] = Material::Create(temporal);
            m_AoUpsampleMaterials[i] = Material::Create(upsample);
        }
    }

    MeshRenderer::~MeshRenderer() = default;

    Ref<Pipeline> MeshRenderer::CreatePipeline(const Ref<Shader>& program,
                                               const BlendMode blend, const bool doubleSided) const
    {
        const bool hasDepth = m_Spec.DepthFormat != ImageFormat::None;

        std::vector<ColorAttachment> attachments{
            { .Format = m_Spec.ColorFormat, .Blend = blend },
            { .Format = m_Spec.VelocityFormat }
        };
        if (m_Spec.EntityIdFormat != ImageFormat::None)
            attachments.push_back({ .Format = m_Spec.EntityIdFormat });

        return Pipeline::Create({
            .Shader           = program,
            .VertexLayout     = MeshVertex::GetLayout(),
            .Cull             = doubleSided ? CullMode::None : CullMode::Back,
            .Front            = FrontFace::CounterClockwise,
            .ColorAttachments = std::move(attachments),
            .DepthFormat      = m_Spec.DepthFormat,
            .DepthTest        = hasDepth,
            .DepthWrite       = hasDepth
        });
    }

    void MeshRenderer::BeginScene(const Camera& camera, const std::span<const Light3D> lights,
                                  const EnvironmentSettings& environment)
    {
        if (m_InScene)
            throw LogicError("MeshRenderer::BeginScene: the previous scene has not been ended with EndScene");

        const u64 frame = Renderer::GetFrameNumber();
        if (frame != m_Frame)
        {
            m_Frame = frame;
            EvictUnusedMaterials();

            m_PreviousViewProjection = m_HasViewProjection ? m_CurrentViewProjection : camera.GetViewProjection();
            m_CurrentViewProjection = camera.GetViewProjection();
            m_HasViewProjection = true;
        }

        if (m_Pass == MeshPass::DepthPrepass)
        {
            glm::mat4 jitter(1.0f);
            jitter[3][0] = m_Jitter.x;
            jitter[3][1] = m_Jitter.y;
            m_PrepassCamera = PrepassCamera{
                .View        = camera.GetView(),
                .Projection  = jitter * camera.GetProjection(),
                .Perspective = camera.IsPerspective()
            };
        }

        m_AoActive = m_Pass == MeshPass::Main && m_AoFrame == frame && m_AoResult;

        const PreparedLights3D prepared = PrepareLights3D(lights, camera.GetPosition(), m_LinearizeColors);
        if ((prepared.Dropped > 0 || prepared.DroppedDirectional > 0) && !m_LightOverflowReported)
        {
            CORE_WARN("MeshRenderer: more than {} directional or {} other 3D lights, {} light(s) are left out",
                      MaxDirectionalLights, MaxLights3D, prepared.Dropped + prepared.DroppedDirectional);
            m_LightOverflowReported = true;
        }

        const Ref<EnvironmentMapAsset> map = environment.Mode == EnvironmentMode::Hdri && environment.Map.IsSet()
                                           ? AssetManager::LoadEnvironmentMap(environment.Map) : nullptr;
        const u64 mapRevision = map ? map->GetRevision() : 0;

        EnvironmentSettings ambientKey = environment;
        ambientKey.AmbientOcclusion = {};

        if (!m_EnvironmentReady || ambientKey != m_EnvironmentSettings || mapRevision != m_EnvironmentMapRevision)
        {
            m_EnvironmentSettings = ambientKey;
            m_EnvironmentMapRevision = mapRevision;
            m_Sky = PrepareSkyGradient(environment, m_LinearizeColors);
            m_AmbientSH = map ? ProjectAmbient(map->GetProbe(), environment.Rotation, environment.Intensity)
                              : ProjectAmbient(m_Sky);
            m_EnvironmentReady = true;
        }

        const bool useMap = environment.Mode == EnvironmentMode::Hdri;
        m_SkyboxMap = map && map->GetState() == AssetLoadState::Loaded ? map->GetTexture() : nullptr;
        const f32 rotation = std::isfinite(environment.Rotation) ? glm::radians(environment.Rotation) : 0.0f;
        const f32 intensity = std::isfinite(environment.Intensity) ? std::max(environment.Intensity, 0.0f) : 0.0f;
        m_SkyboxMapParams = glm::vec4(useMap ? 1.0f : 0.0f, std::sin(rotation), std::cos(rotation), intensity);

        SceneEnvironment sceneEnvironment{
            .AmbientSH    = m_AmbientSH,
            .SkyColor     = m_Sky.Sky,
            .HorizonColor = m_Sky.Horizon,
            .GroundColor  = m_Sky.Ground
        };

        const f32 sunSize = std::isfinite(environment.Sky.SunSize) ? std::clamp(environment.Sky.SunSize, 0.0f, MaxSunSize)
                                                                   : 0.0f;
        if (environment.Mode == EnvironmentMode::Procedural && sunSize > 0.0f && !prepared.Directional.empty())
        {
            const auto brightness = [](const SceneDirectionalLight& light)
            {
                return light.Color.r + light.Color.g + light.Color.b;
            };
            const SceneDirectionalLight& sun = *std::ranges::max_element(prepared.Directional, {}, brightness);

            const f32 radius = glm::radians(sunSize) * 0.5f;
            sceneEnvironment.SunDirection = -sun.Direction;
            sceneEnvironment.SunColor     = sun.Color * SunDiscBrightness;
            sceneEnvironment.SunCosOuter  = std::cos(radius);
            sceneEnvironment.SunCosInner  = std::cos(radius * 0.7f);
        }

        sceneEnvironment.Specular = glm::vec4(useMap ? std::sin(rotation) : 0.0f,
                                              useMap ? std::cos(rotation) : 1.0f,
                                              static_cast<f32>(m_EnvironmentSpecular->GetMipLevels() - 1),
                                              m_SpecularReady ? 1.0f : 0.0f);

        m_InverseViewProjection = glm::inverse(camera.GetViewProjection());

        SceneShadows shadows = m_Shadows;
        shadows.Map.w = m_ShadowCascadeDebug ? 1.0f : 0.0f;

        Renderer::BeginScene(camera, SceneLighting{
            .Ambient           = glm::vec3(0.0f),
            .DirectionalLights = prepared.Directional,
            .Lights3D          = prepared.Lights,
            .Environment       = sceneEnvironment,
            .Shadows           = shadows,
            .Motion            = { .Jitter = m_Jitter, .PreviousViewProjection = m_PreviousViewProjection },
            .AmbientOcclusion  = {
                .Enabled           = m_AoActive,
                .SpecularOcclusion = m_AmbientOcclusion.SpecularOcclusion,
                .Debug             = m_AmbientOcclusionDebug
            }
        });
        m_InScene = true;
    }

    void MeshRenderer::EndScene()
    {
        if (!m_InScene)
            throw LogicError("MeshRenderer::EndScene: BeginScene has not been called");

        m_InScene = false;
    }

    void MeshRenderer::DrawSkybox()
    {
        if (!m_InScene)
            throw LogicError("MeshRenderer::DrawSkybox: call it between BeginScene and EndScene");

        if (m_Pass == MeshPass::DepthPrepass) return;

        const Ref<Texture2D>& texture = m_SkyboxMap ? m_SkyboxMap : m_BlackTexture;
        if (texture != m_SkyboxTexture)
        {
            m_Skybox->SetTexture("u_EnvironmentMap", texture);
            m_SkyboxTexture = texture;
        }

        Renderer::Submit(m_Skybox, m_FullscreenTriangle, SkyboxDraw{
            .InverseViewProjection = m_InverseViewProjection,
            .Map                   = m_SkyboxMapParams
        });
    }

    void MeshRenderer::PrepareEnvironment(const EnvironmentSettings& environment)
    {
        if (m_InScene)
            throw LogicError("MeshRenderer::PrepareEnvironment: call it before BeginScene, outside any render target");

        m_AmbientOcclusion = environment.AmbientOcclusion;

        const Ref<EnvironmentMapAsset> map = environment.Mode == EnvironmentMode::Hdri && environment.Map.IsSet()
                                           ? AssetManager::LoadEnvironmentMap(environment.Map) : nullptr;

        if (map && map->GetState() != AssetLoadState::Loaded)
        {
            m_SpecularReady = false;
            return;
        }

        EnvironmentSettings key = environment;
        key.Rotation = 0.0f;
        key.Sky.SunSize = 0.0f;
        key.AmbientOcclusion = {};
        const u64 revision = map ? map->GetRevision() : 0;

        if (m_SpecularReady && key == m_FilteredEnvironment && revision == m_FilteredMapRevision) return;
        if (Renderer::IsFrameSkipped()) return;

        FilterEnvironment(key, map ? map->GetTexture() : nullptr);

        m_FilteredEnvironment = key;
        m_FilteredMapRevision = revision;
        m_SpecularReady = true;
    }

    const ShadowSettings& MeshRenderer::GetShadowSettings() { return s_ShadowSettings; }

    void MeshRenderer::SetShadowSettings(const ShadowSettings& settings)
    {
        s_ShadowSettings = settings.Sanitized();
    }

    void MeshRenderer::RenderShadows(const Camera& camera, const std::span<const Light3D> lights,
                                     const std::span<const ShadowCaster> casters)
    {
        if (m_InScene)
            throw LogicError("MeshRenderer::RenderShadows: call it before BeginScene, outside any render target");

        m_Shadows = {};

        const PreparedLights3D prepared = PrepareLights3D(lights, camera.GetPosition(), m_LinearizeColors);
        const auto sun = std::ranges::find_if(prepared.Directional, &SceneDirectionalLight::CastsShadows);
        if (sun == prepared.Directional.end() || Renderer::IsFrameSkipped())
            return;

        f32 casterMinDepth = std::numeric_limits<f32>::max();
        for (const ShadowCaster& caster : casters)
        {
            const glm::vec3 nearest(sun->Direction.x >= 0.0f ? caster.Bounds.Min.x : caster.Bounds.Max.x,
                                    sun->Direction.y >= 0.0f ? caster.Bounds.Min.y : caster.Bounds.Max.y,
                                    sun->Direction.z >= 0.0f ? caster.Bounds.Min.z : caster.Bounds.Max.z);
            casterMinDepth = std::min(casterMinDepth, glm::dot(nearest, sun->Direction));
        }

        const ShadowSettings& settings = s_ShadowSettings;
        const ShadowCascadeSet cascades = ComputeShadowCascades({
            .CameraViewProjection = camera.GetViewProjection(),
            .CameraPosition       = camera.GetPosition(),
            .LightDirection       = sun->Direction,
            .CasterMinDepth       = casterMinDepth,
            .Settings             = settings
        });
        if (cascades.Cascades.empty()) return;

        const auto count = static_cast<u32>(cascades.Cascades.size());
        EnsureShadowMap(settings.Resolution, count);

        std::vector<std::optional<AlphaCutout>> cutouts(casters.size());
        for (usize i = 0; i < casters.size(); ++i)
            cutouts[i] = FindAlphaCutout(casters[i].Material.get());

        for (u32 i = 0; i < count; ++i)
        {
            const ShadowCascade& cascade = cascades.Cascades[i];
            const Frustum frustum = Frustum::FromViewProjection(cascade.ViewProjection);

            Renderer::BeginRenderTarget(m_ShadowMap->GetLayerTarget(i));
            for (usize c = 0; c < casters.size(); ++c)
            {
                const ShadowCaster& caster = casters[c];
                if (!caster.Geometry || caster.Submesh >= caster.Geometry->GetSubmeshes().size() ||
                    !frustum.Intersects(caster.Bounds)) continue;

                const Submesh& part = caster.Geometry->GetSubmeshes()[caster.Submesh];
                const DrawRange range{ .Count = part.Count, .First = part.First };
                const glm::mat4 transform = cascade.ViewProjection * caster.Transform;

                if (const std::optional<AlphaCutout>& cutout = cutouts[c])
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

                Renderer::Submit(m_ShadowCaster, caster.Geometry, ShadowDraw{ .LightModelViewProjection = transform },
                                 range);
            }
            Renderer::EndRenderTarget();

            m_Shadows.Matrices[i] = cascade.ViewProjection;
            m_Shadows.Cascades[i] = glm::vec4(cascade.FarDepth, cascade.TexelSize, cascade.DepthRange, 0.0f);
        }

        m_Shadows.Params = glm::vec4(static_cast<f32>(count), sun->ShadowStrength, sun->ShadowDepthBias,
                                     sun->ShadowNormalBias);
        m_Shadows.Camera = glm::vec4(cascades.CameraForward, cascades.Distance);
        m_Shadows.Map = glm::vec4(1.0f / static_cast<f32>(settings.Resolution), ShadowBlendFraction,
                                  ShadowFadeStart, 0.0f);
    }

    void MeshRenderer::SetTemporalJitter(const bool enabled, const glm::uvec2 targetSize)
    {
        if (!enabled || targetSize.x == 0 || targetSize.y == 0)
        {
            m_Jitter = glm::vec2(0.0f);
            return;
        }

        const glm::vec2 pixels = GetTemporalJitter(Renderer::GetFrameNumber());
        m_Jitter = pixels * 2.0f / glm::vec2(targetSize);
    }

    bool MeshRenderer::BeginDepthPrepass(const glm::uvec2 size)
    {
        if (m_InScene || m_Pass != MeshPass::Main)
            throw LogicError("MeshRenderer::BeginDepthPrepass: call it outside any scene, prepass and render target");

        if (size.x == 0 || size.y == 0 || !m_AmbientOcclusion.Enabled)
            return false;

        bool resized = false;
        if (!m_Prepass || m_Prepass->GetWidth() != size.x || m_Prepass->GetHeight() != size.y)
        {
            m_Prepass = RenderTarget::Create({
                .Width        = size.x,
                .Height       = size.y,
                .ColorFormats = { PrepassNormalFormat, PrepassVelocityFormat },
                .DepthFormat  = PrepassDepthFormat,
                .ClearColor   = glm::vec4(0.0f)
            });
            resized = true;
        }

        EnsureAmbientOcclusionTargets(resized);
        m_PrepassCamera.reset();
        m_PrepassDraws = 0;

        Renderer::BeginRenderTarget(m_Prepass);
        m_Pass = MeshPass::DepthPrepass;
        return true;
    }

    void MeshRenderer::EndDepthPrepass()
    {
        if (m_Pass != MeshPass::DepthPrepass)
            throw LogicError("MeshRenderer::EndDepthPrepass: BeginDepthPrepass has not been called");
        if (m_InScene)
            throw LogicError("MeshRenderer::EndDepthPrepass: end the scene first");

        Renderer::EndRenderTarget();
        m_Pass = MeshPass::Main;

        if (m_PrepassCamera && m_PrepassDraws > 0)
            RenderAmbientOcclusion(*m_PrepassCamera);
    }

    void MeshRenderer::EnsureAmbientOcclusionTargets(const bool prepassResized)
    {
        const bool half = m_AmbientOcclusion.HalfResolution;
        if (!prepassResized && m_AoRaw && half == m_AoHalfResolution) return;
        m_AoHalfResolution = half;

        const glm::uvec2 full{ m_Prepass->GetWidth(), m_Prepass->GetHeight() };
        const glm::uvec2 size = half ? glm::max((full + 1u) / 2u, glm::uvec2(1)) : full;

        const auto create = [](const glm::uvec2 targetSize)
        {
            return RenderTarget::Create({
                .Width        = targetSize.x,
                .Height       = targetSize.y,
                .ColorFormats = { AmbientOcclusionFormat },
                .DepthFormat  = ImageFormat::None,
                .ClearColor   = glm::vec4(1.0f)
            });
        };

        m_AoRaw = create(size);
        m_AoFiltered = create(size);
        for (Ref<RenderTarget>& history : m_AoHistory)
            history = create(size);
        m_AoFull = create(full);
        m_AoHistoryValid = false;

        const Ref<Texture2D> depth = m_Prepass->GetDepthTexture();
        m_AoMaterial->SetTexture("u_Depth", depth);
        m_AoMaterial->SetTexture("u_Normals", m_Prepass->GetColorTexture(0));
        m_AoFilterMaterial->SetTexture("u_Source", m_AoRaw->GetColorTexture(0));

        const Ref<Texture2D> filtered = m_AoFiltered->GetColorTexture(0);
        const Ref<Texture2D> velocity = m_Prepass->GetColorTexture(1);
        for (usize i = 0; i < 2; ++i)
        {
            m_AoTemporalMaterials[i]->SetTexture("u_Current", filtered);
            m_AoTemporalMaterials[i]->SetTexture("u_History", m_AoHistory[i]->GetColorTexture(0, TextureFilter::Linear));
            m_AoTemporalMaterials[i]->SetTexture("u_Velocity", velocity);

            m_AoUpsampleMaterials[i]->SetTexture("u_Source", m_AoHistory[i]->GetColorTexture(0));
            m_AoUpsampleMaterials[i]->SetTexture("u_Depth", depth);
        }

        m_AoResult = m_AoFull->GetColorTexture(0, TextureFilter::Linear);
    }

    void MeshRenderer::RenderAmbientOcclusion(const PrepassCamera& camera)
    {
        const AmbientOcclusionSettings& settings = m_AmbientOcclusion;
        constexpr AmbientOcclusionSettings defaults;

        const f32 radius = std::isfinite(settings.Radius)
                         ? std::clamp(settings.Radius, MinAmbientOcclusionRadius, MaxAmbientOcclusionRadius)
                         : defaults.Radius;
        const f32 intensity = std::isfinite(settings.Intensity)
                            ? std::clamp(settings.Intensity, 0.0f, MaxAmbientOcclusionIntensity)
                            : defaults.Intensity;

        const u64 frame = Renderer::GetFrameNumber();
        const f32 noiseFrame = static_cast<f32>(frame % AoNoiseFrames);

        const AmbientOcclusionDraw draw{
            .InverseProjection = glm::inverse(camera.Projection),
            .ViewRows          = ToRows(camera.View),
            .Params            = glm::vec4(radius, intensity, noiseFrame, camera.Perspective ? 1.0f : 0.0f)
        };

        Renderer::BeginRenderTarget(m_AoRaw);
        Renderer::Submit(m_AoMaterial, m_FullscreenTriangle, draw);
        Renderer::EndRenderTarget();

        Renderer::BeginRenderTarget(m_AoFiltered);
        Renderer::Submit(m_AoFilterMaterial, m_FullscreenTriangle);
        Renderer::EndRenderTarget();

        const u32 read = m_AoHistoryIndex;
        const u32 write = 1 - read;
        const bool historyValid = m_AoHistoryValid && m_AoFrame + 1 == frame;

        Renderer::BeginRenderTarget(m_AoHistory[write]);
        Renderer::Submit(m_AoTemporalMaterials[read], m_FullscreenTriangle, AmbientOcclusionTemporalDraw{
            .Params = glm::vec4(historyValid ? 1.0f : 0.0f, AoTemporalBlend, 0.0f, 0.0f)
        });
        Renderer::EndRenderTarget();

        m_AoHistoryIndex = write;
        m_AoHistoryValid = true;

        Renderer::BeginRenderTarget(m_AoFull);
        Renderer::Submit(m_AoUpsampleMaterials[write], m_FullscreenTriangle, draw);
        Renderer::EndRenderTarget();

        m_AoFrame = frame;
    }

    std::optional<MeshRenderer::AlphaCutout> MeshRenderer::FindAlphaCutout(const MaterialAsset* material)
    {
        if (material == nullptr)
            return std::nullopt;

        const Ref<ShaderAsset>& shader = material->GetShader();
        if (!shader || !shader->GetProgram() || shader->GetDomain() != ShaderDomain::Mesh)
            return std::nullopt;

        AlphaCutout cutout;
        const MaterialData& data = material->GetData();

        for (const ShaderProperty& property : shader->GetProperties())
        {
            const MaterialValue value = ResolveMaterialValue(data, property);

            if (property.Name == "u_AlphaCutoff" && property.Type == ShaderPropertyType::Float)
                cutout.Cutoff = std::get<f32>(value);
            else if (property.Name == "u_BaseColor" && property.Type == ShaderPropertyType::Color)
                cutout.Alpha = std::get<glm::vec4>(value).a;
            else if (property.Name == "u_UVScale" && property.Type == ShaderPropertyType::Vector2)
            {
                const glm::vec2 scale = std::get<glm::vec2>(value);
                cutout.UVTransform.x = scale.x;
                cutout.UVTransform.y = scale.y;
            } else if (property.Name == "u_UVOffset" && property.Type == ShaderPropertyType::Vector2)
            {
                const glm::vec2 offset = std::get<glm::vec2>(value);
                cutout.UVTransform.z = offset.x;
                cutout.UVTransform.w = offset.y;
            } else if (property.Name == "u_BaseColorMap" && property.Type == ShaderPropertyType::Texture)
            {
                const UUID handle = std::get<MaterialTexture>(value).Handle;
                if (const TextureAsset* texture = handle.IsSet() ? material->FindTexture(handle) : nullptr)
                    cutout.Texture = texture->GetTexture();
            }
        }

        if (!(cutout.Cutoff > 0.0f))
            return std::nullopt;
        return cutout;
    }

    Ref<Material> MeshRenderer::GetCutoutCaster(const Ref<Texture2D>& texture)
    {
        if (const auto it = m_CutoutCasters.find(texture.get());
            it != m_CutoutCasters.end() && it->second.Texture.lock() == texture)
            return it->second.Instance;

        Ref<Material> material = Material::Create(m_CutoutCasterPipeline);
        material->SetTexture("u_BaseColorMap", texture);
        m_CutoutCasters.insert_or_assign(texture.get(), CutoutCasterEntry{ .Texture = texture, .Instance = material });
        return material;
    }

    void MeshRenderer::SubmitPrepass(const Ref<Mesh>& mesh, const Submesh& part, const MaterialAsset& material,
                                     const std::array<glm::vec4, 3>& modelRows,
                                     const std::array<glm::vec4, 3>& previousRows)
    {
        ++m_PrepassDraws;

        const DrawRange range{ .Count = part.Count, .First = part.First };
        const bool doubleSided = material.GetData().DoubleSided;

        if (const std::optional<AlphaCutout> cutout = FindAlphaCutout(&material))
        {
            if (cutout->Texture)
            {
                Renderer::Submit(GetPrepassCutout(cutout->Texture, doubleSided), mesh, PrepassCutoutDraw{
                    .ModelRows         = modelRows,
                    .PreviousModelRows = previousRows,
                    .UVTransform       = cutout->UVTransform,
                    .Cutout            = glm::vec4(cutout->Cutoff, cutout->Alpha, 0.0f, 0.0f)
                }, range);
                return;
            }

            if (cutout->Alpha < cutout->Cutoff) return;
        }

        Renderer::Submit(m_PrepassMaterials[doubleSided ? 1 : 0], mesh, PrepassDraw{
            .ModelRows         = modelRows,
            .PreviousModelRows = previousRows
        }, range);
    }

    Ref<Material> MeshRenderer::GetPrepassCutout(const Ref<Texture2D>& texture, const bool doubleSided)
    {
        PrepassCutoutEntry& entry = m_PrepassCutouts[texture.get()];
        if (entry.Texture.lock() != texture)
            entry = PrepassCutoutEntry{ .Texture = texture, .Instances = {} };

        const usize side = doubleSided ? 1 : 0;
        Ref<Material>& instance = entry.Instances[side];
        if (!instance)
        {
            instance = Material::Create(m_PrepassCutoutPipelines[side]);
            instance->SetTexture("u_BaseColorMap", texture);
        }
        return instance;
    }

    void MeshRenderer::DrawMesh(const Ref<Mesh>& mesh, const glm::mat4& transform, const Ref<MaterialAsset>& material,
                                const glm::vec4& tint, const u32 entityId)
    {
        if (!mesh)
            throw LogicError("MeshRenderer::DrawMesh: the mesh must not be null");

        for (usize i = 0; i < mesh->GetSubmeshes().size(); ++i)
            DrawSubmesh(mesh, i, transform, material, tint, entityId);
    }

    void MeshRenderer::DrawSubmesh(const Ref<Mesh>& mesh, usize submesh, const glm::mat4& transform,
                                   const Ref<MaterialAsset>& material, const glm::vec4& tint, const u32 entityId,
                                   const bool receiveShadows, const std::optional<glm::mat4>& previousTransform)
    {
        if (!m_InScene)
            throw LogicError("MeshRenderer: meshes can only be drawn between BeginScene and EndScene");

        if (!mesh)
            throw LogicError("MeshRenderer::DrawSubmesh: the mesh must not be null");

        const std::span<const Submesh> submeshes = mesh->GetSubmeshes();
        if (submesh >= submeshes.size())
        {
            throw LogicError("MeshRenderer::DrawSubmesh: submesh {} does not exist, the mesh has {}",
                             submesh, submeshes.size());
        }

        const Ref<MaterialAsset>& resolved = material ? material : AssetManager::GetDefaultMaterial(ShaderDomain::Mesh);

        const std::array<glm::vec4, 3> modelRows = ToRows(transform);
        const std::array<glm::vec4, 3> previousRows = ToRows(previousTransform.value_or(transform));

        if (m_Pass == MeshPass::DepthPrepass)
        {
            SubmitPrepass(mesh, submeshes[submesh], *resolved, modelRows, previousRows);
            return;
        }

        const DrawData data{
            .ModelRows         = modelRows,
            .PreviousModelRows = previousRows,
            .Tint              = m_LinearizeColors ? SrgbToLinear(tint) : tint,
            .EntityId          = entityId,
            .Flags             = receiveShadows ? 1u : 0u,
            ._Pad              = {}
        };

        const DrawRange range{ .Count = submeshes[submesh].Count, .First = submeshes[submesh].First };
        Renderer::Submit(GetMaterial(resolved), mesh, data, range);
    }

    Ref<Material> MeshRenderer::GetMaterial(const Ref<MaterialAsset>& asset)
    {
        const MaterialShaderCache::Resolved shader = m_Shaders->Resolve(*asset);

        Ref<Material> material;
        if (const auto it = m_Materials.find(asset.get()); it != m_Materials.end() &&
            it->second.Asset.lock() == asset && it->second.Program.lock() == shader.Program &&
            it->second.Pipeline.lock() == shader.Pipeline)
        {
            material = it->second.Instance;
        } else
        {
            material = Material::Create(shader.Pipeline);
            m_Materials.insert_or_assign(asset.get(), MaterialEntry{
                .Asset    = asset,
                .Program  = shader.Program,
                .Pipeline = shader.Pipeline,
                .Instance = material
            });
        }

        if (!shader.IsError)
            m_Shaders->ApplyParameters(*material, *asset, *shader.Program);

        const std::vector<std::string>& textures = shader.Program->GetMaterialLayout().Textures;
        if (std::ranges::contains(textures, "_EnvironmentSpecular"))
            material->SetTexture("_EnvironmentSpecular", m_EnvironmentSpecular);
        if (std::ranges::contains(textures, "_BrdfLut"))
            material->SetTexture("_BrdfLut", m_BrdfLut);
        if (std::ranges::contains(textures, "_ShadowMap"))
            material->SetTexture("_ShadowMap", m_ShadowMap);
        if (std::ranges::contains(textures, "_AmbientOcclusion"))
            material->SetTexture("_AmbientOcclusion", m_AoActive ? m_AoResult : m_WhiteTexture);

        return material;
    }

    void MeshRenderer::FilterEnvironment(const EnvironmentSettings& environment, const Ref<Texture2D>& map)
    {
        const Ref<Texture2D>& source = map ? map : m_BlackTexture;
        if (source != m_PrefilterSource)
        {
            m_Prefilter->SetTexture("u_Source", source);
            m_PrefilterSource = source;
        }

        const SkyGradient sky = PrepareSkyGradient(environment, m_LinearizeColors);
        const f32 intensity = std::isfinite(environment.Intensity) ? std::max(environment.Intensity, 0.0f) : 0.0f;
        const f32 texelSolidAngle = map ? 4.0f * glm::pi<f32>() / (static_cast<f32>(map->GetWidth()) *
                                                                   static_cast<f32>(map->GetHeight()))
                                        : 1.0f;

        const u32 mips = m_EnvironmentSpecular->GetMipLevels();
        for (u32 mip = 0; mip < mips; ++mip)
        {
            const f32 roughness = mips > 1 ? static_cast<f32>(mip) / static_cast<f32>(mips - 1) : 0.0f;
            const u32 faceSize = std::max(1u, m_EnvironmentSpecular->GetSize() >> mip);

            for (u32 face = 0; face < CubeFaceCount; ++face)
            {
                Renderer::BeginRenderTarget(m_EnvironmentSpecular->GetFaceTarget(face, mip));
                Renderer::Submit(m_Prefilter, m_FullscreenTriangle, PrefilterDraw{
                    .Params       = glm::vec4(roughness, map ? 1.0f : 0.0f, intensity, static_cast<f32>(face)),
                    .Source       = glm::vec4(static_cast<f32>(source->GetMipLevels()), texelSolidAngle,
                                              static_cast<f32>(faceSize), static_cast<f32>(PrefilterSamples)),
                    .SkyColor     = glm::vec4(sky.Sky, 0.0f),
                    .HorizonColor = glm::vec4(sky.Horizon, 0.0f),
                    .GroundColor  = glm::vec4(sky.Ground,  0.0f)
                });
                Renderer::EndRenderTarget();
            }
        }
    }

    void MeshRenderer::EnsureShadowMap(const u32 resolution, const u32 cascades)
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

    void MeshRenderer::EvictUnusedMaterials()
    {
        std::erase_if(m_Materials, [](const auto& entry)
        {
            return entry.second.Asset.expired() || entry.second.Program.expired();
        });
        std::erase_if(m_CutoutCasters, [](const auto& entry) { return entry.second.Texture.expired(); });
        std::erase_if(m_PrepassCutouts, [](const auto& entry) { return entry.second.Texture.expired(); });
        m_Shaders->Evict();
    }

    const Ref<Mesh>& MeshRenderer::GetPrimitive(const PrimitiveShape shape)
    {
        Ref<Mesh>& mesh = m_Primitives.at(static_cast<usize>(shape));
        if (!mesh)
            mesh = MeshPrimitives::Create(shape);

        return mesh;
    }
}
