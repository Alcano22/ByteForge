#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Core/NonCopyable.h"
#include "Engine/Assets/MaterialAsset.h"
#include "Engine/Renderer/Camera.h"
#include "Engine/Renderer/Material.h"
#include "Engine/Renderer/Mesh.h"
#include "Engine/Renderer/Pipeline.h"
#include "Engine/Renderer/RenderTarget.h"
#include "Engine/Renderer/Texture2D.h"

#include <glm/glm.hpp>

#include <array>
#include <memory>
#include <optional>
#include <unordered_map>

namespace ByteForge
{
    struct PrepassCamera
    {
        glm::mat4 View{ 1.0f };
        glm::mat4 Projection{ 1.0f };
        bool Perspective = true;
    };

    class DepthPrepass : NonCopyable
    {
    public:
        DepthPrepass();

        [[nodiscard]] bool EnsureTarget(glm::uvec2 size);

        void Begin();
        void End();

        void SetCamera(const Camera& camera, glm::vec2 jitter);

        void Submit(const Ref<Mesh>& mesh, const Submesh& part, const MaterialAsset& material,
                    const std::array<glm::vec4, 3>& modelRows, const std::array<glm::vec4, 3>& previousRows);

        [[nodiscard]] bool HasDrawn() const { return m_Camera && m_Draws > 0; }
        [[nodiscard]] const PrepassCamera& GetCamera() const { return *m_Camera; }
        [[nodiscard]] const Ref<RenderTarget>& GetTarget() const { return m_Target; }

        void EvictUnused();

    private:
        [[nodiscard]] Ref<Material> GetCutout(const Ref<Texture2D>& texture, bool doubleSided);

    private:
        struct CutoutEntry
        {
            std::weak_ptr<Texture2D> Texture;
            std::array<Ref<Material>, 2> Instances;
        };

        Ref<RenderTarget> m_Target;
        std::array<Ref<Material>, 2> m_Materials;
        std::array<Ref<Pipeline>, 2> m_CutoutPipelines;
        std::unordered_map<const Texture2D*, CutoutEntry> m_Cutouts;

        std::optional<PrepassCamera> m_Camera;
        u32 m_Draws = 0;
    };
}
