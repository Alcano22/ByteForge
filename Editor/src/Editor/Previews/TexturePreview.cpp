#include "Editor/Previews/TexturePreview.h"
#include "Editor/EditorWidgets.h"

#include <Engine/ImGui/ImGuiWidgets.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <utility>

namespace ByteForge
{
    namespace
    {
        constexpr f32 MaxZoom = 64.0f;
        constexpr f32 ZoomStep = 1.2f;
        constexpr std::array<const char*, 4> ChannelLabels{ "R", "G", "B", "A" };

        std::string FormatBytes(const u64 bytes)
        {
            constexpr f64 Megabyte = 1024.0 * 1024.0;
            if (static_cast<f64>(bytes) >= Megabyte)
                return std::format("{:.1f} MB", static_cast<f64>(bytes) / Megabyte);
            return std::format("{:.1f} KB", static_cast<f64>(bytes) / 1024.0);
        }

        u64 TextureBytes(const Texture2D& texture, const u32 bytesPerPixel)
        {
            u64 total = 0;
            const u32 mips = std::max(texture.GetMipLevels(), 1u);
            for (u32 mip = 0; mip < mips; ++mip)
            {
                const u64 width = std::max(texture.GetWidth() >> mip, 1u);
                const u64 height = std::max(texture.GetHeight() >> mip, 1u);
                total += width * height * bytesPerPixel;
            }
            return total;
        }
    }

    void TexturePreview::Draw(const UUID key, TexturePreviewSource source)
    {
        if (key != m_Key)
        {
            m_Key = key;
            m_Fitted = true;
            m_Mip = 0;
            m_Channels = { true, true, true, true };
        }

        m_Source = std::move(source);
        m_DrawnFrame = ImGui::GetFrameCount();
        if (!m_Source.Texture) return;

        m_Mip = std::min(m_Mip, std::max(m_Source.Texture->GetMipLevels(), 1u) - 1);

        DrawToolbar();

        const ImVec2 available = ImGui::GetContentRegionAvail();
        const ImVec2 size{ available.x, available.y - ImGui::GetTextLineHeightWithSpacing() };
        if (size.x < 1.0f || size.y < 1.0f) return;

        const ImVec2 min = ImGui::GetCursorScreenPos();
        const ImVec2 max{ min.x + size.x, min.y + size.y };
        m_Size = { static_cast<u32>(size.x), static_cast<u32>(size.y) };

        if (m_Fitted)
        {
            m_Zoom = GetFitZoom();
            m_Center = glm::vec2(0.5f);
        }

        ImGui::InvisibleButton("##texture", size,
                               ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle);
        HandleInput(min, size);

        ImDrawList& drawList = *ImGui::GetWindowDrawList();
        if (m_Renderer && m_RenderedKey == m_Key && m_Renderer->GetTarget())
            UI::DrawImage(drawList, m_Renderer->GetTarget(), min, max);
        else
            drawList.AddRectFilled(min, max, ImGui::GetColorU32(ImGuiCol_FrameBg));

        DrawInfo();
    }

    void TexturePreview::OnUpdate()
    {
        if (m_DrawnFrame != ImGui::GetFrameCount())
        {
            m_Source = {};
            return;
        }
        if (!m_Source.Texture || m_Size.x == 0 || m_Size.y == 0) return;

        if (!m_Renderer)
            m_Renderer = MakeScope<TexturePreviewRenderer>();

        m_Renderer->Render(m_Source.Texture, m_Size, MakeView());
        m_RenderedKey = m_Key;
    }

    void TexturePreview::DrawToolbar()
    {
        for (usize i = 0; i < ChannelLabels.size(); ++i)
        {
            ImGui::PushID(static_cast<int>(i));

            const bool active = m_Channels[i];
            {
                const EditorUI::ScopedStyleColor color(ImGuiCol_Button,
                    ImGui::GetStyleColorVec4(active ? ImGuiCol_ButtonActive : ImGuiCol_FrameBg), true);
                if (ImGui::Button(ChannelLabels[i]))
                {
                    if (!active || std::ranges::count(m_Channels, true) > 1)
                        m_Channels[i] = !active;
                }
            }

            if (ImGui::IsItemClicked(ImGuiMouseButton_Right))
            {
                m_Channels = { false, false, false, false };
                m_Channels[i] = true;
            }
            ImGui::SetItemTooltip("Click to show or hide the channel, right-click to show it alone");

            ImGui::PopID();
            ImGui::SameLine(0.0f, 2.0f);
        }

        const u32 mips = std::max(m_Source.Texture->GetMipLevels(), 1u);
        if (mips > 1)
        {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(110.0f);
            auto mip = static_cast<int>(m_Mip);
            if (ImGui::SliderInt("##mip", &mip, 0, static_cast<int>(mips) - 1, "Mip %d"))
                m_Mip = static_cast<u32>(mip);
        }

        ImGui::SameLine();
        if (ImGui::Button("Fit"))
            m_Fitted = true;
        ImGui::SetItemTooltip("Or double-click the image");

        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("%.0f%%", m_Zoom * 100.0f);
    }

