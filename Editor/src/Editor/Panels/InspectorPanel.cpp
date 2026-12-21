#include "Editor/Panels/InspectorPanel.h"
#include "Editor/EditorContext.h"
#include "Editor/EditorWidgets.h"
#include "Editor/Overloaded.h"
#include "Editor/Inspectors/AssetInspector.h"
#include "Editor/Inspectors/ComponentInspectors.h"
#include "Editor/Inspectors/ComponentOrdering.h"
#include "Editor/Inspectors/LogEntryInspector.h"
#include "Editor/Inspectors/ScriptInspector.h"

#include <Engine/Core/StringUtils.h>
#include <Engine/Scene/Components.h>
#include <Engine/Scene/ComponentRegistry.h>
#include <Engine/Assets/AssetRegistry.h>
#include <Engine/Assets/AssetMetadata.h>
#include <Engine/Assets/Prefab.h>
#include <Engine/Scripting/ScriptEngine.h>

#include <imgui.h>
#include <imgui_stdlib.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cstring>
#include <string_view>
#include <variant>
#include <format>
#include <string>
#include <vector>

namespace ByteForge
{
    namespace
    {
        constexpr const char* AddComponentPopupId = "##AddComponent";

        constexpr const char* OpenLabel = "Open";

        constexpr const char* ComponentPayloadType = "ByteForge.Component";

        ScriptEntry* FindScript(const Entity entity, const u64 scriptId)
        {
            auto* component = entity.TryGetComponent<ScriptComponent>();
            return component != nullptr ? component->Find(UUID(scriptId)) : nullptr;
        }

        constexpr std::array AddableCategories{
            ComponentCategory::Rendering, ComponentCategory::Lighting, ComponentCategory::Physics2D,
            ComponentCategory::Physics3D, ComponentCategory::Audio,    ComponentCategory::Animation,
            ComponentCategory::Effects,   ComponentCategory::UI
        };

        std::vector<const ComponentInspector*> AddableIn(const Entity entity, const ComponentCategory category)
        {
            std::vector<const ComponentInspector*> inspectors;
            for (const ComponentInspector& inspector : GetComponentInspectors())
            {
                if (inspector.Removable && inspector.Category == category && !inspector.Has(entity))
                    inspectors.push_back(&inspector);
            }

            std::ranges::sort(inspectors, [](const ComponentInspector* a, const ComponentInspector* b)
            {
                return std::strcmp(a->Name, b->Name) < 0;
            });
            return inspectors;
        }

        std::vector<ScriptClassInfo> SortedScripts()
        {
            std::vector<ScriptClassInfo> scripts = ScriptEngine::Get().GetClasses();
            std::ranges::sort(scripts, {}, &ScriptClassInfo::DisplayName);
            return scripts;
        }

        std::string ComponentLabel(const ComponentInspector& inspector)
        {
            return std::format("{}  {}", EditorIcons::Glyph(inspector.Icon), inspector.Name);
        }

        std::string ScriptLabel(const ScriptClassInfo& info)
        {
            return std::format("{}  {}", EditorIcons::Glyph(EditorIcon::FileScript), info.DisplayName);
        }

        void DrawComponentMenus(const Entity entity)
        {
            bool anything = false;

            for (const ComponentCategory category : AddableCategories)
            {
                const std::vector<const ComponentInspector*> inspectors = AddableIn(entity, category);
                if (inspectors.empty()) continue;

                anything = true;
                if (!ImGui::BeginMenu(ComponentCategoryName(category))) continue;

                for (const ComponentInspector* inspector : inspectors)
                {
                    if (ImGui::MenuItem(ComponentLabel(*inspector).c_str()))
                        inspector->Add(entity);
                }
                ImGui::EndMenu();
            }

            const std::vector<ScriptClassInfo> scripts = SortedScripts();
            if (!scripts.empty())
            {
                anything = true;
                ImGui::Separator();

                if (ImGui::BeginMenu("Scripts"))
                {
                    for (const ScriptClassInfo& info : scripts)
                    {
                        ImGui::PushID(info.Name.c_str());
                        if (ImGui::MenuItem(ScriptLabel(info).c_str(), info.Backend.c_str()))
                            EditorUI::AddScript(entity, info.Name);
                        ImGui::PopID();
                    }
                    ImGui::EndMenu();
                }
            }

            if (!anything)
                ImGui::TextDisabled("Nothing to add");
        }

