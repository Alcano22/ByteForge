#include "Engine/Renderer/MeshRenderer.h"
#include "Engine/Renderer/MeshVertex.h"
#include "Engine/Renderer/Renderer.h"
#include "Engine/Renderer/ShadowCascades.h"
#include "Engine/Renderer/ShadowAtlas.h"
#include "Engine/Renderer/TemporalJitter.h"
#include "Renderer/BuiltInShaders.h"
#include "Renderer/ColorSpace.h"
#include "Renderer/MaterialShaderCache.h"
#include "Renderer/Mesh/SceneColorPyramid.h"
#include "Renderer/Mesh/EnvironmentLighting.h"
#include "Renderer/Mesh/MeshMaterialQueries.h"
#include "Renderer/Mesh/ShadowPass.h"
#include "Engine/Core/Log.h"
#include "Engine/Math/Frustum.h"
#include "Engine/Assets/AssetManager.h"

#include <glm/gtc/matrix_access.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/packing.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace ByteForge
{
    using MeshMaterialQueries::FindAlphaCutout;
    using MeshMaterialQueries::IsTransparentSurface;
    using MeshMaterialQueries::UsesTransmission;

    namespace
    {
        struct SkyboxDraw
        {
            glm::mat4 InverseViewProjection;
            glm::vec4 Map;
        };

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

        ShadowSettings s_ShadowSettings;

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

        constexpr u32 SceneColorFlag = 1u << 4;
        constexpr u32 UnlitFlag      = 1u << 5;

        constexpr f32 ShadedAmbient = 0.08f;
        constexpr glm::vec4 WireframeColor{ 0.8f, 0.8f, 0.8f, 1.0f };

        AmbientSH ConstantAmbient(const f32 level)
        {
            AmbientSH ambient{};
            ambient[0] = glm::vec3(level / 0.282095f);
            return ambient;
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

        constexpr std::array<std::byte, 4> black{ std::byte{ 0 }, std::byte{ 0 },
                                                  std::byte{ 0 }, std::byte{ 255 } };
        m_BlackTexture = Texture2D::Create(1, 1, black, {
            .Format       = ImageFormat::RGBA8_UNORM,
            .Filter       = TextureFilter::Nearest,
            .GenerateMips = false
        });
        m_FullscreenTriangle = MeshPrimitives::CreateFullscreenTriangle();

        m_Shaders = MakeScope<MaterialShaderCache>(
            "MeshRenderer", ShaderDomain::Mesh, spec.EntityIdFormat != ImageFormat::None, m_LinearizeColors,
            [this](const Ref<Shader>& program, const BlendMode blend, const bool doubleSided)
            {
                return CreatePipeline(program, blend, doubleSided);
            },
            GetBuiltInShaderPath("MeshError.hlsl"), m_WhiteTexture);

        std::vector<ColorAttachment> wireframeAttachments{
            { .Format = spec.ColorFormat },
            { .Format = spec.VelocityFormat, .WriteEnabled = false }
        };
        std::vector<std::string> wireframeDefines;
        if (spec.EntityIdFormat != ImageFormat::None)
        {
            wireframeAttachments.push_back({ .Format = spec.EntityIdFormat });
            wireframeDefines.emplace_back("ENTITY_ID");
        }

        m_Wireframe = Material::Create(Pipeline::Create({
            .Shader           = Shader::Load(GetBuiltInShaderPath("MeshWireframe.hlsl"), std::move(wireframeDefines)),
            .VertexLayout     = MeshVertex::GetLayout(),
            .Cull             = CullMode::None,
            .Polygon          = PolygonMode::Line,
            .ColorAttachments = std::move(wireframeAttachments),
            .DepthFormat      = spec.DepthFormat,
            .DepthTest        = false,
            .DepthWrite       = false
        }));

        m_Environment = MakeScope<EnvironmentLighting>(spec, m_LinearizeColors, m_FullscreenTriangle, m_BlackTexture);

        m_ShadowPass = MakeScope<ShadowPass>(m_FullscreenTriangle);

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

        m_SceneColor = MakeScope<SceneColorPyramid>(m_FullscreenTriangle);
    }

    MeshRenderer::~MeshRenderer() = default;

    Ref<Pipeline> MeshRenderer::CreatePipeline(const Ref<Shader>& program,
                                               const BlendMode blend, const bool doubleSided) const
    {
        const bool hasDepth = m_Spec.DepthFormat != ImageFormat::None;
        const bool blended = blend != BlendMode::None;

        std::vector<ColorAttachment> attachments{
                { .Format = m_Spec.ColorFormat, .Blend = blend },
                { .Format = m_Spec.VelocityFormat, .WriteEnabled = !blended }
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
            .DepthWrite       = hasDepth && !blended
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

        PreparedLights3D prepared = PrepareLights3D(lights, camera.GetPosition(), m_LinearizeColors);
        if ((prepared.Dropped > 0 || prepared.DroppedDirectional > 0) && !m_LightOverflowReported)
        {
            CORE_WARN("MeshRenderer: more than {} directional or {} other 3D lights, {} light(s) are left out",
                      MaxDirectionalLights, MaxLights3D, prepared.Dropped + prepared.DroppedDirectional);
            m_LightOverflowReported = true;
        }

        m_ShadowPass->AssignTiles(prepared.Lights);

        SceneEnvironment sceneEnvironment = m_Environment->Update(environment, prepared.Directional);

        if (m_Shading != MeshShading::Full)
        {
            sceneEnvironment.AmbientSH = ConstantAmbient(m_Shading == MeshShading::Shaded ? ShadedAmbient : 0.0f);
            sceneEnvironment.Specular.w = 0.0f;
        }

        m_InverseViewProjection = glm::inverse(camera.GetViewProjection());
        m_CameraPosition = camera.GetPosition();

        SceneShadows shadows = m_ShadowPass->GetSceneShadows();
        shadows.Map.w = m_ShadowCascadeDebug ? 1.0f : 0.0f;

        Renderer::BeginScene(camera, SceneLighting{
            .Ambient           = glm::vec3(0.0f),
            .DirectionalLights = prepared.Directional,
            .Lights3D          = prepared.Lights,
            .Environment       = sceneEnvironment,
            .Shadows           = shadows,
            .LocalShadows      = m_ShadowPass->GetLocalShadows(),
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

        if (!m_TransparentDraws.empty())
        {
            std::ranges::stable_sort(m_TransparentDraws, std::ranges::greater{}, &TransparentDraw::DistanceSquared);

            const bool refraction = m_SceneColor->HasSource() && std::ranges::any_of(m_TransparentDraws,
                [](const TransparentDraw& draw) { return UsesTransmission(*draw.Material); });
            if (refraction)
                m_SceneColor->Capture();

            for (const TransparentDraw& draw : m_TransparentDraws)
            {
                DrawData data = draw.Data;
                if (refraction)
                    data.Flags |= SceneColorFlag;

                Renderer::Submit(GetMaterial(draw.Material), draw.Geometry, data,
                                 DrawRange{ .Count = draw.Part.Count, .First = draw.Part.First });
            }
            m_TransparentDraws.clear();
        }

        m_InScene = false;
    }

    void MeshRenderer::DrawSkybox()
    {
        if (!m_InScene)
            throw LogicError("MeshRenderer::DrawSkybox: call it between BeginScene and EndScene");

        if (m_Pass == MeshPass::DepthPrepass) return;

        m_Environment->DrawSkybox(m_InverseViewProjection);
    }

    void MeshRenderer::PrepareEnvironment(const EnvironmentSettings& environment)
    {
        if (m_InScene)
            throw LogicError("MeshRenderer::PrepareEnvironment: call it before BeginScene, outside any render target");

        m_AmbientOcclusion = environment.AmbientOcclusion;
        if (m_Shading != MeshShading::Full)
            m_AmbientOcclusion.Enabled = false;

        m_Environment->Prepare(environment);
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

        if (m_Shading == MeshShading::Wireframe || m_Shading == MeshShading::Flat || Renderer::IsFrameSkipped())
        {
            m_ShadowPass->Clear();
            return;
        }

        const PreparedLights3D prepared = PrepareLights3D(lights, camera.GetPosition(), m_LinearizeColors);
        m_ShadowPass->Render(camera, prepared, casters, s_ShadowSettings);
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

    void MeshRenderer::SetSceneTarget(const Ref<RenderTarget>& target)
    {
        if (m_InScene || m_Pass != MeshPass::Main)
            throw LogicError("MeshRenderer::SetSceneTarget: call it outside any scene and prepass");

        m_SceneColor->SetSource(target);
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
        const bool transparent = IsTransparentSurface(*resolved);

        const std::array<glm::vec4, 3> modelRows = ToRows(transform);
        const std::array<glm::vec4, 3> previousRows = ToRows(previousTransform.value_or(transform));

        if (m_Pass == MeshPass::DepthPrepass)
        {
            if (!transparent)
                SubmitPrepass(mesh, submeshes[submesh], *resolved, modelRows, previousRows);
            return;
        }

        if (m_Shading == MeshShading::Wireframe)
        {
            const DrawData wire{
                .ModelRows         = modelRows,
                .PreviousModelRows = previousRows,
                .Tint              = m_LinearizeColors ? SrgbToLinear(WireframeColor) : WireframeColor,
                .EntityId          = entityId,
                .Flags             = 0,
                ._Pad              = {}
            };
            Renderer::Submit(m_Wireframe, mesh, wire, DrawRange{ .Count = submeshes[submesh].Count,
                                                                 .First = submeshes[submesh].First });
            return;
        }

        const u32 surfaceMode = transparent ? 1u + static_cast<u32>(resolved->GetData().Transparency) : 0u;

        const DrawData data{
            .ModelRows         = modelRows,
            .PreviousModelRows = previousRows,
            .Tint              = m_LinearizeColors ? SrgbToLinear(tint) : tint,
            .EntityId          = entityId,
            .Flags             = (receiveShadows ? 1u : 0u) | (surfaceMode << 1)
                               | (m_Shading == MeshShading::Flat ? UnlitFlag : 0u),
            ._Pad              = {}
        };

        if (transparent)
        {
            const glm::vec3 localCenter = (mesh->GetBoundsMin() + mesh->GetBoundsMax()) * 0.5f;
            const glm::vec3 offset = glm::vec3(transform * glm::vec4(localCenter, 1.0f)) - m_CameraPosition;

            m_TransparentDraws.push_back(TransparentDraw{
                .Geometry        = mesh,
                .Part            = submeshes[submesh],
                .Material        = resolved,
                .Data            = data,
                .DistanceSquared = glm::dot(offset, offset)
            });
            return;
        }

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
            material->SetTexture("_EnvironmentSpecular", m_Environment->GetSpecular());
        if (std::ranges::contains(textures, "_BrdfLut"))
            material->SetTexture("_BrdfLut", m_Environment->GetBrdfLut());
        if (std::ranges::contains(textures, "_ShadowMap"))
            material->SetTexture("_ShadowMap", m_ShadowPass->GetShadowMap());
        if (std::ranges::contains(textures, "_LocalShadowAtlas"))
            material->SetTexture("_LocalShadowAtlas", m_ShadowPass->GetLocalAtlas());
        if (std::ranges::contains(textures, "_AmbientOcclusion"))
            material->SetTexture("_AmbientOcclusion", m_AoActive ? m_AoResult : m_WhiteTexture);

        constexpr std::array<const char*, SceneColorPyramid::LevelCount> sceneColorNames{
            "_SceneColor", "_SceneColorHalf", "_SceneColorQuarter"
        };
        for (usize i = 0; i < sceneColorNames.size(); ++i)
        {
            if (!std::ranges::contains(textures, sceneColorNames[i])) continue;

            const Ref<Texture2D>& level = m_SceneColor->GetLevel(i);
            material->SetTexture(sceneColorNames[i], level ? level : m_BlackTexture);
        }

        return material;
    }

    void MeshRenderer::EvictUnusedMaterials()
    {
        std::erase_if(m_Materials, [](const auto& entry)
        {
            return entry.second.Asset.expired() || entry.second.Program.expired();
        });
        m_ShadowPass->EvictUnused();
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
