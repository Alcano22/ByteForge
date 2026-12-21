#pragma once

#include <Engine/Core/Core.h>

#include <imgui.h>

#include <filesystem>
#include <optional>
#include <utility>
#include <vector>

namespace ByteForge
{
    class FileDrop
    {
    public:
        void OnDragMoved(ImVec2 windowPosition);
        void OnDropped(std::vector<fs::path> paths, ImVec2 windowPosition);
        void OnDragEnded();

        [[nodiscard]] std::optional<ImVec2> GetPointer() const;

        [[nodiscard]] bool HasDrop() const { return !m_Dropped.empty(); }

        [[nodiscard]] std::vector<fs::path> Take() { return std::exchange(m_Dropped, {}); }

        void EndFrame();

    private:
        std::optional<ImVec2> m_Hover;
        std::vector<fs::path> m_Dropped;
        ImVec2 m_DropPosition{};
    };
}