        void DrawComponentMatches(const Entity entity, const std::string_view query, const bool submitted)
        {
            bool anyMatch = false;

            const auto pick = [&](const std::string& label, const char* hint)
            {
                const bool pickedByEnter = submitted && !anyMatch;
                anyMatch = true;

                const bool clicked = ImGui::Selectable(label.c_str());
                ImGui::SameLine();
                ImGui::TextDisabled("%s", hint);
                return clicked || pickedByEnter;
            };

            for (const ComponentCategory category : AddableCategories)
            {
                for (const ComponentInspector* inspector : AddableIn(entity, category))
                {
                    if (!ContainsIgnoreCase(inspector->Name, query)) continue;

                    if (pick(ComponentLabel(*inspector), ComponentCategoryName(category)))
                    {
                        inspector->Add(entity);
                        ImGui::CloseCurrentPopup();
                    }
                }
            }

            for (const ScriptClassInfo& info : SortedScripts())
            {
                if (!ContainsIgnoreCase(info.DisplayName, query)) continue;

                ImGui::PushID(info.Name.c_str());
                if (pick(ScriptLabel(info), info.Backend.c_str()))
                {
                    EditorUI::AddScript(entity, info.Name);
                    ImGui::CloseCurrentPopup();
                }
                ImGui::PopID();
            }

            if (!anyMatch)
                ImGui::TextDisabled("No components match");
        }
    }

    void InspectorPanel::OnUpdate(Timestep) { m_Preview.OnUpdate(); }

    void InspectorPanel::OnImGuiRender()
    {
        if (!m_Open)
        {
            m_Preview.Close();
            return;
        }
        if (!ImGui::Begin(GetName().c_str(), &m_Open))
        {
            m_Preview.Close();
            ImGui::End();
            return;
        }

        CommandHistory& history = GetContext().History;

        std::visit(Overloaded{
            [&](std::monostate)
            {
                m_EditTracker.Flush(history);
                ImGui::TextDisabled("Nothing selected");
            },
            [&](const Entity entity)
            {
                if (!entity.IsValid())
                {
                    m_EditTracker.Flush(history);
                    ImGui::TextDisabled("Nothing selected");
                    return;
                }

                if (!GetContext().IsEditing())
                {
                    m_EditTracker.Cancel();
                    DrawEntity(entity);
                    return;
                }

                m_EditTracker.Begin(entity, history);
                DrawEntity(entity);
                m_EditTracker.End(entity, history);
            },
            [&](const AssetSelection& asset)
            {
                m_EditTracker.Flush(history);
                DrawAsset(asset.Handle);
            },
            [&](const LogSelection& log)
            {
                m_EditTracker.Flush(history);
                EditorUI::DrawLogEntryInspector(log.Entry);
            }
        }, GetContext().SelectionContext.Get());

        ImGui::End();
    }

    void InspectorPanel::DrawEntity(const Entity entity) const
    {
        const nlohmann::json overrides = Prefab::GetOverrides(entity);

        DrawHeader(entity);
        DrawPrefabBar(entity, overrides);
        ImGui::Separator();

        for (const InspectorSection& section : GetOrderedSections(entity))
            DrawSection(section, entity, overrides);

        EditorUI::DrawScriptDropZone(entity);
    }

