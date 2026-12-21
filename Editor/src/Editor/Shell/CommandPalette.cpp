#include "Editor/Shell/CommandPalette.h"
#include "Editor/EditorActions.h"
#include "Editor/EditorContext.h"
#include "Editor/EditorState.h"
#include "Editor/FuzzyMatch.h"

#include <imgui.h>
#include <imgui_stdlib.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cfloat>
#include <format>
#include <string_view>
#include <utility>

namespace ByteForge
{
    namespace
    {
        constexpr const char* PopupId = "##CommandPalette";

        constexpr f32 PaletteWidth     = 560.0f;
        constexpr f32 TopOffset        = 0.15f;
        constexpr usize MaxVisibleRows = 12;
        constexpr usize MaxRecent      = 8;
        constexpr i32 RecentBonus      = 3;

        constexpr const char* StateKey  = "commandPalette";
        constexpr const char* RecentKey = "recent";

        template<typename Run>
        auto MakeEntry(std::string id, const std::string_view category, const std::string_view label,
                       std::string shortcut, const bool enabled, const char* disabledReason, Run run)
        {
            return std::tuple{ std::move(id), std::format("{}: {}", category, label), category.size() + 2,
                               std::move(shortcut), enabled, disabledReason,
                               std::function<void(EditorContext&)>(std::move(run)) };
        }

        void DrawHighlighted(ImDrawList* drawList, ImVec2 position, const std::string_view text,
                             const usize categoryLength, const std::vector<usize>& highlights, const bool enabled)
        {
            const ImU32 normal = ImGui::GetColorU32(enabled ? ImGuiCol_Text : ImGuiCol_TextDisabled);
            const ImU32 dimmed = ImGui::GetColorU32(ImGuiCol_TextDisabled);
            const ImU32 accent = ImGui::GetColorU32(ImGuiCol_CheckMark);

            const auto colorAt = [&](const usize index)
            {
                if (std::ranges::binary_search(highlights, index))
                    return accent;
                return index < categoryLength ? dimmed : normal;
            };

            usize start = 0;
            while (start < text.size())
            {
                const ImU32 color = colorAt(start);
                usize end = start + 1;
                while (end < text.size() && colorAt(end) == color)
                    ++end;

                const char* begin = text.data() + start;
                const char* finish = text.data() + end;
                drawList->AddText(position, color, begin, finish);
                position.x += ImGui::CalcTextSize(begin, finish).x;
                start = end;
            }
        }
    }

