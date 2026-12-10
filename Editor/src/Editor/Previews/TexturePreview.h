#pragma once

#include <Engine/Scene/UUID.h>
#include <Engine/Renderer/Texture2D.h>
#include <Engine/Renderer/TexturePreviewRenderer.h>

#include <glm/glm.hpp>
#include <imgui.h>

#include <array>
#include <string>

namespace ByteForge
{
    struct TexturePreviewSource
    {
        Ref<Texture2D> Texture;
        glm::vec2 UVMin{ 0.0f };
        glm::vec2 UVMax{ 1.0f };
        bool RawData = false;

        std::string Format;
        u32 BytesPerPixel = 4;
    };

    class TexturePreview
    {
    public:
        void Draw(UUID key, TexturePreviewSource source);

        void OnUpdate();

    private:
        void DrawToolbar();
        void DrawInfo() const;
        void HandleInput(const ImVec2& min, const ImVec2& size);

        [[nodiscard]] glm::vec2 GetRegionTexels() const;
        [[nodiscard]] f32 GetFitZoom() const;
        [[nodiscard]] TexturePreviewView MakeView() const;

    private:
        Scope<TexturePreviewRenderer> m_Renderer;
        TexturePreviewSource m_Source;
        UUID m_Key{ 0 };
        UUID m_RenderedKey{ 0 };
        i32 m_DrawnFrame = -1;

        glm::uvec2 m_Size{ 0 };
        f32 m_Zoom = 1.0f;
        glm::vec2 m_Center{ 0.5f };
        bool m_Fitted = true;

        std::array<bool, 4> m_Channels{ true, true, true, true };
        u32 m_Mip = 0;
    };
}