    void InspectorPanel::DrawSection(const InspectorSection& section, const Entity entity,
                                     const nlohmann::json& overrides) const
    {
        EditorContext& context = GetContext();
        const ComponentInspector* inspector = section.Inspector;

        ScriptEntry* script = nullptr;
        std::string title;
        std::string id;
        EditorIcon icon = EditorIcon::FileScript;
        bool removable = true;
        bool missing = false;

        if (inspector != nullptr)
        {
            title = inspector->Name;
            id = inspector->Name;
            icon = inspector->Icon;
            removable = inspector->Removable;
        } else
        {
            script = FindScript(entity, section.Key.ScriptId);
            if (script == nullptr) return;

            title = EditorUI::GetScriptTitle(*script);
            id = std::format("script{}", section.Key.ScriptId);
            missing = EditorUI::IsScriptMissing(*script);
        }

        const bool isInstance = !overrides.is_null();
        const std::string overridePath = inspector != nullptr ? Prefab::ComponentOverridePath(section.Key.TypeId)
                                                              : Prefab::ScriptOverridePath(section.Key.ScriptId);
        const bool overridden = isInstance && Prefab::IsOverridden(overrides, overridePath);

        constexpr ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_DefaultOpen
                                           | ImGuiTreeNodeFlags_Framed
                                           | ImGuiTreeNodeFlags_SpanAvailWidth
                                           | ImGuiTreeNodeFlags_FramePadding
                                           | ImGuiTreeNodeFlags_AllowOverlap;

        ImGui::PushID(id.c_str());

        const f32 buttonSize = ImGui::GetFrameHeight();
        const f32 headerEnd = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;

        bool open = false;
        {
            const EditorUI::ScopedStyleColor missingColor(ImGuiCol_Text, EditorUI::ErrorColor, missing);
            ImFont* titleFont = overridden ? context.Fonts.Get(EditorFont::SemiBold) : ImGui::GetFont();
            const ScopedFont font(titleFont);
            open = ImGui::TreeNodeEx("##header", flags, "%s  %s", EditorIcons::Glyph(icon), title.c_str());
        }

        const ImVec2 headerMin = ImGui::GetItemRectMin();
        const ImVec2 headerMax = ImGui::GetItemRectMax();
        const f32 halfGap = ImGui::GetStyle().ItemSpacing.y * 0.5f;

        if (removable && ImGui::BeginDragDropSource())
        {
            ImGui::SetDragDropPayload(ComponentPayloadType, &section.Key, sizeof(ComponentOrderKey));
            ImGui::TextUnformatted(title.c_str());
            ImGui::EndDragDropSource();
        }

        bool showLineAfterSection = false;

        if (ImGui::BeginDragDropTarget())
        {
            constexpr ImGuiDragDropFlags dropFlags = ImGuiDragDropFlags_AcceptBeforeDelivery
                                                   | ImGuiDragDropFlags_AcceptNoDrawDefaultRect;

            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(ComponentPayloadType, dropFlags);
                payload != nullptr && payload->DataSize == sizeof(ComponentOrderKey))
            {
                ComponentOrderKey moved;
                std::memcpy(&moved, payload->Data, sizeof(ComponentOrderKey));

                const bool after = ImGui::GetMousePos().y > (headerMin.y + headerMax.y) * 0.5f;

                if (CanMoveSection(entity, moved, section.Key, after))
                {
                    if (payload->IsDelivery())
                        MoveSection(entity, moved, section.Key, after);
                    else if (after)
                        showLineAfterSection = true;
                    else
                        EditorUI::DrawInsertionLine(headerMin.y - halfGap, headerMin.x, headerMax.x);
                }
            }
            ImGui::EndDragDropTarget();
        }

        ImGui::OpenPopupOnItemClick("##options", ImGuiPopupFlags_MouseButtonRight);

        ImGui::SameLine(headerEnd - buttonSize);
        if (ImGui::Button("...", ImVec2(buttonSize, buttonSize)))
            ImGui::OpenPopup("##options");

        bool remove = false;
        if (ImGui::BeginPopup("##options"))
        {
            if (ImGui::MenuItem("Reset"))
            {
                if (inspector != nullptr)
                    inspector->Reset(entity);
                else
                {
                    script->Fields.clear();
                    script->Events.clear();
                }
            }

            if (ImGui::MenuItem("Remove Component", nullptr, false, removable))
                remove = true;

            if (isInstance)
            {
                ImGui::Separator();

                const bool canChange = overridden && context.IsEditing();
                if (ImGui::MenuItem("Apply to Prefab", nullptr, false, canChange))
                    context.ApplyPrefabOverrides(entity, PrefabOverrideScope::Path, overridePath);
                if (ImGui::MenuItem("Revert to Prefab", nullptr, false, canChange))
                    context.RevertPrefabOverrides(entity, PrefabOverrideScope::Path, overridePath);
            }

            ImGui::EndPopup();
        }

        if (open)
        {
            if (!remove)
            {
                if (inspector != nullptr)
                    inspector->Draw(entity, context);
                else
                    EditorUI::DrawScriptEntryInspector(entity, *script, context.SelectionContext);
            }
            ImGui::TreePop();
        }

        if (overridden)
        {
            constexpr f32 BarWidth = 3.0f;
            const f32 sectionEnd = std::max(headerMax.y, ImGui::GetCursorScreenPos().y - ImGui::GetStyle().ItemSpacing.y);

            ImGui::GetWindowDrawList()->AddRectFilled(
                ImVec2(headerMin.x, headerMin.y), ImVec2(headerMin.x + BarWidth, sectionEnd),
                ImGui::GetColorU32(EditorColors::Get(EditorColor::PrefabInstance)));
        }

