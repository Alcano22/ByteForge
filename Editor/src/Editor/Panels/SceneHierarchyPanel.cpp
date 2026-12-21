#include "Editor/Panels/SceneHierarchyPanel.h"
#include "Editor/EditorContext.h"
#include "Editor/EditorWidgets.h"
#include "Editor/AssetPayload.h"
#include "Editor/Inspectors/ComponentInspectors.h"

#include <Engine/Core/StringUtils.h>
#include <Engine/Scene/Components.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Assets/Prefab.h>

#include <imgui.h>
#include <imgui_stdlib.h>

#include <magic_enum/magic_enum.hpp>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <format>
#include <iterator>
#include <optional>
#include <string>

namespace ByteForge
{
    namespace
    {
        constexpr const char* CreatePopupId = "##CreateEntity";
        constexpr f32 MinDropZoneHeight = 24.0f;

        constexpr f32 InsertZoneFraction = 0.25f;

        constexpr f32 InactiveAlpha = 0.45f;

        void AddBox(const Entity entity, const Rigidbody2DComponent::BodyType type)
        {
            entity.AddComponent<SpriteRendererComponent>();
            entity.AddComponent<Rigidbody2DComponent>().Type = type;
            entity.AddComponent<BoxCollider2DComponent>();
        }

        void AddLight2D(const Entity entity, const Light2DType type)
        {
            entity.AddComponent<Light2DComponent>().Type = type;
        }

        void AddLight3D(const Entity entity, const Light3DType type)
        {
            auto& light = entity.AddComponent<Light3DComponent>();
            light.Type = type;

            auto& transform = entity.GetComponent<TransformComponent>();
            if (type == Light3DType::Directional)
            {
                transform.Rotation = glm::quat(glm::radians(glm::vec3(-50.0f, -30.0f, 0.0f)));
                light.CastShadows = true;
            } else if (type == Light3DType::Spot)
                transform.Rotation = glm::quat(glm::radians(glm::vec3(-90.0f, 0.0f, 0.0f)));
        }

        Entity FindUIParent(const EditorContext& context)
        {
            const Entity selected = context.SelectionContext.GetEntity();
            for (Entity entity = selected; entity.IsValid(); entity = entity.GetParent())
            {
                if (entity.HasComponent<CanvasComponent>())
                    return selected.HasComponent<RectTransformComponent>() ? selected : entity;
            }
            return {};
        }

        void AddButtonLabel(const Entity button)
        {
            const Entity label = button.GetScene().CreateEntity("Text");
            label.SetParent(button, false);

            auto& transform = label.AddComponent<RectTransformComponent>();
            transform.AnchorMin = glm::vec2(0.0f);
            transform.AnchorMax = glm::vec2(1.0f);
            transform.Pivot = glm::vec2(0.5f);
            transform.Position = glm::vec2(0.0f);
            transform.Size = glm::vec2(0.0f);

            auto& text = label.AddComponent<TextComponent>();
            text.Text = "Button";
            text.FontSize = 24.0f;
            text.Color = { 0.1f, 0.1f, 0.1f, 1.0f };
            text.Horizontal = HorizontalAlignment::Center;
            text.Vertical = VerticalAlignment::Middle;
        }

        void AddCanvas(const Entity entity)
        {
            entity.AddComponent<CanvasComponent>();
        }

        void CreateUIElement(EditorContext& context, const std::string& name, void (*setup)(Entity))
        {
            if (const Entity parent = FindUIParent(context); parent.IsValid())
            {
                context.CreateEntity(name, [parent, setup](const Entity entity)
                {
                    entity.SetParent(parent, false);
                    entity.AddComponent<RectTransformComponent>();
                    setup(entity);
                });
                return;
            }

            context.CreateEntity("Canvas", [name, setup](const Entity canvas)
            {
                AddCanvas(canvas);

                const Entity element = canvas.GetScene().CreateEntity(name);
                element.SetParent(canvas, false);
                element.AddComponent<RectTransformComponent>();
                setup(element);
            });
        }

