#include "Editor/Panels/AssetsPanel.h"
#include "Editor/Panels/GraphEditorPanel.h"
#include "Editor/Panels/AnimationClipPanel.h"
#include "Editor/Panels/InputActionsPanel.h"
#include "Editor/Panels/SpriteEditorPanel.h"
#include "Editor/Panels/TilePalettePanel.h"
#include "Editor/EditorContext.h"
#include "Editor/EditorWidgets.h"
#include "Editor/AssetPayload.h"

#include <Engine/Core/Log.h>
#include <Engine/Core/FileSystem.h>
#include <Engine/Core/StringUtils.h>
#include <Engine/Core/Platform.h>
#include <Engine/Assets/AssetManager.h>
#include <Engine/Assets/AssetRegistry.h>
#include <Engine/Assets/AssetType.h>
#include <Engine/Assets/InputActions.h>
#include <Engine/Assets/Prefab.h>
#include <Engine/Assets/SpriteSheet.h>
#include <Engine/Assets/Tileset.h>
#include <Engine/Assets/ParticleSystem.h>
#include <Engine/Scene/SceneSerializer.h>
#include <Engine/ImGui/ImGuiWidgets.h>
#include <Engine/Scripting/Visual/ScriptGraph.h>

#include <imgui_stdlib.h>

