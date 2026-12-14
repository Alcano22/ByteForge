#pragma once

#include "Editor/Previews/PreviewScene.h"
#include "Editor/Viewport/ViewportCanvas.h"

#include <Engine/Assets/AssetMetadata.h>
#include <Engine/Scene/UUID.h>
#include <Engine/Scene/SceneRenderer.h>
#include <Engine/Renderer/MeshPrimitives.h>
#include <Engine/Renderer/PerspectiveCamera.h>

#include <glm/glm.hpp>

#include <string>

namespace ByteForge
{
    class MeshPreview
    {
    public:
        void Draw(const AssetMetadata& metadata);

        void OnUpdate();

    private:
        void Rebuild(const AssetMetadata& metadata);
        void ResetView();
        void HandleInput();
        void DrawStats() const;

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

        Scope<ViewportCanvas> m_Canvas;
        Scope<PreviewScene> m_Preview;
        SceneRenderer m_SceneRenderer;
        PerspectiveCamera m_Camera{ PreviewScene::FieldOfView, 1.0f, 0.1f, 100.0f };

        UUID m_Key{ 0 };
        u64 m_Build = 0;
        u64 m_Content = 0;
        UUID m_RenderedKey{ 0 };
        std::string m_Error;
        i32 m_DrawnFrame = -1;

        f32 m_Yaw = PreviewScene::DefaultYaw;
        f32 m_Pitch = PreviewScene::DefaultPitch;
        f32 m_Zoom = 1.0f;
        glm::vec2 m_Size{ 0.0f };

        RenderState m_Rendered;
        u32 m_SettleFrames = 0;
        u32 m_IdleFrames = 0;

        PrimitiveShape m_MaterialShape = PrimitiveShape::Sphere;
    };
}