        constexpr std::string_view TypeSearchPrefix = "t:";
        constexpr f32 SearchContextAlpha = 0.5f;

        std::string WithoutSpaces(const std::string_view text)
        {
            std::string compact;
            compact.reserve(text.size());
            for (const char c : text)
            {
                if (c != ' ')
                    compact += c;
            }
            return compact;
        }

        bool HasComponentNamed(const Entity entity, const std::string_view query)
        {
            const std::string compactQuery = WithoutSpaces(query);

            for (const ComponentInspector& inspector : GetComponentInspectors())
            {
                if (inspector.Has(entity) && ContainsIgnoreCase(WithoutSpaces(inspector.Name), compactQuery))
                    return true;
            }

            const auto* scripts = entity.TryGetComponent<ScriptComponent>();
            return scripts != nullptr && std::ranges::any_of(scripts->Scripts, [&](const ScriptEntry& script)
            {
                return ContainsIgnoreCase(script.ClassName, compactQuery);
            });
        }

        bool MatchesSearch(const Entity entity, const std::string_view search)
        {
            if (search.starts_with(TypeSearchPrefix))
            {
                const std::string_view type = search.substr(TypeSearchPrefix.size());
                return !type.empty() && HasComponentNamed(entity, type);
            }

            return ContainsIgnoreCase(entity.GetTag(), search);
        }

        enum class DropZone { Before, Into, After };

        struct DropTarget
        {
            Entity Parent;
            i32 Index = -1;
        };

        struct HierarchyDrop
        {
            Entity Dragged;
            std::optional<UUID> PrefabHandle;
            std::optional<UUID> ModelHandle;

            bool Delivered = false;
        };

        HierarchyDrop AcceptHierarchyDrop(const Scene& scene)
        {
            HierarchyDrop drop;

            if (!ImGui::BeginDragDropTarget())
                return drop;

            constexpr ImGuiDragDropFlags entityFlags = ImGuiDragDropFlags_AcceptBeforeDelivery
                                                     | ImGuiDragDropFlags_AcceptNoDrawDefaultRect;

            if (const ImGuiPayload* entityPayload = ImGui::AcceptDragDropPayload(EditorUI::EntityPayloadType,
                                                                                 entityFlags);
                entityPayload != nullptr && entityPayload->DataSize == sizeof(u64))
            {
                drop.Dragged = scene.FindEntityByUUID(UUID(*static_cast<const u64*>(entityPayload->Data)));
                drop.Delivered = entityPayload->IsDelivery();
            } else if (const ImGuiPayload* assetPayload = ImGui::AcceptDragDropPayload(AssetPayloadType))
            {
                const auto asset = ReadAssetPayload(assetPayload);
                if (asset && asset->Type == AssetType::Prefab)
                    drop.PrefabHandle = UUID(asset->Handle);
                else if (asset && asset->Type == AssetType::Model)
                    drop.ModelHandle = UUID(asset->Handle);
            }

            ImGui::EndDragDropTarget();
            return drop;
        }

        DropZone GetDropZone()
        {
            const ImVec2 min = ImGui::GetItemRectMin();
            const ImVec2 max = ImGui::GetItemRectMax();
            const f32 relative = (ImGui::GetMousePos().y - min.y) / std::max(max.y - min.y, 1.0f);

            if (relative < InsertZoneFraction)
                return DropZone::Before;
            if (relative > 1.0f - InsertZoneFraction)
                return DropZone::After;
            return DropZone::Into;
        }