#include <algorithm>
#include <cstring>
#include <exception>
#include <expected>
#include <format>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace ByteForge
{
    namespace
    {
        constexpr const char* EntryPayloadType = "ByteForge.AssetEntry";

        bool IsEmptyDirectory(const fs::path& path)
        {
            std::error_code ec;
            for (const auto& child : fs::directory_iterator(path, ec))
            {
                if (!AssetRegistry::IsMetaFile(child.path()))
                    return false;
            }
            return true;
        }

        ImVec2 FitToSquare(const Texture2D& texture, const f32 size)
        {
            const f32 width = static_cast<f32>(texture.GetWidth());
            const f32 height = static_cast<f32>(texture.GetHeight());
            const f32 scale = size / std::max(width, height);
            return { width * scale, height * scale };
        }

        bool Contains(const ImVec2& min, const ImVec2& max, const ImVec2& point)
        {
            return point.x >= min.x && point.x < max.x && point.y >= min.y && point.y < max.y;
        }

        void DrawDropHighlight(ImDrawList& drawList, const ImVec2& min, const ImVec2& max)
        {
            drawList.AddRect(min, max, ImGui::GetColorU32(ImGuiCol_DragDropTarget),
                             ImGui::GetStyle().FrameRounding, 0, 2.0f);
        }

        constexpr i32 MaxLabelLines = 2;
        constexpr const char* Ellipsis = "\xE2\x80\xA6";

        usize NextCharEnd(const std::string_view text, usize pos)
        {
            ++pos;
            while (pos < text.size() && (static_cast<u8>(text[pos]) & 0xC0) == 0x80)
                ++pos;
            return pos;
        }

        usize PreviousCharStart(const std::string_view text, usize pos)
        {
            while (pos > 0)
            {
                --pos;
                if ((static_cast<u8>(text[pos]) & 0xC0) != 0x80) break;
            }
            return pos;
        }

        f32 TextWidth(const std::string_view text)
        {
            return ImGui::CalcTextSize(text.data(), text.data() + text.size()).x;
        }

        bool IsBreakAfter(const char c) { return c == ' ' || c == '_' || c == '-'; }

        std::vector<std::string> LayoutLabel(std::string_view text, const f32 maxWidth, const i32 maxLines)
        {
            std::vector<std::string> lines;

            while (!text.empty() && static_cast<i32>(lines.size()) < maxLines)
            {
                usize fit = 0;
                for (usize end = NextCharEnd(text, 0);
                     TextWidth(text.substr(0, end)) <= maxWidth;
                     end = NextCharEnd(text, end))
                {
                    fit = end;
                    if (end >= text.size()) break;
                }

                if (fit >= text.size())
                {
                    lines.emplace_back(text);
                    break;
                }

                if (static_cast<i32>(lines.size()) == maxLines - 1)
                {
                    const f32 ellipsisWidth = TextWidth(Ellipsis);
                    while (fit > 0 && TextWidth(text.substr(0, fit)) + ellipsisWidth > maxWidth)
                        fit = PreviousCharStart(text, fit);

                    lines.push_back(std::string(text.substr(0, fit)) + Ellipsis);
                    break;
                }

                usize lineEnd = fit;
                for (usize i = fit; i > 0; --i)
                {
                    if (!IsBreakAfter(text[i - 1])) continue;

                    lineEnd = i;
                    break;
                }

                if (lineEnd == 0)
                    lineEnd = NextCharEnd(text, 0);

                lines.emplace_back(text.substr(0, lineEnd));
                text.remove_prefix(lineEnd);

                while (!text.empty() && text.front() == ' ')
                    text.remove_prefix(1);
            }

            return lines;
        }

        std::string GetDisplayName(const fs::path& path, const bool isDirectory)
        {
            return isDirectory ? ToUtf8(path.filename()) : ToUtf8(path.stem());
        }

        std::string MakeScriptSource(const std::string_view className)
        {
            return std::format("using ByteForge;\n"
                               "\n"
                               "public class {} : ScriptBehaviour\n"
                               "{{\n"
                               "    protected override void OnCreate()\n"
                               "    {{\n"
                               "    }}\n"
                               "\n"
                               "    protected override void OnUpdate(float deltaTime)\n"
                               "    {{\n"
                               "    }}\n"
                               "}}\n",
                               className);
        }

        struct AssetTemplate
        {
            const char* Label;
            std::string_view Stem;
            std::string_view Extension;
            Result<UUID> (*Create)(const fs::path&);
        };

        const AssetTemplate SceneTemplate{ "Scene", "New Scene", SceneExtension, &AssetManager::CreateScene };

        const AssetTemplate ScriptGraphTemplate{
            "Script Graph", "New Script Graph", ScriptGraphExtension, &AssetManager::CreateScriptGraph
        };

        const AssetTemplate RenderingTemplates[] = {
            { "Material",        "New Material",        MaterialExtension,       &AssetManager::Create<MaterialAsset> },
            { "Render Pipeline", "New Render Pipeline", RenderPipelineExtension, &AssetManager::Create<RenderPipelineAsset> }
        };

        const AssetTemplate ShaderTemplates[] = {
            { "Sprite Shader", "New Shader", ShaderExtension,
              [](const fs::path& path) { return AssetManager::CreateShader(path, ShaderDomain::Sprite); } },
            { "Mesh Shader", "New Shader", ShaderExtension,
              [](const fs::path& path) { return AssetManager::CreateShader(path, ShaderDomain::Mesh); } },
            { "Shader Include", "New Shader Include", ShaderExtension,
              [](const fs::path& path) { return AssetManager::CreateShader(path, ShaderDomain::None); } }
        };

        const AssetTemplate DataTemplates[] = {
            { "Tileset",             "New Tileset",             TilesetExtension,            &AssetManager::Create<TilesetAsset> },
            { "Particle System",     "New Particle System",     ParticleSystemExtension,     &AssetManager::Create<ParticleSystemAsset> },
            { "Physics Material 2D", "New Physics Material 2D", PhysicsMaterial2DExtension,  &AssetManager::Create<PhysicsMaterial2DAsset> },
            { "Physics Material 3D", "New Physics Material 3D", PhysicsMaterial3DExtension,  &AssetManager::Create<PhysicsMaterial3DAsset> },
            { "Animation Clip",      "New Animation",           AnimationClipExtension,      &AssetManager::Create<AnimationClipAsset> },
            { "Animator Controller", "New Animator",            AnimatorControllerExtension, &AssetManager::Create<AnimatorControllerAsset> },
            { "Input Actions",       "New Input Actions",       InputActionsExtension,       &AssetManager::Create<InputActionsAsset> }
        };

        bool HasSheetSprites(const UUID texture)
        {
            AssetMetadata metadata;
            if (!AssetRegistry::TryGetMetadata(texture, metadata)) return false;

            const auto* settings = metadata.GetSettings<TextureAssetSettings>();
            return settings != nullptr && settings->Mode == SpriteMode::Multiple
                && !AssetRegistry::GetSubAssets(texture).empty();
        }

        bool HasVisibleSubAssets(const AssetType type, const UUID handle)
        {
            if (type == AssetType::Texture2D)
                return HasSheetSprites(handle);
            if (type == AssetType::Model)
                return !AssetRegistry::GetSubAssets(handle).empty();
            return false;
        }

        void DrawExpandArrow(ImDrawList& drawList, const ImVec2& min,
                             const f32 size, const bool expanded, const bool hovered)
        {
            const ImVec2 center{ min.x + size * 0.5f, min.y + size * 0.5f };
            drawList.AddCircleFilled(center, size * 0.45f,
                                     ImGui::GetColorU32(hovered ? ImGuiCol_ButtonHovered : ImGuiCol_Button));

            const f32 half = size * 0.2f;
            const ImU32 color = ImGui::GetColorU32(ImGuiCol_Text);
            if (expanded)
            {
                drawList.AddTriangleFilled(ImVec2(center.x + half, center.y + half), ImVec2(center.x - half, center.y),
                                           ImVec2(center.x + half, center.y - half), color);
            } else
            {
                drawList.AddTriangleFilled(ImVec2(center.x - half, center.y - half), ImVec2(center.x + half, center.y),
                                           ImVec2(center.x - half, center.y + half), color);
            }
        }
    }

    void AssetsPanel::OnImGuiRender()
    {
        if (!m_Open) return;

        if (AssetRegistry::GetRevision() != m_SeenAssetRevision)
            m_RefreshRequested = true;

        if (ImGui::GetDragDropPayload() == nullptr)
            m_DraggedPath.reset();

        ApplyPendingChanges();

        if (!ImGui::Begin(GetName().c_str(), &m_Open))
        {
            ImGui::End();
            return;
        }

        if (!m_HasRoot)
        {
            ImGui::TextDisabled("Asset root '%s' does not exist", ToUtf8(AssetRegistry::GetAssetRoot()).c_str());
            if (ImGui::Button("Retry"))
                m_RefreshRequested = true;

            ImGui::End();
            return;
        }

        if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows))
        {
            if (ImGui::IsMouseClicked(3))
                NavigateBack();
            if (ImGui::IsMouseClicked(4))
                NavigateForward();
        }

        m_FileDropTarget.reset();

        DrawToolbar();
        ImGui::Separator();

        const f32 height = ImGui::GetContentRegionAvail().y;

        ImGui::BeginChild("##tree", ImVec2(m_TreeWidth, 0.0f), ImGuiChildFlags_Borders);
        DrawTree(m_Root);
        ImGui::EndChild();

        ImGui::SameLine();

        ImGui::InvisibleButton("##splitter", ImVec2(4.0f, height));
        if (ImGui::IsItemHovered() || ImGui::IsItemActive())
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
        if (ImGui::IsItemActive())
        {
            const f32 maxWidth = std::max(100.0f, ImGui::GetWindowWidth() - 200.0f);
            m_TreeWidth = std::clamp(m_TreeWidth + ImGui::GetIO().MouseDelta.x, 100.0f, maxWidth);
        }

        ImGui::SameLine();

        ImGui::BeginChild("##content", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None);
        DrawContent();
        ImGui::EndChild();

        HandleFileDrop(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());

        ImGui::End();
    }

    void AssetsPanel::Reveal(const UUID handle)
    {
        AssetMetadata metadata;
        if (!AssetRegistry::TryGetMetadata(handle, metadata)) return;

        m_Search.clear();
        NavigateTo(metadata.Path.parent_path());
        RequestFocus();
    }

    void AssetsPanel::ApplyPendingChanges()
    {
        if (m_PendingDirectory)
        {
            m_CurrentDirectory = *m_PendingDirectory;
            m_PendingDirectory.reset();
            m_LocalSelection.reset();
            m_RenamingPath.reset();
            m_Search.clear();
            m_RefreshRequested = true;
        }

        if (m_RefreshRequested)
        {
            Refresh();
            m_RefreshRequested = false;

            if (const std::optional<fs::path> path = std::exchange(m_RenameAfterRefresh, std::nullopt))
            {
                const auto it = std::ranges::find(m_Entries, *path, &Entry::Path);
                if (it != m_Entries.end())
                {
                    Select(*it);
                    BeginRename(*it);
                }
            }

            if (const std::optional<fs::path> path = std::exchange(m_SelectAfterRefresh, std::nullopt))
            {
                const auto it = std::ranges::find_if(m_Entries, [&](const Entry& entry)
                {
                    return !entry.Owner && entry.Path == *path;
                });
                if (it != m_Entries.end())
                    Select(*it);
            }
        }
    }

    void AssetsPanel::Refresh()
    {
        const fs::path& assetRoot = AssetRegistry::GetAssetRoot();
        std::error_code ec;

        m_Entries.clear();

        if (assetRoot.empty() || !fs::is_directory(assetRoot, ec))
        {
            m_Root = {};
            m_HasRoot = false;
            return;
        }

        m_HasRoot = true;
        m_Root = BuildTree(assetRoot, {});
        m_Root.Name = "Assets";

        if (!m_CurrentDirectory.empty() && !fs::is_directory(assetRoot / m_CurrentDirectory, ec))
            m_CurrentDirectory.clear();

        if (m_Search.empty())
            ListDirectory(assetRoot);
        else
            ListSearchResults(assetRoot);

        std::ranges::sort(m_Entries, [](const Entry& a, const Entry& b)
        {
            if (a.IsDirectory != b.IsDirectory)
                return a.IsDirectory;
            return a.Name < b.Name;
        });

        for (Entry& entry : m_Entries)
        {
            if (entry.IsDirectory) continue;

            entry.Type = AssetTypeFromExtension(ToUtf8(entry.Path.extension()));
            if (entry.Type != AssetType::None)
                entry.Handle = AssetRegistry::Import(entry.Path);
        }

        std::vector<Entry> withSubAssets;
        withSubAssets.reserve(m_Entries.size());

        for (Entry& entry : m_Entries)
        {
            const std::optional<UUID> owner = entry.Handle && HasVisibleSubAssets(entry.Type, *entry.Handle)
                                            ? entry.Handle : std::nullopt;
            entry.HasSubAssets = owner.has_value();
            const bool expanded = owner && m_Expanded.contains(*owner);
            const fs::path path = entry.Path;

            withSubAssets.push_back(std::move(entry));
            if (!expanded) continue;

            for (const UUID child : AssetRegistry::GetSubAssets(*owner))
            {
                AssetMetadata metadata;
                if (!AssetRegistry::TryGetMetadata(child, metadata)) continue;

                withSubAssets.push_back(Entry{
                    .Path   = path,
                    .Name   = metadata.GetDisplayName(),
                    .Type   = metadata.Type,
                    .Handle = child,
                    .Owner  = *owner
                });
            }
        }

        m_Entries = std::move(withSubAssets);

        m_SeenAssetRevision = AssetRegistry::GetRevision();
    }

    void AssetsPanel::ListDirectory(const fs::path& assetRoot)
    {
        std::error_code ec;
        for (const auto& item : fs::directory_iterator(assetRoot / m_CurrentDirectory, ec))
        {
            const fs::path name = item.path().filename();
            if (AssetRegistry::IsMetaFile(name)) continue;

            std::error_code itemError;
            const bool isDirectory = item.is_directory(itemError);

            m_Entries.push_back({
                .Path             = m_CurrentDirectory / name,
                .Name             = ToUtf8(name),
                .IsDirectory      = isDirectory,
                .IsDirectoryEmpty = isDirectory && IsEmptyDirectory(item.path())
            });
        }
    }

    void AssetsPanel::ListSearchResults(const fs::path& assetRoot)
    {
        std::error_code ec;
        for (auto it = fs::recursive_directory_iterator(assetRoot, ec);
             !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
        {
            const std::string name = ToUtf8(it->path().filename());

            std::error_code itemError;
            const bool isDirectory = it->is_directory(itemError);

            if (name.starts_with('.'))
            {
                if (isDirectory)
                    it.disable_recursion_pending();
                continue;
            }

            if (AssetRegistry::IsMetaFile(it->path()) || !ContainsIgnoreCase(name, m_Search)) continue;

            m_Entries.push_back({
                .Path             = it->path().lexically_relative(assetRoot),
                .Name             = name,
                .IsDirectory      = isDirectory,
                .IsDirectoryEmpty = isDirectory && IsEmptyDirectory(it->path())
            });
        }
    }

    AssetsPanel::DirectoryNode AssetsPanel::BuildTree(const fs::path& root, const fs::path& relative)
    {
        DirectoryNode node{ .Path = relative, .Name = ToUtf8(relative.filename()) };

        std::error_code ec;
        for (const auto& item : fs::directory_iterator(root / relative, ec))
        {
            std::error_code itemError;
            if (item.is_directory(itemError))
                node.Children.push_back(BuildTree(root, relative / item.path().filename()));
        }

        std::ranges::sort(node.Children, {}, &DirectoryNode::Name);
        return node;
    }

    void AssetsPanel::DrawToolbar()
    {
        const ImGuiStyle& style = ImGui::GetStyle();
        const f32 right = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;

        ImGui::BeginDisabled(m_BackHistory.empty());
        if (ImGui::ArrowButton("##back", ImGuiDir_Left))
            NavigateBack();
        ImGui::EndDisabled();
        ImGui::SetItemTooltip("Back (Alt+Left)");

        ImGui::SameLine(0.0f, style.ItemInnerSpacing.x);
        ImGui::BeginDisabled(m_ForwardHistory.empty());
        if (ImGui::ArrowButton("##forward", ImGuiDir_Right))
            NavigateForward();
        ImGui::EndDisabled();
        ImGui::SetItemTooltip("Forward (Alt+Right)");

        ImGui::SameLine();
        if (ImGui::Button("Refresh"))
            m_RefreshRequested = true;

        ImGui::SameLine();
        DrawBreadcrumbs();

        constexpr f32 SearchWidth = 180.0f;
        constexpr f32 SliderWidth = 100.0f;

        ImGui::SameLine();
        ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), right - SearchWidth - SliderWidth - style.ItemSpacing.x));

        if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_F))
            ImGui::SetKeyboardFocusHere();

        ImGui::SetNextItemWidth(SearchWidth);
        if (ImGui::InputTextWithHint("##search", "Search assets...", &m_Search, ImGuiInputTextFlags_EscapeClearsAll))
            m_RefreshRequested = true;
        ImGui::SetItemTooltip("Search the whole project (Ctrl+F)");

        ImGui::SameLine();
        ImGui::SetNextItemWidth(SliderWidth);
        ImGui::SliderFloat("##thumbnailSize", &m_ThumbnailSize, 48.0f, 160.0f, "%.0f");
    }

    void AssetsPanel::DrawBreadcrumbs()
    {
        const ImGuiStyle& style = ImGui::GetStyle();

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));

        const auto crumb = [this](const i32 index, const std::string& label, const fs::path& directory)
        {
            ImGui::PushID(index);
            if (ImGui::Button(label.c_str()))
                NavigateTo(directory);

            DrawMoveTarget(directory);
            MarkFileDropTarget(directory, ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
            ImGui::PopID();
        };

        fs::path directory;
        i32 index = 0;
        crumb(index++, "Assets", directory);

        for (const fs::path& part : m_CurrentDirectory)
        {
            directory /= part;

            ImGui::SameLine(0.0f, style.ItemInnerSpacing.x);
            ImGui::TextDisabled("/");
            ImGui::SameLine(0.0f, style.ItemInnerSpacing.x);
            crumb(index++, ToUtf8(part), directory);
        }

        ImGui::PopStyleColor();
    }

    void AssetsPanel::NavigateTo(const fs::path& directory)
    {
        const fs::path from = m_PendingDirectory.value_or(m_CurrentDirectory);
        if (directory != from)
        {
            m_BackHistory.push_back(from);
            m_ForwardHistory.clear();
        }

        m_PendingDirectory = directory;
    }

    void AssetsPanel::NavigateBack()
    {
        if (m_BackHistory.empty()) return;

        m_ForwardHistory.push_back(m_PendingDirectory.value_or(m_CurrentDirectory));
        m_PendingDirectory = m_BackHistory.back();
        m_BackHistory.pop_back();
    }

    void AssetsPanel::NavigateForward()
    {
        if (m_ForwardHistory.empty()) return;

        m_BackHistory.push_back(m_PendingDirectory.value_or(m_CurrentDirectory));
        m_PendingDirectory = m_ForwardHistory.back();
        m_ForwardHistory.pop_back();
    }

    void AssetsPanel::DrawTree(const DirectoryNode& node)
    {
        ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;

        if (node.Children.empty())
            flags |= ImGuiTreeNodeFlags_Leaf;
        if (node.Path.empty())
            flags |= ImGuiTreeNodeFlags_DefaultOpen;
        if (node.Path == m_CurrentDirectory)
            flags |= ImGuiTreeNodeFlags_Selected;

        const bool open = ImGui::TreeNodeEx(node.Name.c_str(), flags);

        if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen())
            NavigateTo(node.Path);

        DrawMoveTarget(node.Path);
        MarkFileDropTarget(node.Path, ImGui::GetItemRectMin(), ImGui::GetItemRectMax());

        if (!open) return;

        for (const DirectoryNode& child : node.Children)
            DrawTree(child);

        ImGui::TreePop();
    }

    void AssetsPanel::DrawContent()
    {
        Selection& selection = GetContext().SelectionContext;

        const auto findSelectedFile = [this]
        {
            return std::ranges::find_if(m_Entries, [this](const Entry& entry) { return !entry.Owner && IsSelected(entry); });
        };

        if (!m_RenamingPath && ImGui::Shortcut(ImGuiKey_F2))
        {
            if (const auto it = findSelectedFile(); it != m_Entries.end())
                BeginRename(*it);
        }

        if (!m_RenamingPath && ImGui::Shortcut(ImGuiKey_Delete))
        {
            if (const auto it = findSelectedFile(); it != m_Entries.end())
                RequestDelete(*it);
        }

        if (!m_RenamingPath && ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_D))
        {
            if (const auto it = findSelectedFile(); it != m_Entries.end())
                Duplicate(*it);
        }

        if (!m_RenamingPath && ImGui::Shortcut(ImGuiMod_Alt | ImGuiKey_LeftArrow))
            NavigateBack();
        if (!m_RenamingPath && ImGui::Shortcut(ImGuiMod_Alt | ImGuiKey_RightArrow))
            NavigateForward();

        const ImGuiStyle& style = ImGui::GetStyle();
        const f32 cellWidth = m_ThumbnailSize + style.FramePadding.x * 2.0f + style.ItemSpacing.x;
        const i32 columns = std::max(1, static_cast<i32>(ImGui::GetContentRegionAvail().x / cellWidth));

        if (!m_Search.empty() && m_Entries.empty())
            ImGui::TextDisabled("No assets match '%s'", m_Search.c_str());

        if (ImGui::BeginTable("##grid", columns))
        {
            for (Entry& entry : m_Entries)
            {
                ImGui::TableNextColumn();
                DrawItem(entry);
            }
            ImGui::EndTable();
        }

        DrawEntityDropZone();

        if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsAnyItemHovered())
        {
            m_LocalSelection.reset();
            if (selection.GetAsset())
                selection.Clear();
        }

        DrawContextMenu();
    }

    void AssetsPanel::DrawItem(Entry& entry)
    {
        const ImGuiStyle& style = ImGui::GetStyle();
        const bool selected = IsSelected(entry);

        const bool isSprite = entry.Owner.has_value();
        const bool renaming = !isSprite && IsRenaming(entry);

        if (isSprite)
            EditorUI::PushID(static_cast<u64>(*entry.Handle));
        else
            ImGui::PushID(entry.Name.c_str());

        const f32 padding = style.FramePadding.x;
        const f32 lineHeight = ImGui::GetTextLineHeight();

        const ImVec2 tileSize{ m_ThumbnailSize + padding * 2.0f,
                               m_ThumbnailSize + padding * 2.0f +
                               style.ItemInnerSpacing.y + lineHeight * MaxLabelLines };

        const ImVec2 tileMin = ImGui::GetCursorScreenPos();
        const ImVec2 tileMax{ tileMin.x + tileSize.x, tileMin.y + tileSize.y };
        const f32 labelY = tileMin.y + padding + m_ThumbnailSize + style.ItemInnerSpacing.y;

        Ref<Texture2D> thumbnail;
        const Sprite* sprite = nullptr;
        if (ImGui::IsRectVisible(tileSize))
        {
            if (isSprite && entry.Type == AssetType::Sprite)
                sprite = GetSpritePreview(entry);
            else
                thumbnail = GetThumbnail(entry);
        }

        const bool isIcon = thumbnail == nullptr;
        const Ref<Texture2D> image = isIcon ? GetContext().Icons.Get(GetIcon(entry)) : thumbnail;
        const ImVec4 tint = isIcon ? ImGui::GetStyleColorVec4(ImGuiCol_Text) : ImVec4(1.0f, 1.0f, 1.0f, 1.0f);

        const bool expandable = entry.HasSubAssets && !renaming;
        if (expandable)
            ImGui::SetNextItemAllowOverlap();

        const f32 buttonHeight = renaming ? labelY - tileMin.y : tileSize.y;
        const bool pressed = ImGui::InvisibleButton("##tile", ImVec2(tileSize.x, buttonHeight));
        const bool hovered = ImGui::IsItemHovered();

        if (entry.IsDirectory && !renaming)
        {
            DrawMoveTarget(entry.Path);
            MarkFileDropTarget(entry.Path, tileMin, tileMax);
        }

        ImGui::SetItemTooltip("%s", m_Search.empty() ? entry.Name.c_str() : ToGenericUtf8(entry.Path).c_str());

        if (ImGui::IsItemClicked(ImGuiMouseButton_Right))
            Select(entry);

        if (ImGui::BeginPopupContextItem("##tileMenu"))
        {
            if (isSprite)
            {
                if (entry.Type == AssetType::Sprite && ImGui::MenuItem("Open in Sprite Editor"))
                    Activate(entry);
            } else
            {
                if (entry.Type == AssetType::Texture2D && entry.Handle && ImGui::MenuItem("Open Sprite Editor"))
                    Activate(entry);

                if (ImGui::MenuItem("Rename", "F2"))
                    BeginRename(entry);
                if (ImGui::MenuItem("Duplicate", "Ctrl+D"))
                    Duplicate(entry);
            }

            if (entry.Handle && ThumbnailCache::Supports(entry.Type) && ImGui::MenuItem("Refresh Thumbnail"))
                GetContext().Thumbnails.Refresh(*entry.Handle);

            if (!isSprite)
            {
                ImGui::Separator();
                if (ImGui::MenuItem("Show in File Manager"))
                    ShowInFileManager(entry.Path);
                if (ImGui::MenuItem("Copy Path"))
                    ImGui::SetClipboardText(ToUtf8(AssetRegistry::GetAssetRoot() / entry.Path).c_str());

                ImGui::Separator();
                if (ImGui::MenuItem("Delete", "Del"))
                    RequestDelete(entry);
            }

            ImGui::EndPopup();
        }

        if (!renaming && ImGui::BeginDragDropSource())
        {
            if (!isSprite)
                m_DraggedPath = entry.Path;

            if (entry.Handle)
            {
                const AssetPayload payload{ .Handle = *entry.Handle, .Type = entry.Type };
                ImGui::SetDragDropPayload(AssetPayloadType, &payload, sizeof(payload));
            } else
                ImGui::SetDragDropPayload(EntryPayloadType, nullptr, 0);

            if (sprite != nullptr)
            {
                const ImVec2 previewMin = ImGui::GetCursorScreenPos();
                ImGui::Dummy(ImVec2(32.0f, 32.0f));
                EditorUI::DrawSpriteImage(*ImGui::GetWindowDrawList(), *sprite, previewMin,
                                          ImVec2(previewMin.x + 32.0f, previewMin.y + 32.0f));
            } else
                UI::Image(image, ImVec2(32.0f, 32.0f), tint);

            ImGui::SameLine();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(entry.Name.c_str());
            ImGui::EndDragDropSource();
        }

        if (pressed)
            Select(entry);

        if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
            Activate(entry);

        const f32 arrowSize = ImGui::GetFrameHeight();
        const ImVec2 arrowMin{ tileMax.x - arrowSize, tileMin.y + padding + (m_ThumbnailSize - arrowSize) * 0.5f };
        const bool expanded = expandable && m_Expanded.contains(*entry.Handle);
        bool arrowHovered = false;

        if (expandable)
        {
            ImGui::SetCursorScreenPos(arrowMin);
            if (ImGui::InvisibleButton("##expand", ImVec2(arrowSize, arrowSize)))
            {
                if (expanded)
                    m_Expanded.erase(*entry.Handle);
                else
                    m_Expanded.insert(*entry.Handle);
                m_RefreshRequested = true;
            }
            arrowHovered = ImGui::IsItemHovered();
            ImGui::SetItemTooltip(expanded ? "Hide contents" : "Show contents");
        }

        ImDrawList& drawList = *ImGui::GetWindowDrawList();

        if (isSprite)
            drawList.AddRectFilled(tileMin, tileMax, ImGui::GetColorU32(ImGuiCol_FrameBg), style.FrameRounding);

        if (selected)
            drawList.AddRectFilled(tileMin, tileMax, ImGui::GetColorU32(ImGuiCol_Header), style.FrameRounding);

        const ImVec2 thumbnailMin{ tileMin.x + padding, tileMin.y + padding };
        const ImVec2 thumbnailMax{ thumbnailMin.x + m_ThumbnailSize, thumbnailMin.y + m_ThumbnailSize };

        if (sprite != nullptr)
            EditorUI::DrawSpriteImage(drawList, *sprite, thumbnailMin, thumbnailMax);
        else
        {
            const ImVec2 imageSize = FitToSquare(*image, m_ThumbnailSize);
            const ImVec2 imageMin{ thumbnailMin.x + (m_ThumbnailSize - imageSize.x) * 0.5f,
                                   thumbnailMin.y + (m_ThumbnailSize - imageSize.y) * 0.5f };
            UI::DrawImage(drawList, image, imageMin, ImVec2(imageMin.x + imageSize.x,
                          imageMin.y + imageSize.y), ImGui::GetColorU32(tint));
        }

        if (expandable)
            DrawExpandArrow(drawList, arrowMin, arrowSize, expanded, arrowHovered);

        if (renaming)
            DrawRenameField(ImVec2(tileMin.x, labelY), tileSize.x, tileMax.y);
        else
        {
            const std::string label = isSprite ? entry.Name : GetDisplayName(entry.Path, entry.IsDirectory);
            const std::vector<std::string> lines = LayoutLabel(label, m_ThumbnailSize, MaxLabelLines);

            f32 lineY = labelY;
            for (const std::string& line : lines)
            {
                const f32 lineX = tileMin.x + padding + (m_ThumbnailSize - TextWidth(line)) * 0.5f;
                drawList.AddText(ImVec2(lineX, lineY), ImGui::GetColorU32(ImGuiCol_Text), line.c_str());
                lineY += lineHeight;
            }
        }

        ImGui::PopID();
    }

    void AssetsPanel::BeginRename(const Entry& entry)
    {
        m_RenameText = GetDisplayName(entry.Path, entry.IsDirectory);
        m_RenamingPath = entry.Path;
        m_FocusRename = true;
    }

    void AssetsPanel::CommitRename()
    {
        const std::optional<fs::path> from = std::exchange(m_RenamingPath, std::nullopt);
        if (!from) return;

        const bool isNewScript = std::exchange(m_NewScript, std::nullopt) == from;

        const Result<fs::path> renamed = GetContext().Assets.Rename(*from, Trim(m_RenameText));
        if (!renamed)
            APP_ERROR("Cannot rename '{}': {}", ToUtf8(from->filename()), renamed.error());

        const bool changed = renamed && *renamed != *from;
        if (changed)
        {
            if (m_LocalSelection && m_LocalSelection->Path == *from)
                m_LocalSelection->Path = *renamed;

            m_RefreshRequested = true;
        }

        if (isNewScript && !changed)
            GetContext().Scripts.RequestReload();
    }

    void AssetsPanel::CancelRename()
    {
        m_RenamingPath.reset();

        if (std::exchange(m_NewScript, std::nullopt))
            GetContext().Scripts.RequestReload();
    }

    void AssetsPanel::DrawRenameField(const ImVec2& position, const f32 width, const f32 bottom)
    {
        ImGui::SetCursorScreenPos(position);
        ImGui::SetNextItemWidth(width);

        if (std::exchange(m_FocusRename, false))
            ImGui::SetKeyboardFocusHere();

        const bool submitted = ImGui::InputText("##rename", &m_RenameText, ImGuiInputTextFlags_EnterReturnsTrue
                                                                         | ImGuiInputTextFlags_AutoSelectAll);

        if (submitted)
            CommitRename();
        else if (ImGui::IsItemDeactivated())
        {
            if (ImGui::IsKeyPressed(ImGuiKey_Escape))
                CancelRename();
            else
                CommitRename();
        }

        const f32 fieldBottom = ImGui::GetItemRectMax().y;
        ImGui::SetCursorScreenPos(ImVec2(position.x, fieldBottom));
        ImGui::Dummy(ImVec2(width, std::max(0.0f, bottom - fieldBottom)));
    }

    void AssetsPanel::RequestDelete(const Entry& entry)
    {
        if (const char* blocker = GetContext().Assets.GetTrashBlocker(entry.Path))
        {
            APP_WARN("Cannot delete '{}': {}", entry.Name, blocker);
            return;
        }

        const std::string question = entry.IsDirectory && !entry.IsDirectoryEmpty
                                   ? std::format("Move the folder '{}' and everything in it to the trash?", entry.Name)
                                   : std::format("Move '{}' to the trash?", entry.Name);

        GetContext().Popups.Open("Delete", [this, path = entry.Path, question](Popup& popup)
        {
            ImGui::TextUnformatted(question.c_str());
            ImGui::TextDisabled("Anything that references it will show it as missing.");
            ImGui::Spacing();

            if (ImGui::Button("Move to Trash"))
            {
                popup.Close();
                Delete(path);
            }
            ImGui::SetItemDefaultFocus();

            ImGui::SameLine();
            if (ImGui::Button("Cancel"))
                popup.Close();
        });
    }

    void AssetsPanel::Delete(const fs::path& path)
    {
        if (const Result<> trashed = GetContext().Assets.Trash(path); !trashed)
        {
            APP_ERROR("Cannot delete '{}': {}", ToUtf8(path.filename()), trashed.error());
            return;
        }

        if (m_LocalSelection && IsSameOrInsideDirectory(m_LocalSelection->Path, path))
            m_LocalSelection.reset();
        if (m_RenamingPath && IsSameOrInsideDirectory(*m_RenamingPath, path))
            m_RenamingPath.reset();

        m_RefreshRequested = true;
    }

    void AssetsPanel::DrawMoveTarget(const fs::path& directory)
    {
        if (!m_DraggedPath || !ImGui::BeginDragDropTarget()) return;

        const ImGuiPayload* payload = ImGui::GetDragDropPayload();
        const bool fromThisPanel = payload != nullptr
                                && (payload->IsDataType(AssetPayloadType) || payload->IsDataType(EntryPayloadType));

        const fs::path& source = *m_DraggedPath;
        const bool valid = AssetOperations::CanMove(source, directory);

        if (fromThisPanel && valid && ImGui::AcceptDragDropPayload(payload->DataType))
            MoveEntry(source, directory);

        ImGui::EndDragDropTarget();
    }

    void AssetsPanel::MoveEntry(const fs::path& from, const fs::path& directory)
    {
        if (const Result<fs::path> moved = GetContext().Assets.Move(from, directory); !moved)
        {
            APP_ERROR("Cannot move '{}' to 'Assets/{}': {}", ToUtf8(from.filename()), ToGenericUtf8(directory), moved.error());
            return;
        }

        if (m_LocalSelection && IsSameOrInsideDirectory(m_LocalSelection->Path, from))
            m_LocalSelection.reset();

        m_DraggedPath.reset();
        m_RefreshRequested = true;
    }

    bool AssetsPanel::IsUnderFilePointer(const ImVec2& min, const ImVec2& max) const
    {
        const std::optional<ImVec2> pointer = GetContext().ExternalFiles.GetPointer();
        return pointer && ImGui::IsRectVisible(min, max) && Contains(min, max, *pointer);
    }

    void AssetsPanel::MarkFileDropTarget(const fs::path& directory, const ImVec2& min, const ImVec2& max)
    {
        if (!IsUnderFilePointer(min, max)) return;

        m_FileDropTarget = directory;
        DrawDropHighlight(*ImGui::GetWindowDrawList(), min, max);
    }

    void AssetsPanel::HandleFileDrop(const ImVec2& contentMin, const ImVec2& contentMax)
    {
        FileDrop& files = GetContext().ExternalFiles;
        const std::optional<ImVec2> pointer = files.GetPointer();
        if (!pointer) return;

        const ImVec2 windowMin = ImGui::GetWindowPos();
        const ImVec2 windowMax(windowMin.x + ImGui::GetWindowWidth(), windowMin.y + ImGui::GetWindowHeight());
        if (!Contains(windowMin, windowMax, *pointer)) return;

        if (!m_FileDropTarget)
            DrawDropHighlight(*ImGui::GetForegroundDrawList(ImGui::GetWindowViewport()), contentMin, contentMax);

        if (!files.HasDrop()) return;

        const fs::path directory = m_FileDropTarget.value_or(m_CurrentDirectory);
        const std::vector<fs::path> dropped = files.Take();

        if (GetContext().Assets.ImportExternal(dropped, directory) > 0)
            m_RefreshRequested = true;
    }

    void AssetsPanel::DrawContextMenu()
    {
        constexpr ImGuiPopupFlags flags = ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems;
        if (!ImGui::BeginPopupContextWindow("##contentMenu", flags)) return;

        const auto item = [this](const AssetTemplate& asset)
        {
            if (ImGui::MenuItem(asset.Label))
                CreateAsset(asset.Stem, asset.Extension, asset.Create);
        };

        if (ImGui::BeginMenu("Create"))
        {
            if (ImGui::MenuItem("Folder"))
                CreateFolder();

            ImGui::Separator();
            item(SceneTemplate);
            ImGui::Separator();

            if (ImGui::MenuItem("C# Script"))
                CreateScript();
            item(ScriptGraphTemplate);

            ImGui::Separator();

            for (const AssetTemplate& asset : RenderingTemplates)
                item(asset);

            if (ImGui::BeginMenu("Shader"))
            {
                for (const AssetTemplate& asset : ShaderTemplates)
                    item(asset);
                ImGui::EndMenu();
            }

            for (const AssetTemplate& asset : DataTemplates)
                item(asset);

            ImGui::EndMenu();
        }

        ImGui::Separator();
        if (ImGui::MenuItem("Show in File Manager"))
            ShowInFileManager(m_CurrentDirectory);

        ImGui::EndPopup();
    }

    void AssetsPanel::Duplicate(const Entry& entry)
    {
        if (entry.Owner) return;

        const Result<fs::path> copy = GetContext().Assets.Duplicate(entry.Path);
        if (!copy)
        {
            APP_ERROR("Cannot duplicate '{}': {}", entry.Name, copy.error());
            return;
        }

        m_SelectAfterRefresh = *copy;
        m_RefreshRequested = true;
    }

    void AssetsPanel::ShowInFileManager(const fs::path& path)
    {
        if (const Result<> shown = Platform::ShowInFileManager(AssetRegistry::GetAssetRoot() / path); !shown)
            APP_ERROR("Cannot show 'Assets/{}' in the file manager: {}", ToGenericUtf8(path), shown.error());
    }

    void AssetsPanel::DrawEntityDropZone()
    {
        ImGui::Dummy(ImVec2(ImGui::GetContentRegionAvail().x, std::max(ImGui::GetContentRegionAvail().y, 24.0f)));

        if (!ImGui::BeginDragDropTarget()) return;

        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(EditorUI::EntityPayloadType);
            payload != nullptr && payload->DataSize == sizeof(u64))
        {
            const Scene* scene = GetContext().ActiveScene;
            const Entity entity = scene != nullptr
                                ? scene->FindEntityByUUID(UUID(*static_cast<const u64*>(payload->Data)))
                                : Entity{};

            if (entity.IsValid())
                CreatePrefab(entity);
        }

        ImGui::EndDragDropTarget();
    }

    void AssetsPanel::CreateFolder()
    {
        const Result<fs::path> path = GetContext().Assets.CreateFolder(m_CurrentDirectory);
        if (!path)
        {
            APP_ERROR("Cannot create a folder in 'Assets/{}': {}", ToGenericUtf8(m_CurrentDirectory), path.error());
            return;
        }

        RenameAfterRefresh(*path);
    }

    void AssetsPanel::CreateAsset(const std::string_view stem, const std::string_view extension,
                                  const AssetFactory& create)
    {
        const fs::path path = AssetOperations::MakeUniquePath(m_CurrentDirectory, stem, extension);

        if (const Result<UUID> created = create(path); !created)
        {
            APP_ERROR("Cannot create '{}': {}", ToGenericUtf8(path), created.error());
            return;
        }

        RenameAfterRefresh(path);
    }

    void AssetsPanel::CreateScript()
    {
        const fs::path& root = AssetRegistry::GetAssetRoot();

        const std::string className = MakeUniqueName("NewScript", [&](const std::string& candidate)
        {
            std::error_code error;
            return fs::exists(root / m_CurrentDirectory / PathFromUtf8(candidate + ".cs"), error);
        }, "");

        const fs::path path = m_CurrentDirectory / PathFromUtf8(className + ".cs");

        if (const Result<> written = WriteFileAtomic(root / path, MakeScriptSource(className)); !written)
        {
            APP_ERROR("Cannot create '{}': {}", ToGenericUtf8(path), written.error());
            return;
        }

        AssetRegistry::Import(path);

        m_NewScript = path;
        RenameAfterRefresh(path);
    }

    void AssetsPanel::CreatePrefab(const Entity entity)
    {
        CreateAsset(SanitizeFileName(entity.GetTag(), "New Prefab"), PrefabExtension, [&](const fs::path& path)
        {
            return GetContext().CreatePrefab(entity, path);
        });
    }

    void AssetsPanel::RenameAfterRefresh(fs::path path)
    {
        m_RenameAfterRefresh = std::move(path);
        m_RefreshRequested = true;
    }

    bool AssetsPanel::IsSelected(const Entry& entry) const
    {
        if (const fs::path* local = GetLocalSelection())
            return entry.Path == *local;

        return entry.Handle && GetContext().SelectionContext.IsAsset(*entry.Handle);
    }

    const fs::path* AssetsPanel::GetLocalSelection() const
    {
        if (!m_LocalSelection || m_LocalSelection->Revision != GetContext().SelectionContext.GetRevision())
            return nullptr;

        return &m_LocalSelection->Path;
    }

    void AssetsPanel::Select(const Entry& entry)
    {
        Selection& selection = GetContext().SelectionContext;

        if (entry.Handle)
        {
            m_LocalSelection.reset();
            selection.SelectAsset(*entry.Handle);
            return;
        }

        m_LocalSelection = LocalSelection{ .Path = entry.Path, .Revision = selection.GetRevision() };
    }

    void AssetsPanel::Activate(const Entry& entry)
    {
        if (entry.IsDirectory)
            NavigateTo(entry.Path);
        else if (entry.Type == AssetType::Scene && entry.Handle)
            GetContext().Dialogs.RequestOpen(*entry.Handle);
        else if (entry.Type == AssetType::ScriptGraph && entry.Handle)
            GetContext().Open<GraphEditorPanel>().OpenGraph(*entry.Handle);
        else if (entry.Type == AssetType::AnimationClip && entry.Handle)
            GetContext().Open<AnimationClipPanel>().OpenClip(*entry.Handle);
        else if (entry.Type == AssetType::InputActions && entry.Handle)
            GetContext().Open<InputActionsPanel>().OpenAsset(*entry.Handle);
        else if (entry.Type == AssetType::Script)
            GetContext().CodeEditor.OpenFile(AssetRegistry::GetAssetRoot() / entry.Path);
        else if (entry.Type == AssetType::Prefab && entry.Handle)
            GetContext().Dialogs.RequestOpenPrefab(*entry.Handle);
        else if (entry.Type == AssetType::Texture2D && entry.Handle)
            GetContext().Open<SpriteEditorPanel>().OpenTexture(*entry.Handle);
        else if (entry.Type == AssetType::Sprite && entry.Owner)
            GetContext().Open<SpriteEditorPanel>().OpenTexture(*entry.Owner, entry.Handle);
        else if (entry.Type == AssetType::Tileset && entry.Handle)
            GetContext().Open<TilePalettePanel>().ShowTileset(*entry.Handle);
    }

    Ref<Texture2D> AssetsPanel::GetThumbnail(Entry& entry)
    {
        if (!entry.Handle)
            return nullptr;

        if (ThumbnailCache::Supports(entry.Type))
            return GetContext().Thumbnails.Get(*entry.Handle);

        if (entry.Type != AssetType::Texture2D)
            return nullptr;

        if (!entry.Texture)
            entry.Texture = AssetManager::LoadTexture2D(*entry.Handle);

        if (entry.Texture->GetState() == AssetLoadState::Failed)
            return nullptr;

        return entry.Texture->GetTexture();
    }

    const Sprite* AssetsPanel::GetSpritePreview(Entry& entry)
    {
        if (!entry.Handle) return nullptr;

        if (!entry.SpritePreview)
            entry.SpritePreview = AssetManager::LoadSprite(*entry.Handle);

        return entry.SpritePreview->GetTextureAsset()->GetState() == AssetLoadState::Loaded
             ? entry.SpritePreview.get() : nullptr;
    }

    EditorIcon AssetsPanel::GetIcon(const Entry& entry)
    {
        if (entry.IsDirectory)
            return EditorIcon::Folder;

        return EditorIcons::ForFile(entry.Path);
    }
}
