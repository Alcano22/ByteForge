#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Core/NonCopyable.h"
#include "Engine/Renderer/Camera.h"
#include "Engine/Renderer/ImageFormat.h"
#include "Engine/Renderer/Material.h"
#include "Engine/Renderer/Mesh.h"
#include "Engine/Renderer/MeshPrimitives.h"
#include "Engine/Renderer/Pipeline.h"
#include "Engine/Renderer/SceneLighting.h"
#include "Engine/Renderer/Light3D.h"

#include <glm/glm.hpp>
#include <magic_enum/magic_enum.hpp>

#include <array>
#include <span>

namespace ByteForge
{
    struct MeshRendererSpec
    {
        ImageFormat ColorFormat    = ImageFormat::Swapchain;
        ImageFormat DepthFormat    = ImageFormat::None;
        ImageFormat EntityIdFormat = ImageFormat::None;
    };

    class BYTEFORGE_API MeshRenderer : NonCopyable
    {
    public:
        explicit MeshRenderer(const MeshRendererSpec& spec = {});

        void BeginScene(const Camera& camera, std::span<const Light3D> lights = {});
        void EndScene();

        void DrawMesh(const Ref<Mesh>& mesh, const glm::mat4& transform, const glm::vec4& color = glm::vec4(1.0f),
                      u32 entityId = 0, f32 shininess = 32.0f, f32 specular = 0.5f);

        [[nodiscard]] const Ref<Mesh>& GetPrimitive(PrimitiveShape shape);

    private:
        struct DrawData
        {
            glm::mat4 Model;
            glm::vec4 Color;
            u32 EntityId;
            f32 Shininess;
            f32 Specular;
            f32 _Pad;
        };
        static_assert(sizeof(DrawData) == 96);

        MeshRendererSpec m_Spec;
        Ref<Pipeline> m_Pipeline;
        Ref<Material> m_Material;
        std::array<Ref<Mesh>, magic_enum::enum_count<PrimitiveShape>()> m_Primitives;

        bool m_InScene = false;
        bool m_LinearizeColors = false;
        bool m_LightOverflowReported = false;
    };
}
