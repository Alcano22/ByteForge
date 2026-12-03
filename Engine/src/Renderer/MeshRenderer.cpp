#include "Engine/Renderer/MeshRenderer.h"
#include "Engine/Renderer/MeshVertex.h"
#include "Engine/Renderer/Renderer.h"
#include "Renderer/BuiltInShaders.h"
#include "Renderer/ColorSpace.h"
#include "Engine/Core/Log.h"

#include <stdexcept>
#include <string>
#include <vector>

namespace ByteForge
{
    MeshRenderer::MeshRenderer(const MeshRendererSpec& spec)
        : m_Spec(spec)
    {
        m_LinearizeColors = Renderer::StoresLinearColor(spec.ColorFormat);

        const bool hasDepth = spec.DepthFormat != ImageFormat::None;
        const bool writesEntityIds = spec.EntityIdFormat != ImageFormat::None;

        std::vector<ColorAttachment> attachments{ ColorAttachment{ .Format = spec.ColorFormat } };
        std::vector<std::string> defines;
        if (writesEntityIds)
        {
            attachments.push_back({ .Format = spec.EntityIdFormat });
            defines.emplace_back("ENTITY_ID");
        }

        m_Pipeline = Pipeline::Create({
            .Shader           = Shader::Load(GetBuiltInShaderPath("Mesh.hlsl"), std::move(defines)),
            .VertexLayout     = MeshVertex::GetLayout(),
            .Cull             = CullMode::Back,
            .Front            = FrontFace::CounterClockwise,
            .ColorAttachments = std::move(attachments),
            .DepthFormat      = spec.DepthFormat,
            .DepthTest        = hasDepth,
            .DepthWrite       = hasDepth
        });
        m_Material = Material::Create(m_Pipeline);
    }

    void MeshRenderer::BeginScene(const Camera& camera, const std::span<const Light3D> lights)
    {
        if (m_InScene)
            throw LogicError("MeshRenderer::BeginScene: the previous scene has not been ended with EndScene");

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

    void MeshRenderer::DrawMesh(const Ref<Mesh>& mesh, const glm::mat4& transform, const glm::vec4& color,
                                const u32 entityId, const f32 shininess, const f32 specular)
    {
        if (!m_InScene)
            throw LogicError("MeshRenderer: meshes can only be drawn between BeginScene and EndScene");

        if (!mesh)
            throw LogicError("MeshRenderer::DrawMesh: the mesh must not be null");

        const DrawData data{
            .Model     = transform,
            .Color     = m_LinearizeColors ? SrgbToLinear(color) : color,
            .EntityId  = entityId,
            .Shininess = shininess,
            .Specular  = specular,
            ._Pad      = 0.0f
        };

        Renderer::Submit(m_Material, mesh, data);
    }

    const Ref<Mesh>& MeshRenderer::GetPrimitive(const PrimitiveShape shape)
    {
        Ref<Mesh>& mesh = m_Primitives.at(static_cast<usize>(shape));
        if (!mesh)
            mesh = MeshPrimitives::Create(shape);

        return mesh;
    }
}
