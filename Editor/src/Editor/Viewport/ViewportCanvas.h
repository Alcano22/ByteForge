#pragma once

#include <Engine/Core/Core.h>
#include <Engine/Assets/AssetManager.h>
#include <Engine/Renderer/LineRenderer.h>
#include <Engine/Renderer/Renderer.h>
#include <Engine/Renderer/Renderer2D.h>
#include <Engine/Renderer/MeshRenderer.h>
#include <Engine/Renderer/UIRenderer.h>
#include <Engine/Renderer/RenderTarget.h>
#include <Engine/Renderer/TonemapRenderer.h>

#include <glm/glm.hpp>
#include <imgui.h>

#include <cstdint>
#include <optional>
#include <utility>

namespace ByteForge
{
    struct ViewportCanvasSpec
    {
        glm::vec4 ClearColor{ 0.01f, 0.01f, 0.01f, 1.0f };

        std::optional<f32> FixedAspect;

        bool EntityIds = false;

        bool UI = false;

        bool InputItem = false;
    };

    class ViewportCanvas
    {
    public:
        explicit ViewportCanvas(ViewportCanvasSpec spec = {});

        template<typename MeshFn, typename OverlayFn>
        void Render(const TonemapSettings& tonemap, MeshFn&& drawMeshes, OverlayFn&& drawOverlay)
        {
            EnsureTargetSize();

            const Ref<RenderTarget>& scene = m_Tonemap->GetSceneTarget();
            const glm::uvec2 sceneSize{ scene->GetWidth(), scene->GetHeight() };
            m_MeshRenderer->SetTemporalJitter(tonemap.AntiAliasing == AntiAliasingMode::TAA, sceneSize);
            m_MeshRenderer->SetSceneTarget(scene);

            if (m_MeshRenderer->BeginDepthPrepass(sceneSize))
            {
                drawMeshes(*m_MeshRenderer);
                m_MeshRenderer->EndDepthPrepass();
            }

            Renderer::BeginRenderTarget(scene);
            std::forward<MeshFn>(drawMeshes)(*m_MeshRenderer);
            Renderer::EndRenderTarget();

            m_Tonemap->SetLensDirt(AssetManager::GetLoadedTexture2D(tonemap.Bloom.LensDirt));
            m_Tonemap->Prepare(tonemap);

            Renderer::BeginRenderTarget(m_Target);
            m_Tonemap->Draw(tonemap);
            std::forward<OverlayFn>(drawOverlay)(*m_Renderer2D, *m_LineRenderer);
            Renderer::EndRenderTarget();
        }

        void SetMotionVectorDebug(const bool enabled) { m_Tonemap->SetMotionVectorDebug(enabled); }

        template<typename PrepareFn, typename MeshFn, typename OverlayFn>
        void Render(const TonemapSettings& tonemap, PrepareFn&& prepare, MeshFn&& drawMeshes, OverlayFn&& drawOverlay)
        {
            std::forward<PrepareFn>(prepare)(*m_MeshRenderer);
            Render(tonemap, std::forward<MeshFn>(drawMeshes), std::forward<OverlayFn>(drawOverlay));
        }

        void Draw();

        void SetClearColor(const glm::vec4& color) { m_Spec.ClearColor = color; }
        void SetFixedAspect(const std::optional<f32> aspect) { m_Spec.FixedAspect = aspect; }

        [[nodiscard]] u32 ReadEntityId(const glm::vec2& viewportPoint) const;

        [[nodiscard]] UIRenderer& GetUIRenderer() const
        {
            if (!m_UIRenderer)
                throw LogicError("ViewportCanvas::GetUIRenderer: the canvas was created without ViewportCanvasSpec::UI");

            return *m_UIRenderer;
        }

        [[nodiscard]] MeshRenderer& GetMeshRenderer() const { return *m_MeshRenderer; }

        void DrawOverlay(const Ref<RenderTarget>& overlay) const;

        [[nodiscard]] bool IsHovered() const { return m_Hovered; }
        [[nodiscard]] bool IsActive() const { return m_Active; }
        [[nodiscard]] glm::vec2 GetSize() const { return glm::vec2(m_Size); }
        [[nodiscard]] ImVec2 GetScreenMin() const { return m_ScreenMin; }

        [[nodiscard]] glm::vec2 ToViewport(const ImVec2& screenPoint) const
        {
            return { screenPoint.x - m_ScreenMin.x, screenPoint.y - m_ScreenMin.y };
        }

    private:
        void EnsureTargetSize();

    private:
        ViewportCanvasSpec m_Spec;
        Scope<Renderer2D> m_Renderer2D;
        Scope<MeshRenderer> m_MeshRenderer;
        Scope<TonemapRenderer> m_Tonemap;
        Scope<UIRenderer> m_UIRenderer;
        Scope<LineRenderer> m_LineRenderer;
        Ref<RenderTarget> m_Target;

        glm::vec4 m_TargetClearColor{ 0.0f };
        glm::uvec2 m_Size{ 1280, 720 };
        ImVec2 m_ScreenMin{};
        bool m_Hovered = false;
        bool m_Active = false;
    };
}