    void CommandPalette::Draw(EditorContext& context)
    {
        if (std::exchange(m_OpenRequested, false))
        {
            if (!std::exchange(m_RecentLoaded, true))
                LoadRecent();

            m_Entries = CollectEntries(context);
            m_Query.clear();
            UpdateMatches();

            m_FocusInput = true;
            ImGui::OpenPopup(PopupId);
        }

        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + viewport->WorkSize.x * 0.5f,
                                       viewport->WorkPos.y + viewport->WorkSize.y * TopOffset),
                                ImGuiCond_Always, ImVec2(0.5f, 0.0f));
        ImGui::SetNextWindowSize(ImVec2(std::min(PaletteWidth, viewport->WorkSize.x * 0.9f), 0.0f));

        if (!ImGui::BeginPopup(PopupId, ImGuiWindowFlags_NoMove))
            return;

        if (std::exchange(m_FocusInput, false))
            ImGui::SetKeyboardFocusHere();

        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::InputTextWithHint("##query", "Search commands...", &m_Query))
            UpdateMatches();

        HandleKeys(context);

        ImGui::Separator();
        DrawResults(context);

        ImGui::EndPopup();
    }

    std::vector<CommandPalette::Entry> CommandPalette::CollectEntries(EditorContext& context)
    {
        std::vector<Entry> entries;

        const auto add = [&entries](auto&& tuple)
        {
            auto [id, text, categoryLength, shortcut, enabled, reason, run] = std::move(tuple);
            entries.push_back(Entry{
                .Id             = std::move(id),
                .Text           = std::move(text),
                .CategoryLength = categoryLength,
                .Shortcut       = std::move(shortcut),
                .Enabled        = enabled,
                .DisabledReason = reason,
                .Run            = std::move(run)
            });
        };

        for (const EditorAction* action : EditorActions::All())
        {
            if (action == &EditorActions::OpenCommandPalette) continue;

            add(MakeEntry(std::format("action:{}", action->Name), action->Category, action->GetLabel(context),
                          action->GetShortcutText(), action->IsAvailable(context), action->GetDisabledReason(context),
                          [action](EditorContext& target) { action->TryExecute(target); }));
        }

        context.ForEachPanel([&add](EditorPanel& panel)
        {
            const bool open = panel.IsOpen();
            EditorPanel* target = &panel;

            add(MakeEntry(std::format("panel:{}", panel.GetName()), "View",
                          std::format("{} {}", open ? "Hide" : "Show", panel.GetName()), {}, true, nullptr,
                          [target, open](EditorContext&)
                          {
                              target->SetOpen(!open);
                              if (!open)
                                  target->RequestFocus();
                          }));
        });

        for (const LayoutPresetInfo& preset : LayoutPresets)
        {
            add(MakeEntry(std::format("layout:{}", preset.Name), "Layout", preset.Name, {}, true, nullptr,
                          [layout = preset.Preset](EditorContext& target) { target.Layouts.RequestPreset(layout); }));
        }

        for (const std::string& name : EditorLayouts::GetUserLayouts())
        {
            add(MakeEntry(std::format("layout:user:{}", name), "Layout", name, {}, true, nullptr,
                          [name](EditorContext& target) { target.Layouts.RequestUserLayout(name); }));
        }

        for (const Theme& theme : context.Themes.GetThemes())
        {
            const bool active = theme.Name == context.Themes.GetActiveName();
            add(MakeEntry(std::format("theme:{}", theme.Name), "Theme",
                          active ? std::format("{} (current)", theme.Name) : theme.Name, {}, !active,
                          active ? "This theme is already active" : nullptr,
                          [name = theme.Name](EditorContext& target) { target.Themes.SetActive(name); }));
        }

        return entries;
    }

    void CommandPalette::UpdateMatches()
    {
        m_Matches.clear();
        m_RecentRows = 0;
        m_Highlighted = 0;
        m_ScrollToHighlight = true;

        const auto isRecent = [this](const Entry& entry)
        {
            return std::ranges::find(m_Recent, entry.Id) != m_Recent.end();
        };

        if (m_Query.empty())
        {
            for (const std::string& id : m_Recent)
            {
                const auto it = std::ranges::find(m_Entries, id, &Entry::Id);
                if (it != m_Entries.end())
                    m_Matches.push_back({ .Index = static_cast<usize>(it - m_Entries.begin()) });
            }
            m_RecentRows = m_Matches.size();

            for (usize i = 0; i < m_Entries.size(); ++i)
            {
                if (!isRecent(m_Entries[i]))
                    m_Matches.push_back({ .Index = i });
            }
            return;
        }

        for (usize i = 0; i < m_Entries.size(); ++i)
        {
            std::optional<FuzzyMatch> match = MatchFuzzy(m_Query, m_Entries[i].Text);
            if (!match) continue;

            const i32 score = match->Score + (isRecent(m_Entries[i]) ? RecentBonus : 0);
            m_Matches.push_back({ .Index = i, .Positions = std::move(match->Positions), .Score = score });
        }

        std::ranges::stable_sort(m_Matches, [this](const Match& a, const Match& b)
        {
            if (a.Score != b.Score)
                return a.Score > b.Score;
            return m_Entries[a.Index].Text.size() < m_Entries[b.Index].Text.size();
        });
    }

    void CommandPalette::HandleKeys(EditorContext& context)
    {
        constexpr ImGuiInputFlags flags = ImGuiInputFlags_RouteGlobal | ImGuiInputFlags_RouteOverActive;

        if (ImGui::Shortcut(ImGuiKey_Escape, flags))
        {
            ImGui::CloseCurrentPopup();
            return;
        }

        const usize count = m_Matches.size();
        if (count == 0) return;

        if (ImGui::Shortcut(ImGuiKey_DownArrow, flags | ImGuiInputFlags_Repeat))
        {
            m_Highlighted = (m_Highlighted + 1) % count;
            m_ScrollToHighlight = true;
        }

        if (ImGui::Shortcut(ImGuiKey_UpArrow, flags | ImGuiInputFlags_Repeat))
        {
            m_Highlighted = (m_Highlighted + count - 1) % count;
            m_ScrollToHighlight = true;
        }

        if (ImGui::Shortcut(ImGuiKey_Enter, flags) || ImGui::Shortcut(ImGuiKey_KeypadEnter, flags))
            Execute(m_Highlighted, context);
    }

    void CommandPalette::DrawResults(EditorContext& context)
    {
        if (m_Matches.empty())
        {
            ImGui::TextDisabled("No matching commands");
            return;
        }

        const ImGuiStyle& style = ImGui::GetStyle();
        const f32 rowHeight = ImGui::GetFrameHeight();
        const auto visibleRows = static_cast<f32>(std::min(m_Matches.size(), MaxVisibleRows));
        const f32 height = visibleRows * (rowHeight + style.ItemSpacing.y);

        std::optional<usize> clicked;

        if (ImGui::BeginChild("##results", ImVec2(0.0f, height)))
        {
            ImDrawList* drawList = ImGui::GetWindowDrawList();
            const bool mouseMoved = ImGui::GetIO().MouseDelta.x != 0.0f || ImGui::GetIO().MouseDelta.y != 0.0f;

            for (usize i = 0; i < m_Matches.size(); ++i)
            {
                const Match& match = m_Matches[i];
                const Entry& entry = m_Entries[match.Index];

                if (m_RecentRows > 0 && i == m_RecentRows)
                    ImGui::Separator();

                ImGui::PushID(static_cast<i32>(i));

                if (ImGui::Selectable("##row", i == m_Highlighted, ImGuiSelectableFlags_NoAutoClosePopups,
                                      ImVec2(0.0f, rowHeight)))
                    clicked = i;

                if (ImGui::IsItemHovered() && mouseMoved)
                    m_Highlighted = i;
                if (!entry.Enabled && entry.DisabledReason != nullptr)
                    ImGui::SetItemTooltip("%s", entry.DisabledReason);

                const ImVec2 min = ImGui::GetItemRectMin();
                const ImVec2 max = ImGui::GetItemRectMax();
                const f32 textY = min.y + (rowHeight - ImGui::GetTextLineHeight()) * 0.5f;

                DrawHighlighted(drawList, ImVec2(min.x + style.FramePadding.x, textY), entry.Text,
                                entry.CategoryLength, match.Positions, entry.Enabled);

                if (!entry.Shortcut.empty())
                {
                    const f32 shortcutWidth = ImGui::CalcTextSize(entry.Shortcut.c_str()).x;
                    drawList->AddText(ImVec2(max.x - shortcutWidth - style.FramePadding.x, textY),
                                      ImGui::GetColorU32(ImGuiCol_TextDisabled), entry.Shortcut.c_str());
                }

                if (i == m_Highlighted && m_ScrollToHighlight)
                {
                    ImGui::SetScrollHereY();
                    m_ScrollToHighlight = false;
                }

                ImGui::PopID();
            }
        }
        ImGui::EndChild();

        if (clicked)
        {
            m_Highlighted = *clicked;
            Execute(*clicked, context);
        }
    }

    void CommandPalette::Execute(const usize matchIndex, EditorContext& context)
    {
        if (matchIndex >= m_Matches.size()) return;

        const Entry& entry = m_Entries[m_Matches[matchIndex].Index];
        if (!entry.Enabled) return;

        ImGui::CloseCurrentPopup();
        RememberRecent(entry.Id);
        entry.Run(context);
    }

    void CommandPalette::LoadRecent()
    {
        const nlohmann::json state = EditorState::Read();

        const auto palette = state.find(StateKey);
        if (palette == state.end() || !palette->is_object()) return;

        const auto recent = palette->find(RecentKey);
        if (recent == palette->end() || !recent->is_array()) return;

        for (const nlohmann::json& id : *recent)
        {
            if (id.is_string() && m_Recent.size() < MaxRecent)
                m_Recent.push_back(id.get<std::string>());
        }
    }

    void CommandPalette::RememberRecent(const std::string& id)
    {
        std::erase(m_Recent, id);
        m_Recent.insert(m_Recent.begin(), id);
        if (m_Recent.size() > MaxRecent)
            m_Recent.resize(MaxRecent);

        EditorState::Update([recent = m_Recent](nlohmann::json& state)
        {
            state[StateKey][RecentKey] = recent;
        });
    }
}
