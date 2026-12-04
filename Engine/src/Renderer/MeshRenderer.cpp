#include "Engine/Renderer/MeshRenderer.h"
#include "Engine/Assets/AssetManager.h"
#include "Engine/Core/Log.h"
#include "Engine/Renderer/MeshVertex.h"
#include "Engine/Renderer/Renderer.h"
#include "Renderer/BuiltInShaders.h"
#include "Renderer/ColorSpace.h"
#include "Renderer/MaterialShaderCache.h"

#include <array>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <vector>

namespace ByteForge
{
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

    void MeshRenderer::BeginScene(const Camera& camera, const std::span<const Light3D> lights)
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

        Renderer::BeginScene(camera, SceneLighting{
            .Ambient           = prepared.Ambient,
            .DirectionalLights = prepared.Directional,
            .Lights3D          = prepared.Lights
        });
        m_InScene = true;
    }

    void MeshRenderer::EndScene()
    {
        if (!m_InScene)
            throw LogicError("MeshRenderer::EndScene: BeginScene has not been called");

        m_InScene = false;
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