    void TexturePreview::DrawInfo() const
    {
        const Texture2D& texture = *m_Source.Texture;
        const std::string bytes = FormatBytes(TextureBytes(texture, m_Source.BytesPerPixel));
        ImGui::TextDisabled("%u x %u  |  %s  |  %u mips  |  %s", texture.GetWidth(), texture.GetHeight(),
                            m_Source.Format.c_str(), std::max(texture.GetMipLevels(), 1u), bytes.c_str());
    }

    void TexturePreview::HandleInput(const ImVec2& min, const ImVec2& size)
    {
        const ImGuiIO& io = ImGui::GetIO();
        const glm::vec2 region = GetRegionTexels();

        if (ImGui::IsItemActive() && (io.MouseDelta.x != 0.0f || io.MouseDelta.y != 0.0f))
        {
            m_Center -= glm::vec2(io.MouseDelta.x, io.MouseDelta.y) / (m_Zoom * region);
            m_Fitted = false;
        }

        if (ImGui::IsItemHovered())
        {
            if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
                m_Fitted = true;

            if (io.MouseWheel != 0.0f)
            {
                const glm::vec2 cursor(io.MousePos.x - min.x - size.x * 0.5f, io.MousePos.y - min.y - size.y * 0.5f);
                const glm::vec2 anchor = m_Center + cursor / (m_Zoom * region);

                m_Zoom = std::clamp(m_Zoom * std::pow(ZoomStep, io.MouseWheel), GetFitZoom() * 0.25f, MaxZoom);
                m_Center = anchor - cursor / (m_Zoom * region);
                m_Fitted = false;
            }
        }

        m_Center = glm::clamp(m_Center, glm::vec2(0.0f), glm::vec2(1.0f));
    }

    glm::vec2 TexturePreview::GetRegionTexels() const
    {
        if (!m_Source.Texture)
            return glm::vec2(1.0f);

        const glm::vec2 texture(static_cast<f32>(m_Source.Texture->GetWidth()),
                                static_cast<f32>(m_Source.Texture->GetHeight()));
        return glm::max(glm::abs(m_Source.UVMax - m_Source.UVMin) * texture, glm::vec2(1.0f));
    }

    f32 TexturePreview::GetFitZoom() const
    {
        if (m_Size.x == 0 || m_Size.y == 0)
            return 1.0f;

        const glm::vec2 region = GetRegionTexels();
        return std::min(static_cast<f32>(m_Size.x) / region.x, static_cast<f32>(m_Size.y) / region.y);
    }

    TexturePreviewView TexturePreview::MakeView() const
    {
        const glm::vec2 extent = glm::vec2(m_Size) / (m_Zoom * GetRegionTexels());
        const glm::vec2 first = m_Center - extent * 0.5f;
        const glm::vec2 last = m_Center + extent * 0.5f;
        const glm::vec2 span = m_Source.UVMax - m_Source.UVMin;

        const f32 mipScale = static_cast<f32>(1u << m_Mip);

        return {
            .ViewMin     = m_Source.UVMin + span * first,
            .ViewMax     = m_Source.UVMin + span * last,
            .RegionMin   = m_Source.UVMin,
            .RegionMax   = m_Source.UVMax,
            .Channels    = glm::bvec4(m_Channels[0], m_Channels[1], m_Channels[2], m_Channels[3]),
            .Lod         = std::max(static_cast<f32>(m_Mip), std::log2(1.0f / m_Zoom)),
            .ExactTexels = m_Zoom * mipScale >= 1.0f,
            .Mip         = m_Mip,
            .RawData     = m_Source.RawData
        };
    }
}
