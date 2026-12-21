#include "Editor/Shell/EditorShell.h"
#include "Editor/Shell/MainMenuBar.h"
#include "Editor/Shell/Toolbar.h"
#include "Editor/EditorActions.h"
#include "Editor/EditorContext.h"
#include "Editor/Theme/EditorColors.h"

#include <imgui.h>

namespace ByteForge
{
    namespace
    {
        constexpr f32 PlayModeBorderWidth = 3.0f;
        constexpr f32 PausedBorderAlpha   = 0.45f;

        void DrawPlayModeBorder(const EditorContext& context)
        {
            if (context.IsEditing()) return;

            ImVec4 color = EditorColors::Get(EditorColor::PlayMode);
            if (context.IsPaused())
                color.w *= PausedBorderAlpha;

            ImGuiViewport* viewport = ImGui::GetMainViewport();
            constexpr f32 inset = PlayModeBorderWidth * 0.5f;
            const ImVec2 min(viewport->Pos.x + inset, viewport->Pos.y + inset);
            const ImVec2 max(viewport->Pos.x + viewport->Size.x - inset, viewport->Pos.y + viewport->Size.y - inset);

            ImGui::GetForegroundDrawList(viewport)->AddRect(min, max, ImGui::GetColorU32(color),
                                                            0.0f, 0, PlayModeBorderWidth);
        }
    }

    void DrawEditorShell(EditorContext& context)
    {
        constexpr ImGuiWindowFlags hostFlags = ImGuiWindowFlags_MenuBar
                                             | ImGuiWindowFlags_NoDocking
                                             | ImGuiWindowFlags_NoTitleBar
                                             | ImGuiWindowFlags_NoCollapse
                                             | ImGuiWindowFlags_NoResize
                                             | ImGuiWindowFlags_NoMove
                                             | ImGuiWindowFlags_NoBringToFrontOnFocus
                                             | ImGuiWindowFlags_NoNavFocus;

        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(viewport->WorkPos);
        ImGui::SetNextWindowSize(viewport->WorkSize);
        ImGui::SetNextWindowViewport(viewport->ID);

        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));

        ImGui::Begin("DockSpaceHost", nullptr, hostFlags);
        ImGui::PopStyleVar(3);

        EditorActions::HandleShortcuts(context);

        DrawMainMenuBar(context);
        DrawToolbar(context);

        if (ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_DockingEnable)
        {
            const ImGuiID dockSpaceId = ImGui::GetID("EditorDockSpace");
            context.Layouts.ApplyPendingPreset(context, dockSpaceId, viewport->WorkSize);

            ImGui::DockSpace(dockSpaceId);
        }

        context.Popups.Draw();
        context.Palette.Draw(context);

        DrawPlayModeBorder(context);

        ImGui::End();
    }
}
