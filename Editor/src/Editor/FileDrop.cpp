#include "Editor/FileDrop.h"

#include <Engine/Core/Log.h>

namespace ByteForge
{
    namespace
    {
        ImVec2 ToImGui(const ImVec2 windowPosition)
        {
            const ImVec2 origin = ImGui::GetMainViewport()->Pos;
            return { origin.x + windowPosition.x, origin.y + windowPosition.y };
        }
    }

    void FileDrop::OnDragMoved(const ImVec2 windowPosition) { m_Hover = ToImGui(windowPosition); }

    void FileDrop::OnDropped(std::vector<fs::path> paths, const ImVec2 windowPosition)
    {
        m_Dropped = std::move(paths);
        m_DropPosition = ToImGui(windowPosition);
    }

    void FileDrop::OnDragEnded() { m_Hover.reset(); }

    std::optional<ImVec2> FileDrop::GetPointer() const
    {
        return HasDrop() ? m_DropPosition : m_Hover;
    }

    void FileDrop::EndFrame()
    {
        if (m_Dropped.empty()) return;

        APP_WARN("Drop files on the Assets panel to import them");
        m_Dropped.clear();
    }
}