        if (showLineAfterSection)
            EditorUI::DrawInsertionLine(ImGui::GetCursorScreenPos().y - halfGap, headerMin.x, headerMax.x);

        ImGui::PopID();

        if (remove)
        {
            if (inspector != nullptr)
                inspector->Remove(entity);
            else
                EditorUI::RemoveScript(entity, UUID(section.Key.ScriptId));
        }
    }

    void InspectorPanel::DrawPrefabBar(const Entity entity, const nlohmann::json& overrides) const
    {
        const auto* link = entity.TryGetComponent<PrefabInstanceComponent>();
        if (link == nullptr) return;

        EditorContext& context = GetContext();

        const UUID prefab = link->Prefab;
        const Entity root = Prefab::GetInstanceRoot(entity);

        AssetMetadata metadata;
        const bool exists = Prefab::Exists(prefab) && AssetRegistry::TryGetMetadata(prefab, metadata);

        constexpr const char* SelectRootLabel = "Select Root";
        constexpr const char* SelectAssetLabel = "Select Asset";
        constexpr const char* UnpackLabel = "Unpack";
        constexpr const char* OverridesLabel = "Overrides";
        constexpr const char* OverridesPopupId = "##PrefabOverrides";

        const bool showSelectRoot = root.IsValid() && root != entity;
        const bool showOverrides = exists && root.IsValid();
        const f32 spacing = ImGui::GetStyle().ItemSpacing.x;

        f32 buttonsWidth = EditorUI::ButtonWidth(UnpackLabel);
        if (exists)
            buttonsWidth += EditorUI::ButtonWidth(OpenLabel) + EditorUI::ButtonWidth(SelectAssetLabel) + spacing * 2.0f;
        if (showSelectRoot)
            buttonsWidth += EditorUI::ButtonWidth(SelectRootLabel) + spacing;
        if (showOverrides)
            buttonsWidth += EditorUI::ButtonWidth(OverridesLabel) + spacing;

        const f32 rowEnd = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;

        ImGui::AlignTextToFramePadding();
        if (exists)
        {
            const EditorUI::ScopedStyleColor color(ImGuiCol_Text, EditorColors::Get(EditorColor::PrefabInstance));
            ImGui::Text("%s  %s", EditorIcons::Glyph(EditorIcons::ForFile(metadata.Path)),
                        ToUtf8(metadata.Path.stem()).c_str());
        } else
            EditorUI::ErrorText("Missing prefab");

        if (!root.IsValid() && exists)
        {
            ImGui::SameLine();
            ImGui::TextDisabled("(detached from its instance)");
        }

        ImGui::SameLine(std::max(rowEnd - buttonsWidth, ImGui::GetCursorPosX()));

        if (showSelectRoot)
        {
            if (ImGui::Button(SelectRootLabel))
                context.SelectionContext.Select(root);
            ImGui::SameLine();
        }

        if (showOverrides)
        {
            if (ImGui::Button(OverridesLabel))
                ImGui::OpenPopup(OverridesPopupId);
            ImGui::SetItemTooltip("Apply this instance's changes to the prefab, or revert them");

            if (ImGui::BeginPopup(OverridesPopupId))
            {
                const bool editing = context.IsEditing();
                const bool entityOverridden = overrides.is_object() && !overrides.empty();

                ImGui::TextDisabled("Whole instance");
                if (ImGui::MenuItem("Apply All to Prefab", nullptr, false, editing))
                    context.ApplyPrefabOverrides(entity, PrefabOverrideScope::Instance);
                if (ImGui::MenuItem("Revert All", nullptr, false, editing))
                    context.RevertPrefabOverrides(entity, PrefabOverrideScope::Instance);

                ImGui::Separator();

                ImGui::TextDisabled("This entity");
                if (ImGui::MenuItem("Apply Entity to Prefab", nullptr, false, editing && entityOverridden))
                    context.ApplyPrefabOverrides(entity, PrefabOverrideScope::Entity);
                if (ImGui::MenuItem("Revert Entity", nullptr, false, editing && entityOverridden))
                    context.RevertPrefabOverrides(entity, PrefabOverrideScope::Entity);

                if (root == entity)
                {
                    ImGui::Separator();
                    ImGui::TextDisabled("The root keeps its transform and name");
                }

                ImGui::EndPopup();
            }
            ImGui::SameLine();
        }

        if (exists)
        {
            if (ImGui::Button(SelectAssetLabel))
                context.SelectionContext.SelectAsset(prefab);
            ImGui::SameLine();

            if (ImGui::Button(OpenLabel))
                context.Dialogs.RequestOpenPrefab(prefab);
            ImGui::SetItemTooltip("Edit the prefab; its instances in this scene are updated when you go back");
            ImGui::SameLine();
        }

        if (ImGui::Button(UnpackLabel))
            context.UnpackPrefab(entity);
        ImGui::SetItemTooltip("Turn the instance back into ordinary entities");
    }

    void InspectorPanel::DrawAsset(const UUID handle)
    {
        EditorContext& context = GetContext();

        AssetMetadata metadata;
        if (!AssetRegistry::TryGetMetadata(handle, metadata) || !AssetPreviewArea::Supports(metadata))
        {
            EditorUI::DrawAssetInspector(handle, context);
            return;
        }

        constexpr f32 SplitterHeight = 6.0f;
        constexpr f32 MinPreviewHeight = 100.0f;
        constexpr f32 MinSettingsHeight = 60.0f;

        const f32 spacing = ImGui::GetStyle().ItemSpacing.y;
        const f32 available = ImGui::GetContentRegionAvail().y;
        const f32 maxPreview = std::max(MinPreviewHeight, available - MinSettingsHeight - SplitterHeight - spacing * 2.0f);
        m_PreviewHeight = std::clamp(m_PreviewHeight, MinPreviewHeight, maxPreview);

        const f32 settingsHeight = std::max(available - m_PreviewHeight - SplitterHeight - spacing * 2.0f, 1.0f);
        if (ImGui::BeginChild("##AssetSettings", ImVec2(0.0f, settingsHeight)))
            EditorUI::DrawAssetInspector(handle, context);
        ImGui::EndChild();

        const ImVec2 splitterMin = ImGui::GetCursorScreenPos();
        const f32 width = ImGui::GetContentRegionAvail().x;
        ImGui::InvisibleButton("##PreviewSplitter", ImVec2(width, SplitterHeight));

        const bool dragging = ImGui::IsItemActive();
        const bool hovered = ImGui::IsItemHovered();
        if (dragging || hovered)
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
        if (dragging)
            m_PreviewHeight -= ImGui::GetIO().MouseDelta.y;

        const f32 lineY = splitterMin.y + SplitterHeight * 0.5f;
        const ImGuiCol lineColor = dragging ? ImGuiCol_SeparatorActive : hovered ? ImGuiCol_SeparatorHovered
                                                                                 : ImGuiCol_Separator;
        ImGui::GetWindowDrawList()->AddLine(ImVec2(splitterMin.x, lineY), ImVec2(splitterMin.x + width, lineY),
                                            ImGui::GetColorU32(lineColor), dragging ? 2.0f : 1.0f);

        constexpr ImGuiWindowFlags previewFlags = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
        if (ImGui::BeginChild("##AssetPreview", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None, previewFlags))
            m_Preview.Draw(metadata);
        ImGui::EndChild();
    }

    void InspectorPanel::DrawHeader(const Entity entity)
    {
        bool active = entity.IsActiveSelf();
        if (ImGui::Checkbox("##Active", &active))
            entity.SetActive(active);
        ImGui::SetItemTooltip(entity.IsActiveSelf() && !entity.IsActiveInHierarchy()
                              ? "Active, but a parent is inactive"
                              : "Active");
        ImGui::SameLine();

        auto& tag = entity.GetComponent<TagComponent>();

        const f32 buttonWidth = EditorUI::ButtonWidth("Add Component");

        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - buttonWidth - ImGui::GetStyle().ItemSpacing.x);
        ImGui::InputText("##Tag", &tag.Tag);

        ImGui::SameLine();
        if (ImGui::Button("Add Component"))
            ImGui::OpenPopup(AddComponentPopupId);

        DrawAddComponentPopup(entity);
    }

    void InspectorPanel::DrawAddComponentPopup(const Entity entity)
    {
        if (!ImGui::BeginPopup(AddComponentPopupId)) return;

        static std::string s_Filter;
        if (ImGui::IsWindowAppearing())
            s_Filter.clear();

        const bool submitted = EditorUI::PopupSearchField("Search components...", s_Filter, 220.0f);
        ImGui::Separator();

        if (s_Filter.empty())
            DrawComponentMenus(entity);
        else
            DrawComponentMatches(entity, s_Filter, submitted);

        ImGui::EndPopup();
    }
}
