#pragma once

#include <Engine/Core/Core.h>

#include <glm/glm.hpp>

#include <span>

namespace ByteForge
{
    class EditorCamera2D;
    class EditorCamera3D;
    class Entity;
    class LineRenderer;
    class Scene;

    enum class ColliderVisibility : u8
    {
        All,
        Selected,
        Off
    };

    namespace SceneGizmos
    {
        struct GizmoView
        {
            glm::vec2 VisibleMin{ 0.0f };
            glm::vec2 VisibleMax{ 0.0f };
            f32 WorldUnitsPerPixel = 1.0f;
        };

        void DrawGrid(LineRenderer& lines, const EditorCamera2D& camera);
        void DrawGrid(LineRenderer& lines, const EditorCamera3D& camera);

        void DrawColliders2D(LineRenderer& lines, Scene& scene, const GizmoView& view,
                           std::span<const Entity> selected, ColliderVisibility visibility);

        void DrawColliders3D(LineRenderer& lines, Scene& scene, std::span<const Entity> selected,
                             ColliderVisibility visibility);

        void DrawSelection(LineRenderer& lines, Entity entity);

        void DrawLight3D(LineRenderer& lines, Entity entity);

        void DrawAudioSource(LineRenderer& lines, Entity entity, bool view3D);

        void DrawParticleEmitter(LineRenderer& lines, Entity entity, bool view3D);
    }
}
