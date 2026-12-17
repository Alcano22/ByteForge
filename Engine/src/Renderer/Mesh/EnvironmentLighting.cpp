#include "Renderer/Mesh/EnvironmentLighting.h"
#include "Engine/Assets/AssetManager.h"
#include "Engine/Renderer/MeshVertex.h"
#include "Engine/Renderer/Pipeline.h"
#include "Engine/Renderer/Renderer.h"
#include "Renderer/BuiltInShaders.h"

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <bit>
#include <cmath>
#include <string>
#include <utility>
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

        constexpr u32 PrefilterSamples = 128;
        constexpr u32 BrdfLutSize      = 64;
        constexpr u32 BrdfLutSamples   = 512;

        struct PrefilterDraw
        {
            glm::vec4 Params;
            glm::vec4 Source;
            glm::vec4 SkyColor;
            glm::vec4 HorizonColor;
            glm::vec4 GroundColor;
        };

        struct BrdfLutParams
        {
            u32 Size;
            u32 SampleCount;
        };

        Ref<EnvironmentMapAsset> LoadMap(const EnvironmentSettings& environment)
        {
            return environment.Mode == EnvironmentMode::Hdri && environment.Map.IsSet()
                 ? AssetManager::LoadEnvironmentMap(environment.Map) : nullptr;
        }

        Ref<TextureCube> CreateSpecularCube(const u32 size)
        {
            return TextureCube::Create({
                .Size      = size,
                .Format    = ImageFormat::RGBA16F,
                .MipLevels = static_cast<u32>(std::bit_width(size)) - 2,
                .Filter    = TextureFilter::Linear
            });
        }
    }

    EnvironmentLighting::EnvironmentLighting(const MeshRendererSpec& spec, const bool linearizeColors,
                                             Ref<Mesh> fullscreenTriangle, Ref<Texture2D> blackTexture)
        : m_LinearizeColors(linearizeColors), m_FullscreenTriangle(std::move(fullscreenTriangle)),
          m_BlackTexture(std::move(blackTexture))
    {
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
        m_Skybox->SetTexture("u_EnvironmentMap", m_BlackTexture);
        m_SkyboxTexture = m_BlackTexture;

        m_Specular = CreateSpecularCube(RenderPipelineReflections{}.Resolution);

        m_BrdfLut = StorageTexture::Create({
            .Width  = BrdfLutSize,
            .Height = BrdfLutSize,
            .Format = ImageFormat::RG16F
        });
        m_BrdfKernel = ComputeKernel::Load(GetBuiltInShaderPath("BrdfLut.hlsl"));
        m_BrdfKernel->Set("u_Lut", m_BrdfLut);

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
    }

    void EnvironmentLighting::Prepare(const EnvironmentSettings& environment)
    {
        EnsureBrdfLut();

        if (!m_ReflectionsEnabled) return;

        const Ref<EnvironmentMapAsset> map = LoadMap(environment);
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

        Filter(key, map ? map->GetTexture() : nullptr);

        m_FilteredEnvironment = key;
        m_FilteredMapRevision = revision;
        m_SpecularReady = true;
    }

    void EnvironmentLighting::SetReflections(const RenderPipelineReflections& reflections)
    {
        m_ReflectionsEnabled = reflections.Enabled;
        if (reflections.Resolution == m_Specular->GetSize()) return;

        m_Specular = CreateSpecularCube(reflections.Resolution);
        m_SpecularReady = false;
    }

    SceneEnvironment EnvironmentLighting::Update(const EnvironmentSettings& environment,
                                                 const std::span<const SceneDirectionalLight> directional)
    {
        const Ref<EnvironmentMapAsset> map = LoadMap(environment);
        const u64 mapRevision = map ? map->GetRevision() : 0;

        EnvironmentSettings ambientKey = environment;
        ambientKey.AmbientOcclusion = {};

        if (!m_AmbientReady || ambientKey != m_AmbientKey || mapRevision != m_AmbientMapRevision)
        {
            m_AmbientKey = ambientKey;
            m_AmbientMapRevision = mapRevision;
            m_Sky = PrepareSkyGradient(environment, m_LinearizeColors);
            m_AmbientSH = map ? ProjectAmbient(map->GetProbe(), environment.Rotation, environment.Intensity)
                              : ProjectAmbient(m_Sky);
            m_AmbientReady = true;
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
        if (environment.Mode == EnvironmentMode::Procedural && sunSize > 0.0f && !directional.empty())
        {
            const auto brightness = [](const SceneDirectionalLight& light)
            {
                return light.Color.r + light.Color.g + light.Color.b;
            };
            const SceneDirectionalLight& sun = *std::ranges::max_element(directional, {}, brightness);

            const f32 radius = glm::radians(sunSize) * 0.5f;
            sceneEnvironment.SunDirection = -sun.Direction;
            sceneEnvironment.SunColor     = sun.Color * SunDiscBrightness;
            sceneEnvironment.SunCosOuter  = std::cos(radius);
            sceneEnvironment.SunCosInner  = std::cos(radius * 0.7f);
        }

        sceneEnvironment.Specular = glm::vec4(useMap ? std::sin(rotation) : 0.0f,
                                              useMap ? std::cos(rotation) : 1.0f,
                                              static_cast<f32>(m_Specular->GetMipLevels() - 1),
                                              m_ReflectionsEnabled && m_SpecularReady ? 1.0f : 0.0f);

        return sceneEnvironment;
    }

    void EnvironmentLighting::DrawSkybox(const glm::mat4& inverseViewProjection)
    {
        const Ref<Texture2D>& texture = m_SkyboxMap ? m_SkyboxMap : m_BlackTexture;
        if (texture != m_SkyboxTexture)
        {
            m_Skybox->SetTexture("u_EnvironmentMap", texture);
            m_SkyboxTexture = texture;
        }

        Renderer::Submit(m_Skybox, m_FullscreenTriangle, SkyboxDraw{
            .InverseViewProjection = inverseViewProjection,
            .Map                   = m_SkyboxMapParams
        });
    }

    void EnvironmentLighting::EnsureBrdfLut()
    {
        if (m_BrdfLutReady || Renderer::IsFrameSkipped()) return;

        const BrdfLutParams params{ .Size = BrdfLutSize, .SampleCount = BrdfLutSamples };
        Renderer::Dispatch(m_BrdfKernel, params, m_BrdfKernel->GroupsForThreads({ BrdfLutSize, BrdfLutSize }));
        m_BrdfLutReady = true;
    }

    void EnvironmentLighting::Filter(const EnvironmentSettings& environment, const Ref<Texture2D>& map)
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

        const u32 mips = m_Specular->GetMipLevels();
        for (u32 mip = 0; mip < mips; ++mip)
        {
            const f32 roughness = mips > 1 ? static_cast<f32>(mip) / static_cast<f32>(mips - 1) : 0.0f;
            const u32 faceSize = std::max(1u, m_Specular->GetSize() >> mip);

            for (u32 face = 0; face < CubeFaceCount; ++face)
            {
                Renderer::BeginRenderTarget(m_Specular->GetFaceTarget(face, mip));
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
}
