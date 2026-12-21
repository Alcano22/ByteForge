#include "Editor/Panels/InspectorPanel.h"
#include "Editor/EditorContext.h"
#include "Editor/EditorClipboard.h"
#include "Editor/EditorWidgets.h"
#include "Editor/Overloaded.h"
#include "Editor/Inspectors/AssetInspector.h"
#include "Editor/Inspectors/ComponentInspectors.h"
#include "Editor/Inspectors/ComponentOrdering.h"
#include "Editor/Inspectors/LogEntryInspector.h"
#include "Editor/Inspectors/MultiEdit.h"
#include "Editor/Inspectors/ScriptInspector.h"

#include <Engine/Core/StringUtils.h>
#include <Engine/Scene/Components.h>
#include <Engine/Scene/ComponentRegistry.h>
#include <Engine/Scene/SceneSerializer.h>
#include <Engine/Assets/AssetRegistry.h>
#include <Engine/Assets/AssetMetadata.h>
#include <Engine/Assets/Prefab.h>
#include <Engine/Scripting/ScriptEngine.h>

#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_stdlib.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cstring>
#include <format>
#include <iterator>
#include <map>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <variant>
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

        constexpr std::string_view LooseScriptsMenu = "Scripts";

        struct ScriptMenu
        {
            std::map<std::string, ScriptMenu, std::less<>> Folders;
            std::vector<const ScriptClassInfo*> Items;
        };

        std::string_view MenuLeaf(const std::string_view path)
        {
            const usize slash = path.rfind('/');
            return slash == std::string_view::npos ? path : path.substr(slash + 1);
        }

        std::string_view MenuFolder(const std::string_view path)
        {
            const usize slash = path.rfind('/');
            return slash == std::string_view::npos ? std::string_view{} : path.substr(0, slash);
        }

        ScriptMenu BuildScriptMenu(const std::vector<ScriptClassInfo>& scripts)
        {
            ScriptMenu root;
            for (const ScriptClassInfo& info : scripts)
            {
                const std::string_view folder = MenuFolder(info.MenuPath);

                ScriptMenu* menu = &root;
                if (folder.empty())
                    menu = &root.Folders[std::string(LooseScriptsMenu)];

                for (const auto part : std::views::split(folder, '/'))
                {
                    if (part.empty()) continue;
                    menu = &menu->Folders[std::string(part.begin(), part.end())];
                }

                menu->Items.push_back(&info);
            }
            return root;
        }

        const ComponentInspector* FindInspector(const u32 typeId)
        {
            const std::span<const ComponentInspector> inspectors = GetComponentInspectors();
            const auto it = std::ranges::find(inspectors, typeId, &ComponentInspector::TypeId);
            return it != inspectors.end() ? &*it : nullptr;
        }

        void CopyComponentValues(const ComponentInspector& inspector, const Entity entity)
        {
            const ComponentDescriptor* descriptor = ComponentRegistry::FindByType(inspector.TypeId);
            if (descriptor == nullptr) return;

            nlohmann::json values = nlohmann::json::object();
            descriptor->Write(entity, values);
            EditorClipboard::SetComponent({ .Key = descriptor->Key, .Data = std::move(values) });
        }

        std::optional<nlohmann::json> PastableValues(const ComponentInspector& inspector)
        {
            const ComponentDescriptor* descriptor = ComponentRegistry::FindByType(inspector.TypeId);
            std::optional<EditorClipboard::ComponentValues> clip = EditorClipboard::GetComponent();
            if (descriptor == nullptr || !clip || clip->Key != descriptor->Key)
                return std::nullopt;

            return std::move(clip->Data);
        }

        void PasteComponentValues(const ComponentInspector& inspector, const nlohmann::json& values,
                                  const std::span<const Entity> entities)
        {
            const ComponentDescriptor* descriptor = ComponentRegistry::FindByType(inspector.TypeId);
            if (descriptor == nullptr) return;

            for (const Entity entity : entities)
                descriptor->Read(entity, values);
        }

        bool DrawPasteAsNew(const std::span<const Entity> entities)
        {
            const std::optional<EditorClipboard::ComponentValues> clip = EditorClipboard::GetComponent();
            if (!clip)
                return false;

            const ComponentDescriptor* descriptor = ComponentRegistry::Find(clip->Key);
            const ComponentInspector* inspector = descriptor != nullptr ? FindInspector(descriptor->TypeId) : nullptr;
            if (inspector == nullptr || !inspector->Removable)
                return false;

            std::vector<Entity> missing;
            std::ranges::copy_if(entities, std::back_inserter(missing),
                                 [inspector](const Entity entity) { return !inspector->Has(entity); });
            if (missing.empty())
                return false;

            const std::string label = std::format("{}  Paste {} as New", EditorIcons::Glyph(inspector->Icon),
                                                  inspector->Name);
            if (ImGui::MenuItem(label.c_str()))
                PasteComponentValues(*inspector, clip->Data, missing);

            return true;
        }

        void AddToAll(const ComponentInspector& inspector, const std::span<const Entity> entities)
        {
            for (const Entity entity : entities)
            {
                if (!inspector.Has(entity))
                    inspector.Add(entity);
            }
        }

        void AddScriptToAll(const std::span<const Entity> entities, const std::string& className)
        {
            for (const Entity entity : entities)
                EditorUI::AddScript(entity, className);
        }

        std::vector<const ComponentInspector*> AddableIn(const std::span<const Entity> entities,
                                                         const ComponentCategory category)
        {
            std::vector<const ComponentInspector*> inspectors;
            for (const ComponentInspector& inspector : GetComponentInspectors())
            {
                if (!inspector.Removable || inspector.Category != category) continue;

                const bool missingSomewhere = std::ranges::any_of(entities, [&inspector](const Entity entity)
                {
                    return !inspector.Has(entity);
                });
                if (missingSomewhere)
                    inspectors.push_back(&inspector);
            }

            std::ranges::sort(inspectors, [](const ComponentInspector* a, const ComponentInspector* b)
            {
                return std::strcmp(a->Name, b->Name) < 0;
            });
            return inspectors;
        }

        std::string ComponentLabel(const ComponentInspector& inspector)
        {
            return std::format("{}  {}", EditorIcons::Glyph(inspector.Icon), inspector.Name);
        }

        std::string ScriptLabel(const ScriptClassInfo& info)
        {
            return std::format("{}  {}", EditorIcons::Glyph(EditorIcon::FileScript), MenuLeaf(info.MenuPath));
        }

        void DrawScriptMenu(const std::span<const Entity> entities, const ScriptMenu& menu)
        {
            for (const auto& [name, folder] : menu.Folders)
            {
                if (!ImGui::BeginMenu(name.c_str())) continue;
                DrawScriptMenu(entities, folder);
                ImGui::EndMenu();
            }

            if (!menu.Folders.empty() && !menu.Items.empty())
                ImGui::Separator();

            for (const ScriptClassInfo* info : menu.Items)
            {
                ImGui::PushID(info->Name.c_str());
                if (ImGui::MenuItem(ScriptLabel(*info).c_str(), info->Backend.c_str()))
                    AddScriptToAll(entities, info->Name);
                ImGui::PopID();
            }
        }

        void DrawComponentMenus(const std::span<const Entity> entities)
        {
            bool anything = DrawPasteAsNew(entities);
            if (anything)
                ImGui::Separator();

            for (const ComponentCategory category : AddableCategories)
            {
                const std::vector<const ComponentInspector*> inspectors = AddableIn(entities, category);
                if (inspectors.empty()) continue;

                anything = true;
                if (!ImGui::BeginMenu(ComponentCategoryName(category))) continue;

                for (const ComponentInspector* inspector : inspectors)
                {
                    if (ImGui::MenuItem(ComponentLabel(*inspector).c_str()))
                        AddToAll(*inspector, entities);
                }
                ImGui::EndMenu();
            }

            const std::vector<ScriptClassInfo> scripts = ScriptEngine::Get().GetClasses();
            if (!scripts.empty())
            {
                anything = true;
                ImGui::Separator();

                ImGui::PushID("Scripts");
                DrawScriptMenu(entities, BuildScriptMenu(scripts));
                ImGui::PopID();
            }

            if (!anything)
                ImGui::TextDisabled("Nothing to add");
        }

        void DrawComponentMatches(const std::span<const Entity> entities,
                                  const std::string_view query, const bool submitted)
        {
            bool anyMatch = false;

            const auto pick = [&](const std::string& label, const std::string& hint)
            {
                const bool pickedByEnter = submitted && !anyMatch;
                anyMatch = true;

                const bool clicked = ImGui::Selectable(label.c_str());
                ImGui::SameLine();
                ImGui::TextDisabled("%s", hint.c_str());
                return clicked || pickedByEnter;
            };

            for (const ComponentCategory category : AddableCategories)
            {
                for (const ComponentInspector* inspector : AddableIn(entities, category))
                {
                    if (!ContainsIgnoreCase(inspector->Name, query)) continue;

                    if (pick(ComponentLabel(*inspector), ComponentCategoryName(category)))
                    {
                        AddToAll(*inspector, entities);
                        ImGui::CloseCurrentPopup();
                    }
                }
            }

            for (const ScriptClassInfo& info : ScriptEngine::Get().GetClasses())
            {
                if (!ContainsIgnoreCase(info.MenuPath, query)) continue;

                const std::string_view folder = MenuFolder(info.MenuPath);
                const std::string hint = folder.empty() ? info.Backend : std::format("{} ({})", folder, info.Backend);

                ImGui::PushID(info.Name.c_str());
                if (pick(ScriptLabel(info), hint))
                {
                    AddScriptToAll(entities, info.Name);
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
            [&](const EntitySelection& selection)
            {
                const std::vector<Entity> all = selection.Entities;
                const Entity entity = all.empty() ? Entity{} : all.back();
                if (!entity.IsValid())
                {
                    m_EditTracker.Flush(history);
                    ImGui::TextDisabled("Nothing selected");
                    return;
                }

                const std::span<const Entity> others = std::span(all).first(all.size() - 1);

                if (!GetContext().IsEditing())
                {
                    m_EditTracker.Cancel();
                    if (!others.empty())
                    {
                        ImGui::TextDisabled("%zu entities selected, multi-editing is not available in Play mode",
                                            all.size());
                    }
                    DrawEntity(entity);
                    return;
                }

                m_EditTracker.Begin(all, history);
                if (others.empty())
                    DrawEntity(entity);
                else
                    DrawEntities(entity, others);
                m_EditTracker.End(all, history);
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

    void InspectorPanel::DrawEntities(const Entity primary, const std::span<const Entity> others) const
    {
        DrawMultiHeader(primary, others);
        ImGui::Separator();

        const nlohmann::json before = SceneSerializer::SerializeEntity(primary);

        usize hidden = 0;
        for (const InspectorSection& section : GetOrderedSections(primary))
        {
            const ComponentInspector* inspector = section.Inspector;
            const bool shared = inspector != nullptr && std::ranges::all_of(others, inspector->Has);
            if (!shared)
            {
                ++hidden;
                continue;
            }

            DrawSection(section, primary, nlohmann::json(), others);
        }

        MultiEdit::PropagateChanges(before, SceneSerializer::SerializeEntity(primary), others);

        if (hidden > 0)
        {
            ImGui::Spacing();
            ImGui::TextDisabled("%zu component(s) and scripts not shared by all selected entities are hidden", hidden);
        }
    }

    void InspectorPanel::DrawSection(const InspectorSection& section, const Entity entity,
                                     const nlohmann::json& overrides, const std::span<const Entity> others) const
    {
        EditorContext& context = GetContext();
        const ComponentInspector* inspector = section.Inspector;
        const bool multi = !others.empty();

        ScriptEntry* script = nullptr;
        std::string title;
        std::string qualifier;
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

            if (multi && MultiEdit::HasMixedValues(inspector->TypeId, entity, others))
                qualifier = "mixed values";
        } else
        {
            script = FindScript(entity, section.Key.ScriptId);
            if (script == nullptr) return;

            title = EditorUI::GetScriptTitle(*script);
            id = std::format("script{}", section.Key.ScriptId);
            missing = EditorUI::IsScriptMissing(*script);

            if (!missing && !script->ClassName.empty())
            {
                ScriptTitle parts = ScriptEngine::Get().GetTitle(script->ClassName);
                title = std::move(parts.Name);
                qualifier = std::move(parts.Qualifier);
            }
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
        f32 labelWidth = 0.0f;
        const ImVec2 labelOrigin = ImGui::GetCursorScreenPos();
        {
            const EditorUI::ScopedStyleColor missingColor(ImGuiCol_Text, EditorUI::ErrorColor, missing);
            ImFont* titleFont = overridden ? context.Fonts.Get(EditorFont::SemiBold) : ImGui::GetFont();
            const ScopedFont font(titleFont);

            const std::string label = std::format("{}  {}", EditorIcons::Glyph(icon), title);
            open = ImGui::TreeNodeEx("##header", flags, "%s", label.c_str());
            labelWidth = ImGui::CalcTextSize(label.c_str()).x;
        }

        const ImVec2 headerMin = ImGui::GetItemRectMin();
        const ImVec2 headerMax = ImGui::GetItemRectMax();
        const f32 halfGap = ImGui::GetStyle().ItemSpacing.y * 0.5f;

        if (!qualifier.empty())
        {
            const ImGuiStyle& style = ImGui::GetStyle();

            const ImVec2 position(labelOrigin.x + ImGui::GetFontSize() + style.FramePadding.x * 3.0f + labelWidth +
                                  ImGui::CalcTextSize(" ").x,
                                  labelOrigin.y + style.FramePadding.y);

            const ImVec2 clipMax(headerMax.x - buttonSize - style.ItemInnerSpacing.x, headerMax.y);

            const std::string text = std::format("({})", qualifier);
            ImDrawList* drawList = ImGui::GetWindowDrawList();
            drawList->PushClipRect(headerMin, clipMax, true);
            drawList->AddText(position, ImGui::GetColorU32(ImGuiCol_TextDisabled), text.c_str());
            drawList->PopClipRect();
        }

        if (removable && !multi && ImGui::BeginDragDropSource())
        {
            ImGui::SetDragDropPayload(ComponentPayloadType, &section.Key, sizeof(ComponentOrderKey));
            ImGui::TextUnformatted(title.c_str());
            ImGui::EndDragDropSource();
        }

        bool showLineAfterSection = false;

        if (!multi && ImGui::BeginDragDropTarget())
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
                {
                    inspector->Reset(entity);
                    for (const Entity other : others)
                        inspector->Reset(other);
                } else
                {
                    script->Fields.clear();
                    script->Events.clear();
                }
            }

            if (ImGui::MenuItem("Remove Component", nullptr, false, removable))
                remove = true;

            if (inspector != nullptr)
            {
                ImGui::Separator();

                if (ImGui::MenuItem("Copy Component Values"))
                    CopyComponentValues(*inspector, entity);

                const std::optional<nlohmann::json> values = PastableValues(*inspector);
                if (ImGui::MenuItem("Paste Component Values", nullptr, false, values.has_value()))
                {
                    PasteComponentValues(*inspector, *values, std::span<const Entity>(&entity, 1));
                    PasteComponentValues(*inspector, *values, others);
                }
            }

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
            {
                inspector->Remove(entity);
                for (const Entity other : others)
                    inspector->Remove(other);
            } else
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

        DrawAddComponentPopup(std::span<const Entity>(&entity, 1));
    }

    void InspectorPanel::DrawMultiHeader(const Entity primary, const std::span<const Entity> others)
    {
        const bool primaryActive = primary.IsActiveSelf();
        const bool mixed = std::ranges::any_of(others, [primaryActive](const Entity other)
        {
            return other.IsActiveSelf() != primaryActive;
        });

        bool active = primaryActive && !mixed;
        ImGui::PushItemFlag(ImGuiItemFlags_MixedValue, mixed);
        if (ImGui::Checkbox("##Active", &active))
        {
            primary.SetActive(active);
            for (const Entity other : others)
                other.SetActive(active);
        }
        ImGui::PopItemFlag();
        ImGui::SetItemTooltip(mixed ? "Active on some of the selected entities" : "Active");
        ImGui::SameLine();

        const f32 rightEdge = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
        const f32 buttonWidth = EditorUI::ButtonWidth("Add Component");

        ImGui::AlignTextToFramePadding();
        ImGui::Text("%zu Entities", others.size() + 1);

        ImGui::SameLine(rightEdge - buttonWidth);
        if (ImGui::Button("Add Component"))
            ImGui::OpenPopup(AddComponentPopupId);

        std::vector<Entity> all(others.begin(), others.end());
        all.push_back(primary);
        DrawAddComponentPopup(all);
    }

    void InspectorPanel::DrawAddComponentPopup(const std::span<const Entity> entities)
    {
        if (!ImGui::BeginPopup(AddComponentPopupId)) return;

        static std::string s_Filter;
        if (ImGui::IsWindowAppearing())
            s_Filter.clear();

        const bool submitted = EditorUI::PopupSearchField("Search components...", s_Filter, 220.0f);
        ImGui::Separator();

        if (s_Filter.empty())
            DrawComponentMenus(entities);
        else
            DrawComponentMatches(entities, s_Filter, submitted);

        ImGui::EndPopup();
    }
}
