#include "Editor/Shell/CommandPalette.h"
#include "Editor/EditorActions.h"
#include "Editor/EditorContext.h"
#include "Editor/EditorState.h"
#include "Editor/FuzzyMatch.h"
#include "Editor/Panels/AssetsPanel.h"
#include "Editor/Panels/ScenePanel.h"

#include <Engine/Assets/AssetMetadata.h>
#include <Engine/Assets/AssetRegistry.h>
#include <Engine/Core/Utf8.h>
#include <Engine/Scene/Entity.h>
#include <Engine/Scene/Scene.h>

#include <imgui.h>
#include <imgui_stdlib.h>
#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cfloat>
#include <format>
#include <optional>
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

        constexpr char EntityPrefix = '@';
        constexpr char AssetPrefix  = '#';

        void DrawHighlighted(ImDrawList* drawList, ImVec2 position, const std::string_view text,
                             const usize prefixLength, const std::vector<usize>& highlights, const bool enabled)
        {
            const ImU32 normal = ImGui::GetColorU32(enabled ? ImGuiCol_Text : ImGuiCol_TextDisabled);
            const ImU32 dimmed = ImGui::GetColorU32(ImGuiCol_TextDisabled);
            const ImU32 accent = ImGui::GetColorU32(ImGuiCol_CheckMark);

            const auto colorAt = [&](const usize index)
            {
                if (std::ranges::binary_search(highlights, index))
                    return accent;
                return index < prefixLength ? dimmed : normal;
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

            m_Query.clear();
            m_HasEntries = false;
            UpdateMatches(context);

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
        if (ImGui::InputTextWithHint("##query", "Search commands   @ entities   # assets", &m_Query))
            UpdateMatches(context);

        HandleKeys(context);

        ImGui::Separator();
        DrawResults(context);

        ImGui::EndPopup();
    }

    CommandPalette::Entry CommandPalette::MakeCommand(std::string id, const std::string_view category,
                                                      const std::string_view label, std::string shortcut,
                                                      const bool enabled, const char* disabledReason,
                                                      std::function<void(EditorContext&)> run)
    {
        return Entry{
            .Id             = std::move(id),
            .Text           = std::format("{}: {}", category, label),
            .CategoryLength = category.size() + 2,
            .Hint           = std::move(shortcut),
            .Enabled        = enabled,
            .DisabledReason = disabledReason,
            .Remember       = true,
            .Run            = std::move(run)
        };
    }

    std::vector<CommandPalette::Entry> CommandPalette::CollectCommands(EditorContext& context)
    {
        std::vector<Entry> entries;

        for (const EditorAction* action : EditorActions::All())
        {
            if (action == &EditorActions::OpenCommandPalette) continue;

            entries.push_back(MakeCommand(std::format("action:{}", action->Name), action->Category,
                                          action->GetLabel(context), action->GetShortcutText(),
                                          action->IsAvailable(context), action->GetDisabledReason(context),
                                          [action](EditorContext& target) { action->TryExecute(target); }));
        }

        context.ForEachPanel([&entries](EditorPanel& panel)
        {
            const bool open = panel.IsOpen();
            EditorPanel* target = &panel;

            entries.push_back(MakeCommand(std::format("panel:{}", panel.GetName()), "View",
                                          std::format("{} {}", open ? "Hide" : "Show", panel.GetName()), {},
                                          true, nullptr,
                                          [target, open](EditorContext&)
                                          {
                                              target->SetOpen(!open);
                                              if (!open)
                                                  target->RequestFocus();
                                          }));
        });

        for (const LayoutPresetInfo& preset : LayoutPresets)
        {
            entries.push_back(MakeCommand(std::format("layout:{}", preset.Name), "Layout", preset.Name, {}, true,
                                          nullptr, [layout = preset.Preset](EditorContext& target)
                                          {
                                              target.Layouts.RequestPreset(layout);
                                          }));
        }

        for (const std::string& name : EditorLayouts::GetUserLayouts())
        {
            entries.push_back(MakeCommand(std::format("layout:user:{}", name), "Layout", name, {}, true, nullptr,
                                          [name](EditorContext& target) { target.Layouts.RequestUserLayout(name); }));
        }

        for (const Theme& theme : context.Themes.GetThemes())
        {
            const bool active = theme.Name == context.Themes.GetActiveName();
            entries.push_back(MakeCommand(std::format("theme:{}", theme.Name), "Theme",
                                          active ? std::format("{} (current)", theme.Name) : theme.Name, {},
                                          !active, active ? "This theme is already active" : nullptr,
                                          [name = theme.Name](EditorContext& target) { target.Themes.SetActive(name); }));
        }

        return entries;
    }

    std::vector<CommandPalette::Entry> CommandPalette::CollectEntities(const EditorContext& context)
    {
        std::vector<Entry> entries;
        if (context.ActiveScene == nullptr)
            return entries;

        for (const Entity root : context.ActiveScene->GetRootEntities())
            AddEntityTree(root, {}, entries);

        return entries;
    }

    void CommandPalette::AddEntityTree(const Entity entity, const std::string& parentPath, std::vector<Entry>& entries)
    {
        const std::string path = parentPath.empty() ? entity.GetTag() : std::format("{}/{}", parentPath, entity.GetTag());
        const UUID id = entity.GetUUID();

        entries.push_back(Entry{
            .Id             = std::format("entity:{}", static_cast<u64>(id)),
            .Text           = path,
            .CategoryLength = parentPath.empty() ? 0 : parentPath.size() + 1,
            .Hint           = entity.IsActiveInHierarchy() ? std::string() : std::string("inactive"),
            .Run            = [id](EditorContext& context)
            {
                if (context.ActiveScene == nullptr) return;

                const Entity target = context.ActiveScene->FindEntityByUUID(id);
                if (!target.IsValid()) return;

                context.SelectionContext.Select(target);
                context.Open<ScenePanel>().FocusSelection();
            }
        });

        for (const Entity child : entity.GetChildren())
            AddEntityTree(child, path, entries);
    }

    std::vector<CommandPalette::Entry> CommandPalette::CollectAssets(const EditorContext& context)
    {
        std::vector<Entry> entries;

        const bool canOpenScene = EditorActions::OpenScene.IsAvailable(context);
        const char* openSceneReason = EditorActions::OpenScene.GetDisabledReason(context);

        for (const AssetType type : magic_enum::enum_values<AssetType>())
        {
            if (type == AssetType::None) continue;

            for (const AssetMetadata& metadata : AssetRegistry::GetAssetsOfType(type))
            {
                std::string path = ToGenericUtf8(metadata.Path);
                if (metadata.IsSubAsset())
                    path = std::format("{}/{}", path, metadata.Name);

                const usize slash = path.rfind('/');
                const UUID handle = metadata.Handle;
                const bool isScene = type == AssetType::Scene;

                entries.push_back(Entry{
                    .Id             = std::format("asset:{}", static_cast<u64>(handle)),
                    .Text           = std::move(path),
                    .CategoryLength = slash == std::string::npos ? 0 : slash + 1,
                    .Hint           = AssetTypeToString(type),
                    .Enabled        = !isScene || canOpenScene,
                    .DisabledReason = isScene ? openSceneReason : nullptr,
                    .Run            = [handle, isScene](EditorContext& target)
                    {
                        if (isScene)
                        {
                            target.Dialogs.RequestOpen(handle);
                            return;
                        }

                        target.SelectionContext.SelectAsset(handle);
                        target.Open<AssetsPanel>().Reveal(handle);
                    }
                });
            }
        }

        std::ranges::sort(entries, {}, &Entry::Text);
        return entries;
    }

    CommandPalette::Mode CommandPalette::ModeOf(const std::string_view query)
    {
        if (query.starts_with(EntityPrefix))
            return Mode::Entities;
        if (query.starts_with(AssetPrefix))
            return Mode::Assets;
        return Mode::Commands;
    }

    std::string_view CommandPalette::GetPattern() const
    {
        const std::string_view query = m_Query;
        return m_Mode == Mode::Commands ? query : query.substr(1);
    }

    void CommandPalette::UpdateMatches(EditorContext& context)
    {
        if (const Mode mode = ModeOf(m_Query); mode != m_Mode || !m_HasEntries)
        {
            m_Mode = mode;
            m_HasEntries = true;

            switch (mode)
            {
                case Mode::Commands: m_Entries = CollectCommands(context); break;
                case Mode::Entities: m_Entries = CollectEntities(context); break;
                case Mode::Assets:   m_Entries = CollectAssets(context);   break;
            }
        }

        m_Matches.clear();
        m_RecentRows = 0;
        m_Highlighted = 0;
        m_ScrollToHighlight = true;

        const std::string_view pattern = GetPattern();
        const bool commands = m_Mode == Mode::Commands;

        const auto isRecent = [this, commands](const Entry& entry)
        {
            return commands && std::ranges::find(m_Recent, entry.Id) != m_Recent.end();
        };

        if (pattern.empty())
        {
            if (commands)
            {
                for (const std::string& id : m_Recent)
                {
                    const auto it = std::ranges::find(m_Entries, id, &Entry::Id);
                    if (it != m_Entries.end())
                        m_Matches.push_back({ .Index = static_cast<usize>(it - m_Entries.begin()) });
                }
                m_RecentRows = m_Matches.size();
            }

            for (usize i = 0; i < m_Entries.size(); ++i)
            {
                if (!isRecent(m_Entries[i]))
                    m_Matches.push_back({ .Index = i });
            }
            return;
        }

        for (usize i = 0; i < m_Entries.size(); ++i)
        {
            std::optional<FuzzyMatch> match = MatchFuzzy(pattern, m_Entries[i].Text);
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
            switch (m_Mode)
            {
                case Mode::Commands: ImGui::TextDisabled("No matching commands"); break;
                case Mode::Entities: ImGui::TextDisabled("No matching entities"); break;
                case Mode::Assets:   ImGui::TextDisabled("No matching assets");   break;
            }
            return;
        }

        const ImGuiStyle& style = ImGui::GetStyle();
        const f32 rowStride = ImGui::GetFrameHeight() + style.ItemSpacing.y;
        const auto visibleRows = static_cast<f32>(std::min(m_Matches.size(), MaxVisibleRows));

        std::optional<usize> clicked;

        if (ImGui::BeginChild("##results", ImVec2(0.0f, visibleRows * rowStride)))
        {
            ImDrawList* drawList = ImGui::GetWindowDrawList();
            const bool mouseMoved = ImGui::GetIO().MouseDelta.x != 0.0f || ImGui::GetIO().MouseDelta.y != 0.0f;

            ImGuiListClipper clipper;
            clipper.Begin(static_cast<i32>(m_Matches.size()), rowStride);
            if (m_ScrollToHighlight)
                clipper.IncludeItemByIndex(static_cast<i32>(m_Highlighted));

            while (clipper.Step())
            {
                for (i32 row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row)
                    DrawRow(static_cast<usize>(row), drawList, mouseMoved, clicked);
            }
        }
        ImGui::EndChild();

        if (clicked)
        {
            m_Highlighted = *clicked;
            Execute(*clicked, context);
        }
    }

    void CommandPalette::DrawRow(const usize row, ImDrawList* drawList, const bool mouseMoved,
                                 std::optional<usize>& clicked)
    {
        const ImGuiStyle& style = ImGui::GetStyle();
        const f32 rowHeight = ImGui::GetFrameHeight();

        const Match& match = m_Matches[row];
        const Entry& entry = m_Entries[match.Index];

        ImGui::PushID(static_cast<i32>(row));

        if (ImGui::Selectable("##row", row == m_Highlighted, ImGuiSelectableFlags_NoAutoClosePopups,
                              ImVec2(0.0f, rowHeight)))
            clicked = row;

        if (ImGui::IsItemHovered() && mouseMoved)
            m_Highlighted = row;
        if (!entry.Enabled && entry.DisabledReason != nullptr)
            ImGui::SetItemTooltip("%s", entry.DisabledReason);

        const ImVec2 min = ImGui::GetItemRectMin();
        const ImVec2 max = ImGui::GetItemRectMax();

        if (m_RecentRows > 0 && row == m_RecentRows)
        {
            const f32 y = min.y - style.ItemSpacing.y * 0.5f;
            drawList->AddLine(ImVec2(min.x, y), ImVec2(max.x, y), ImGui::GetColorU32(ImGuiCol_Separator));
        }

        const f32 textY = min.y + (rowHeight - ImGui::GetTextLineHeight()) * 0.5f;
        DrawHighlighted(drawList, ImVec2(min.x + style.FramePadding.x, textY), entry.Text,
                        entry.CategoryLength, match.Positions, entry.Enabled);

        if (!entry.Hint.empty())
        {
            const f32 hintWidth = ImGui::CalcTextSize(entry.Hint.c_str()).x;
            drawList->AddText(ImVec2(max.x - hintWidth - style.FramePadding.x, textY),
                              ImGui::GetColorU32(ImGuiCol_TextDisabled), entry.Hint.c_str());
        }

        if (row == m_Highlighted && m_ScrollToHighlight)
        {
            ImGui::SetScrollHereY();
            m_ScrollToHighlight = false;
        }

        ImGui::PopID();
    }

    void CommandPalette::Execute(const usize matchIndex, EditorContext& context)
    {
        if (matchIndex >= m_Matches.size()) return;

        const Entry& entry = m_Entries[m_Matches[matchIndex].Index];
        if (!entry.Enabled) return;

        ImGui::CloseCurrentPopup();
        if (entry.Remember)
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