        DropTarget ResolveDropTarget(const Scene& scene, const Entity hovered,
                                     const DropZone zone, const bool expanded)
        {
            switch (zone)
            {
                case DropZone::Before:
                    return { scene.GetParent(hovered), scene.GetSiblingIndex(hovered) };

                case DropZone::After:
                    if (expanded)
                        return { hovered, 0 };
                    return { scene.GetParent(hovered), scene.GetSiblingIndex(hovered) + 1 };

                case DropZone::Into:
                    break;
            }

            return { hovered, -1 };
        }

        std::vector<Entity> ResolveDragged(const Selection& selection, const Entity dragged)
        {
            if (selection.IsEntity(dragged))
                return selection.GetTopLevelEntities();
            return { dragged };
        }

        bool CanMoveTo(const Entity dragged, const Entity parent)
        {
            return !parent.IsValid() || (parent != dragged && !parent.IsDescendantOf(dragged));
        }

        bool CanMoveAllTo(const std::vector<Entity>& dragged, const Entity parent)
        {
            return std::ranges::all_of(dragged, [parent](const Entity entity) { return CanMoveTo(entity, parent); });
        }

        void DrawDropIndicator(const DropZone zone)
        {
            switch (zone)
            {
                case DropZone::Before:
                    EditorUI::DrawInsertionLine(ImGui::GetItemRectMin().y);
                    break;

                case DropZone::After:
                    EditorUI::DrawInsertionLine(ImGui::GetItemRectMax().y);
                    break;

                case DropZone::Into:
                    ImGui::GetWindowDrawList()->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
                                                        ImGui::GetColorU32(ImGuiCol_DragDropTarget),
                                                        0.0f, 0, 2.0f);
                    break;
            }
        }
    }

    void SceneHierarchyPanel::OnImGuiRender()
    {
        if (!m_Open) return;
        if (!ImGui::Begin(GetName().c_str(), &m_Open))
        {
            ImGui::End();
            return;
        }

        EditorContext& context = GetContext();
        if (context.ActiveScene == nullptr)
        {
            ImGui::TextDisabled("No active scene");
            ImGui::End();
            return;
        }

        DrawToolbar();
        ImGui::Separator();

        const std::vector<Entity> roots = context.ActiveScene->GetRootEntities();

        m_SearchMatches.clear();
        m_SearchVisible.clear();
        if (IsSearching())
        {
            for (const Entity root : roots)
                CollectSearchResults(root);
        }

        if (IsSearching())
            ImGui::PushID("##search");

        m_NextVisibleOrder.clear();
        for (const Entity root : roots)
            DrawEntityNode(root);
        m_VisibleOrder.swap(m_NextVisibleOrder);

        if (IsSearching())
        {
            ImGui::PopID();
            if (m_SearchMatches.empty())
                ImGui::TextDisabled("No entities match '%s'", m_Search.c_str());
        }

        DrawRootDropZone();

        constexpr ImGuiPopupFlags contextFlags = ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems;
        if (ImGui::BeginPopupContextWindow("##HierarchyContext", contextFlags))
        {
            if (ImGui::MenuItem("Paste", "Ctrl+V", false, EditorContext::CanPasteEntities()))
                context.PasteEntities();
            ImGui::Separator();

            DrawCreateMenu();
            ImGui::EndPopup();
        }

        if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsAnyItemHovered())
            context.SelectionContext.Clear();

        HandleShortcuts();

        ImGui::End();
    }

    void SceneHierarchyPanel::DrawToolbar()
    {
        if (ImGui::Button("+ Create"))
            ImGui::OpenPopup(CreatePopupId);
        if (ImGui::BeginPopup(CreatePopupId))
        {
            DrawCreateMenu();
            ImGui::EndPopup();
        }

        ImGui::SameLine();

        if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_F))
            ImGui::SetKeyboardFocusHere();

        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::InputTextWithHint("##search", "Search, or t:Camera for a component...", &m_Search,
                                 ImGuiInputTextFlags_EscapeClearsAll);
        ImGui::SetItemTooltip("Search by name (Ctrl+F)\nt:Name finds entities with that component or script");
    }

    bool SceneHierarchyPanel::CollectSearchResults(const Entity entity)
    {
        bool visible = MatchesSearch(entity, m_Search);
        if (visible)
            m_SearchMatches.insert(entity.GetUUID());

        for (const Entity child : entity.GetChildren())
        {
            if (CollectSearchResults(child))
                visible = true;
        }

        if (visible)
            m_SearchVisible.insert(entity.GetUUID());
        return visible;
    }

    void SceneHierarchyPanel::DrawEntityNode(const Entity entity)
    {
        if (IsSearching() && !m_SearchVisible.contains(entity.GetUUID())) return;

        EditorContext& context = GetContext();
        Selection& selection = context.SelectionContext;
        const Scene& scene = *context.ActiveScene;

        m_NextVisibleOrder.push_back(entity);

        EditorUI::PushID(entity.GetUUID());

        if (entity == m_RenameTarget)
        {
            DrawRenameField();
            ImGui::PopID();
            return;
        }

        std::vector<Entity> children = entity.GetChildren();
        if (IsSearching())
            std::erase_if(children, [this](const Entity child) { return !m_SearchVisible.contains(child.GetUUID()); });

        ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;
        if (children.empty())
            flags |= ImGuiTreeNodeFlags_Leaf;
        if (selection.IsEntity(entity))
            flags |= ImGuiTreeNodeFlags_Selected;

        if (IsSearching() && !children.empty())
            ImGui::SetNextItemOpen(true);

        const auto* link = entity.TryGetComponent<PrefabInstanceComponent>();
        const std::optional<UUID> prefab = link != nullptr ? std::optional(link->Prefab) : std::nullopt;
        const bool prefabExists = prefab && Prefab::Exists(*prefab);

        const std::string label = std::format("{}###entity", entity.GetTag());
        bool open = false;
        {
            ImVec4 textColor = ImGui::GetStyleColorVec4(ImGuiCol_Text);
            if (prefab)
                textColor = prefabExists ? EditorColors::Get(EditorColor::PrefabInstance) : EditorUI::ErrorColor;
            if (!entity.IsActiveInHierarchy())
                textColor.w *= InactiveAlpha;
            if (IsSearching() && !m_SearchMatches.contains(entity.GetUUID()))
                textColor.w *= SearchContextAlpha;

            const EditorUI::ScopedStyleColor color(ImGuiCol_Text, textColor);
            open = ImGui::TreeNodeEx(label.c_str(), flags);
        }

        if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen())
            m_PressedEntity = entity;

        if (ImGui::BeginDragDropSource())
        {
            m_PressedEntity = {};

            const auto uuid = static_cast<u64>(entity.GetUUID());
            ImGui::SetDragDropPayload(EditorUI::EntityPayloadType, &uuid, sizeof(uuid));

            const usize count = ResolveDragged(selection, entity).size();
            if (count > 1)
                ImGui::Text("%zu entities", count);
            else
                ImGui::TextUnformatted(entity.GetTag().c_str());

            ImGui::EndDragDropSource();
        }

        if (m_PressedEntity == entity && ImGui::IsMouseReleased(ImGuiMouseButton_Left))
        {
            if (ImGui::IsItemHovered())
                HandleClick(entity);

            m_PressedEntity = {};
        }

        const HierarchyDrop drop = AcceptHierarchyDrop(scene);
        if (drop.Dragged.IsValid())
        {
            const std::vector<Entity> dragged = ResolveDragged(selection, drop.Dragged);

            if (std::ranges::find(dragged, entity) == dragged.end())
            {
                const DropZone zone = GetDropZone();
                const DropTarget target = ResolveDropTarget(scene, entity, zone, open && !children.empty());

                if (CanMoveAllTo(dragged, target.Parent))
                {
                    if (drop.Delivered)
                        context.MoveEntities(dragged, target.Parent, target.Index);
                    else
                        DrawDropIndicator(zone);
                }
            }
        }

        if (drop.PrefabHandle)
            context.InstantiatePrefab(*drop.PrefabHandle, entity);

        if (drop.ModelHandle)
            context.InstantiateModel(*drop.ModelHandle, entity);

        if (ImGui::BeginPopupContextItem("##EntityContext"))
        {
            if (ImGui::IsWindowAppearing() && !selection.IsEntity(entity))
            {
                selection.Select(entity);
                m_RangeAnchor = entity;
            }

            const std::vector<Entity> targets = selection.GetTopLevelEntities();
            const bool multiple = selection.GetEntityCount() > 1;
            const bool canPaste = EditorContext::CanPasteEntities();

            std::vector<Entity> parented;
            std::ranges::copy_if(targets, std::back_inserter(parented), [](const Entity target)
            {
                return target.HasParent();
            });

            if (ImGui::MenuItem("Rename", "F2", false, !multiple))
                BeginRename(entity);
            if (ImGui::MenuItem("Duplicate", "Ctrl+D"))
                context.DuplicateEntities(targets);

            ImGui::Separator();

            if (ImGui::MenuItem("Copy", "Ctrl+C"))
                context.CopyEntities(targets);
            if (ImGui::MenuItem("Cut", "Ctrl+X"))
            {
                context.CopyEntities(targets);
                context.DestroyEntities(targets);
            }
            if (ImGui::MenuItem("Paste", "Ctrl+V", false, canPaste))
                context.PasteEntities(entity.GetParent());
            if (ImGui::MenuItem("Paste as Child", nullptr, false, canPaste))
                context.PasteEntities(entity);

            ImGui::Separator();

            if (ImGui::MenuItem("Create Empty Child"))
                context.CreateEntity("Entity", [entity](const Entity child) { child.SetParent(entity, false); });

            if (ImGui::MenuItem("Unparent", nullptr, false, !parented.empty()))
                context.MoveEntities(parented, {});

            if (prefab)
            {
                ImGui::Separator();

                if (ImGui::MenuItem("Select Prefab Asset", nullptr, false, prefabExists))
                    selection.SelectAsset(*prefab);
                if (ImGui::MenuItem("Unpack Prefab"))
                    context.UnpackPrefab(entity);
            }

            ImGui::Separator();

            if (ImGui::MenuItem("Delete", "Del"))
                context.DestroyEntities(targets);

            ImGui::EndPopup();
        }

        if (open)
        {
            for (const Entity child : children)
                DrawEntityNode(child);

            ImGui::TreePop();
        }

        ImGui::PopID();
    }

    void SceneHierarchyPanel::DrawRootDropZone() const
    {
        EditorContext& context = GetContext();

        ImGui::Dummy(ImVec2(ImGui::GetContentRegionAvail().x,
                            std::max(ImGui::GetContentRegionAvail().y, MinDropZoneHeight)));

        const HierarchyDrop drop = AcceptHierarchyDrop(*context.ActiveScene);
        if (drop.Dragged.IsValid())
        {
            if (drop.Delivered)
                context.MoveEntities(ResolveDragged(context.SelectionContext, drop.Dragged), {});
            else
                EditorUI::DrawInsertionLine(ImGui::GetItemRectMin().y);
        }

        if (drop.PrefabHandle)
            context.InstantiatePrefab(*drop.PrefabHandle);

        if (drop.ModelHandle)
            context.InstantiateModel(*drop.ModelHandle);
    }

    void SceneHierarchyPanel::DrawCreateMenu() const
    {
        EditorContext& context = GetContext();

        if (ImGui::MenuItem("Empty Entity"))
            context.CreateEntity("Entity");

        if (ImGui::MenuItem("Camera"))
            context.CreateEntity("Camera", [](const Entity entity) { entity.AddComponent<CameraComponent>(); });

        ImGui::Separator();

        if (ImGui::BeginMenu("2D Object"))
        {
            if (ImGui::MenuItem("Sprite"))
                context.CreateEntity("Sprite", [](const Entity entity) { entity.AddComponent<SpriteRendererComponent>(); });

            if (ImGui::MenuItem("Tilemap"))
                context.CreateEntity("Tilemap", [](const Entity entity) { entity.AddComponent<TilemapComponent>(); });

            if (ImGui::MenuItem("Tilemap with Collider"))
            {
                context.CreateEntity("Tilemap", [](const Entity entity)
                {
                    entity.AddComponent<TilemapComponent>();
                    entity.AddComponent<Rigidbody2DComponent>().Type = Rigidbody2DComponent::BodyType::Static;
                    entity.AddComponent<TilemapCollider2DComponent>();
                });
            }

            ImGui::SeparatorText("Physics");

            if (ImGui::MenuItem("Static Box"))
            {
                context.CreateEntity("Static Box", [](const Entity entity)
                {
                    AddBox(entity, Rigidbody2DComponent::BodyType::Static);
                });
            }

            if (ImGui::MenuItem("Dynamic Box"))
            {
                context.CreateEntity("Dynamic Box", [](const Entity entity)
                {
                    AddBox(entity, Rigidbody2DComponent::BodyType::Dynamic);
                });
            }

            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("3D Object"))
        {
            for (const PrimitiveShape shape : magic_enum::enum_values<PrimitiveShape>())
            {
                const std::string name(magic_enum::enum_name(shape));
                if (ImGui::MenuItem(name.c_str()))
                {
                    context.CreateEntity(name, [shape](const Entity entity)
                    {
                        entity.AddComponent<MeshRendererComponent>().Shape = shape;
                    });
                }
            }

            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Effects"))
        {
            if (ImGui::MenuItem("Particle Emitter"))
                context.CreateEntity("Particle Emitter", [](const Entity entity) { entity.AddComponent<ParticleEmitterComponent>(); });

            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Light"))
        {
            ImGui::SeparatorText("2D");
            if (ImGui::MenuItem("Global Light 2D"))
                context.CreateEntity("Global Light 2D", [](const Entity entity) { AddLight2D(entity, Light2DType::Global); });
            if (ImGui::MenuItem("Point Light 2D"))
                context.CreateEntity("Point Light 2D", [](const Entity entity) { AddLight2D(entity, Light2DType::Point); });
            if (ImGui::MenuItem("Spot Light 2D"))
                context.CreateEntity("Spot Light 2D", [](const Entity entity) { AddLight2D(entity, Light2DType::Spot); });

            ImGui::SeparatorText("3D");
            if (ImGui::MenuItem("Directional Light"))
                context.CreateEntity("Directional Light", [](const Entity entity) { AddLight3D(entity, Light3DType::Directional); });
            if (ImGui::MenuItem("Point Light"))
                context.CreateEntity("Point Light", [](const Entity entity) { AddLight3D(entity, Light3DType::Point); });
            if (ImGui::MenuItem("Spot Light"))
                context.CreateEntity("Spot Light", [](const Entity entity) { AddLight3D(entity, Light3DType::Spot); });

            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Audio"))
        {
            if (ImGui::MenuItem("Audio Source"))
                context.CreateEntity("Audio Source", [](const Entity entity) { entity.AddComponent<AudioSourceComponent>(); });
            if (ImGui::MenuItem("Audio Listener"))
                context.CreateEntity("Audio Listener", [](const Entity entity) { entity.AddComponent<AudioListenerComponent>(); });

            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("UI"))
        {
            if (ImGui::MenuItem("Canvas"))
                context.CreateEntity("Canvas", AddCanvas);

            if (ImGui::MenuItem("Image"))
                CreateUIElement(context, "Image", [](const Entity entity) { entity.AddComponent<ImageComponent>(); });

            if (ImGui::MenuItem("Text"))
            {
                CreateUIElement(context, "Text", [](const Entity entity)
                {
                    entity.GetComponent<RectTransformComponent>().Size = { 200.0f, 50.0f };
                    entity.AddComponent<TextComponent>();
                });
            }

            if (ImGui::MenuItem("Button"))
            {
                CreateUIElement(context, "Button", [](const Entity entity)
                {
                    entity.GetComponent<RectTransformComponent>().Size = { 160.0f, 40.0f };
                    entity.AddComponent<ImageComponent>();
                    entity.AddComponent<ButtonComponent>();
                    AddButtonLabel(entity);
                });
            }

            ImGui::EndMenu();
        }
    }

    void SceneHierarchyPanel::HandleShortcuts()
    {
        EditorContext& context = GetContext();
        Selection& selection = context.SelectionContext;
        if (m_RenameTarget.IsValid()) return;

        const Entity primary = selection.GetEntity();

        if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_A) && !m_VisibleOrder.empty())
            selection.SelectEntities(m_VisibleOrder);

        if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_V))
            context.PasteEntities(primary.IsValid() ? primary.GetParent() : Entity{});

        if (!primary.IsValid()) return;

        const std::vector<Entity> targets = selection.GetTopLevelEntities();

        if (ImGui::Shortcut(ImGuiKey_Delete))
            context.DestroyEntities(targets);
        if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_D))
            context.DuplicateEntities(targets);
        if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_C))
            context.CopyEntities(targets);
        if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_X))
        {
            context.CopyEntities(targets);
            context.DestroyEntities(targets);
        }
        if (ImGui::Shortcut(ImGuiKey_F2) && selection.GetEntityCount() == 1)
            BeginRename(primary);
    }

    void SceneHierarchyPanel::HandleClick(const Entity entity)
    {
        Selection& selection = GetContext().SelectionContext;
        const ImGuiIO& io = ImGui::GetIO();

        if (io.KeyShift)
        {
            const Entity anchor = m_RangeAnchor.IsValid() ? m_RangeAnchor : selection.GetEntity();
            std::vector<Entity> entities;

            if (io.KeyCtrl)
                entities.assign(selection.GetEntities().begin(), selection.GetEntities().end());

            const std::vector<Entity> range = CollectRange(anchor.IsValid() ? anchor : entity, entity);
            entities.insert(entities.end(), range.begin(), range.end());

            std::erase(entities, entity);
            entities.push_back(entity);

            selection.SelectEntities(entities);
            return;
        }

        if (io.KeyCtrl)
            selection.ToggleEntity(entity);
        else
            selection.Select(entity);

        m_RangeAnchor = entity;
    }

    std::vector<Entity> SceneHierarchyPanel::CollectRange(const Entity from, const Entity to) const
    {
        auto first = std::ranges::find(m_VisibleOrder, from);
        auto last = std::ranges::find(m_VisibleOrder, to);

        if (first == m_VisibleOrder.end() || last == m_VisibleOrder.end())
            return { to };

        if (first > last)
            std::swap(first, last);

        return { first, std::next(last) };
    }

    void SceneHierarchyPanel::BeginRename(const Entity entity)
    {
        m_RenameText = entity.GetTag();
        m_RenameTarget = entity;
        m_FocusRenameField = true;
    }

    void SceneHierarchyPanel::DrawRenameField()
    {
        if (m_FocusRenameField)
        {
            ImGui::SetKeyboardFocusHere();
            m_FocusRenameField = false;
        }

        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::InputText("##rename", &m_RenameText, ImGuiInputTextFlags_AutoSelectAll);

        if (ImGui::IsItemDeactivated())
        {
            if (!ImGui::IsKeyPressed(ImGuiKey_Escape))
                GetContext().RenameEntity(m_RenameTarget, m_RenameText);

            m_RenameTarget = {};
        }
    }
}
