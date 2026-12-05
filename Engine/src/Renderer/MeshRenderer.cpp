#include "Engine/Renderer/MeshRenderer.h"
#include "Engine/Assets/AssetManager.h"
#include "Engine/Core/Log.h"
#include "Engine/Renderer/MeshVertex.h"
#include "Engine/Renderer/Renderer.h"
#include "Renderer/BuiltInShaders.h"
#include "Renderer/ColorSpace.h"
#include "Renderer/MaterialShaderCache.h"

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
    }

    MeshRenderer::MeshRenderer(const MeshRendererSpec& spec)
        : m_Spec(spec)
    {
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

        std::vector<ColorAttachment> skyboxAttachments{ { .Format = spec.ColorFormat } };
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
    }

    MeshRenderer::~MeshRenderer() = default;

    Ref<Pipeline> MeshRenderer::CreatePipeline(const Ref<Shader>& program,
                                               const BlendMode blend, const bool doubleSided) const
    {
        const bool hasDepth = m_Spec.DepthFormat != ImageFormat::None;

        std::vector<ColorAttachment> attachments{ { .Format = m_Spec.ColorFormat, .Blend = blend } };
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
        }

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

        if (!m_EnvironmentReady || environment != m_EnvironmentSettings || mapRevision != m_EnvironmentMapRevision)
        {
            m_EnvironmentSettings = environment;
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

        m_InverseViewProjection = glm::inverse(camera.GetViewProjection());

        Renderer::BeginScene(camera, SceneLighting{
            .Ambient           = glm::vec3(0.0f),
            .DirectionalLights = prepared.Directional,
            .Lights3D          = prepared.Lights,
            .Environment       = sceneEnvironment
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

    void MeshRenderer::DrawMesh(const Ref<Mesh>& mesh, const glm::mat4& transform, const Ref<MaterialAsset>& material,
                                const glm::vec4& tint, const u32 entityId)
    {
        if (!mesh)
            throw LogicError("MeshRenderer::DrawMesh: the mesh must not be null");

        for (usize i = 0; i < mesh->GetSubmeshes().size(); ++i)
            DrawSubmesh(mesh, i, transform, material, tint, entityId);
    }

    void MeshRenderer::DrawSubmesh(const Ref<Mesh>& mesh, usize submesh, const glm::mat4& transform,
                                   const Ref<MaterialAsset>& material, const glm::vec4& tint, const u32 entityId)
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

        const DrawData data{
            .Model    = transform,
            .Tint     = m_LinearizeColors ? SrgbToLinear(tint) : tint,
            .EntityId = entityId,
            ._Pad     = {}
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

        return material;
    }

    void MeshRenderer::EvictUnusedMaterials()
    {
        std::erase_if(m_Materials, [](const auto& entry)
        {
            return entry.second.Asset.expired() || entry.second.Program.expired();
        });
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
