#pragma once

#include "Editor/Viewport/ViewportCanvas.h"

#include <Engine/Scene/UUID.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Renderer/MeshPrimitives.h>
#include <Engine/Renderer/PerspectiveCamera.h>

#include <glm/glm.hpp>

#include <functional>
#include <string>

namespace ByteForge
{
    class MeshPreview
    {
    public:
        void DrawModel(UUID model);
        void DrawMesh(UUID mesh);
        void DrawMaterial(UUID material);
        void DrawPrefab(UUID prefab);

        void OnUpdate();

    private:
        using Builder = std::function<Result<void>(Scene& scene)>;

        struct Stats
        {
            usize Meshes = 0;
            usize Submeshes = 0;
            u64 Vertices = 0;
            u64 Triangles = 0;
            usize Materials = 0;
            glm::vec3 Size{ 0.0f };
        };

        void Draw(UUID key, u64 build, u64 content, bool showStats, const Builder& builder);
        void Rebuild(const Builder& builder);
        void ResetView();
        void HandleInput();
        void UpdateCamera();
        void DrawStats() const;

        [[nodiscard]] static Stats Measure(Scene& scene, glm::vec3& center, f32& radius);
        static void AddStudioLight(Scene& scene);

    private:
        struct RenderState
        {
            UUID Key{ 0 };
            u64 Content = 0;
            glm::vec2 Size{ 0.0f };
            f32 Yaw = 0.0f;
            f32 Pitch = 0.0f;
            f32 Zoom = 1.0f;

            bool operator==(const RenderState&) const = default;
        };

        static constexpr f32 FieldOfView = 0.6981317f; // 40 degrees

        Scope<ViewportCanvas> m_Canvas;
        Scope<Scene> m_Scene;
        PerspectiveCamera m_Camera{ FieldOfView, 1.0f, 0.1f, 100.0f };

        UUID m_Key{ 0 };
        u64 m_Build = 0;
        u64 m_Content = 0;
        UUID m_RenderedKey{ 0 };
        std::string m_Error;
        Stats m_Stats;
        i32 m_DrawnFrame = -1;

        glm::vec3 m_Target{ 0.0f };
        f32 m_Radius = 1.0f;
        f32 m_Yaw = 0.0f;
        f32 m_Pitch = 0.0f;
        f32 m_Zoom = 1.0f;
        glm::vec2 m_Size{ 0.0f };

        RenderState m_Rendered;
        u32 m_SettleFrames = 0;
        u32 m_IdleFrames = 0;

        PrimitiveShape m_MaterialShape = PrimitiveShape::Sphere;
    };
}
