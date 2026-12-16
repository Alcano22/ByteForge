#pragma once

#include "Engine/Core/Core.h"

#include <entt/entt.hpp>
#include <glm/glm.hpp>

#include <limits>
#include <unordered_map>

namespace ByteForge
{
    class Scene;
    class Camera;
    class Mesh;
    class MeshRenderer;
    class Renderer2D;
    class ParticleRenderer;
    struct MeshRendererComponent;

    class BYTEFORGE_API SceneRenderer
    {
    public:
        SceneRenderer();
        ~SceneRenderer();

        void PrepareRendering(const Scene& scene, MeshRenderer& meshes, const Camera& camera);
        void RenderMeshes(const Scene& scene, MeshRenderer& meshes, const Camera& camera, bool drawSkybox = false);
        void RenderSprites(const Scene& scene, Renderer2D& sprites, const Camera& camera);

        [[nodiscard]] static Ref<Mesh> ResolveMesh(const MeshRendererComponent& component, MeshRenderer& meshes);

    private:
        void BeginMotionFrame(const Scene& scene, u64 frame);
        [[nodiscard]] const glm::mat4& TrackMeshMotion(entt::entity handle, const glm::mat4& current, u64 frame);

    private:
        struct MeshMotion
        {
            glm::mat4 Current{ 1.0f };
            glm::mat4 Previous{ 1.0f };
            u64 Frame = 0;
        };

        std::unordered_map<entt::entity, MeshMotion> m_MeshMotion;
        u64 m_MeshMotionFrame = std::numeric_limits<u64>::max();
        const Scene* m_MotionScene = nullptr;
        Scope<ParticleRenderer> m_ParticleRenderer;
    };
}
