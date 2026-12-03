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

#include <glm/glm.hpp>
#include <magic_enum/magic_enum.hpp>

#include <array>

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

        void BeginScene(const Camera& camera, const SceneLighting& lighting = {});
        void EndScene();

        void DrawMesh(const Ref<Mesh>& mesh, const glm::mat4& transform,
                      const glm::vec4& color = glm::vec4(1.0f), u32 entityId = 0);

        [[nodiscard]] const Ref<Mesh>& GetPrimitive(PrimitiveShape shape);

    private:
        struct DrawData
        {
            glm::mat4 Model;
            glm::vec4 Color;
            u32 EntityId;
            u32 _Pad[3];
        };
        static_assert(sizeof(DrawData) == 96);

        MeshRendererSpec m_Spec;
        Ref<Pipeline> m_Pipeline;
        Ref<Material> m_Material;
        std::array<Ref<Mesh>, magic_enum::enum_count<PrimitiveShape>()> m_Primitives;

        bool m_InScene = false;
        bool m_LinearizeColors = false;
    };
}
