#include "Editor/EditorWidgets.h"
#include "Editor/EditorIcons.h"
#include "Editor/AssetPayload.h"

#include <Engine/Core/StringUtils.h>
#include <Engine/Assets/AssetManager.h>
#include <Engine/Assets/AssetRegistry.h>
#include <Engine/Scene/Entity.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scripting/ComponentReference.h>
#include <Engine/Scripting/API/ScriptAPI.h>
#include <Engine/ImGui/ImGuiWidgets.h>

#include <imgui.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstring>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ByteForge::EditorUI
{
    namespace
    {
        constexpr f32 FieldPadding        = 4.0f;
        constexpr f32 PreviewSize         = 64.0f;
        constexpr f32 TooltipPreviewSize  = 192.0f;
        constexpr f32 PickerThumbnailSize = 32.0f;

        constexpr const char* PickerPopupId       = "##TexturePicker";
        constexpr const char* AssetPickerPopupId  = "##AssetPicker";
        constexpr const char* SpritePickerPopupId = "##SpritePicker";

        constexpr ImU32 CheckerLight = IM_COL32(88, 88, 88, 255);
        constexpr ImU32 CheckerDark  = IM_COL32(62, 62, 62, 255);

        ImVec2 FitToBounds(const Texture2D& texture, const ImVec2& bounds)
        {
            const f32 width = static_cast<f32>(texture.GetWidth());
            const f32 height = static_cast<f32>(texture.GetHeight());
            const f32 scale = std::min(bounds.x / width, bounds.y / height);
            return { width * scale, height * scale };
        }

        void DrawCheckerboard(ImDrawList& drawList, const ImVec2& min, const ImVec2& max)
        {
            const f32 cell = std::max(4.0f, std::floor((max.x - min.x) / 8.0f));
            const i32 columns = static_cast<i32>(std::ceil((max.x - min.x) / cell));
            const i32 rows = static_cast<i32>(std::ceil((max.y - min.y) / cell));

            drawList.AddRectFilled(min, max, CheckerDark);
            for (i32 row = 0; row < rows; ++row)
            {
                for (i32 column = 0; column < columns; ++column)
                {
                    if ((row + column) % 2 != 0) continue;

                    const ImVec2 cellMin{ min.x + static_cast<f32>(column) * cell,
                                          min.y + static_cast<f32>(row) * cell };
                    const ImVec2 cellMax{ std::min(cellMin.x + cell, max.x), std::min(cellMin.y + cell, max.y) };
                    drawList.AddRectFilled(cellMin, cellMax, CheckerLight);
                }
            }
        }

        void DrawAssetPreview(ImDrawList& drawList, const TextureAsset* asset, const ImVec2& min, const ImVec2& size)
        {
            const ImVec2 max{ min.x + size.x, min.y + size.y };
            const char* overlay = nullptr;

            if (asset == nullptr)
            {
                drawList.AddRectFilled(min, max, ImGui::GetColorU32(ImGuiCol_FrameBgActive));
                overlay = "None";
            } else
            {
                switch (asset->GetState())
                {
                    case AssetLoadState::Loaded:
                    {
                        DrawCheckerboard(drawList, min, max);

                        const Ref<Texture2D>& texture = asset->GetTexture();
                        const ImVec2 fitted = FitToBounds(*texture, size);
                        const ImVec2 imageMin{ min.x + (size.x - fitted.x) * 0.5f, min.y + (size.y - fitted.y) * 0.5f };
                        UI::DrawImage(drawList, texture, imageMin, ImVec2(imageMin.x + fitted.x, imageMin.y + fitted.y));
                        break;
                    }
                    case AssetLoadState::Loading:
                        DrawCheckerboard(drawList, min, max);
                        overlay = "...";
                        break;
                    case AssetLoadState::Failed:
                        drawList.AddRectFilled(min, max,
                                               ImGui::GetColorU32(ImGui::ColorConvertFloat4ToU32(ErrorColor), 0.35f));
                        overlay = "!";
                        break;
                }
            }

            if (overlay != nullptr)
            {
                const ImVec2 textSize = ImGui::CalcTextSize(overlay);
                if (textSize.x < size.x - 4.0f)
                {
                    drawList.AddText(ImVec2(min.x + (size.x - textSize.x) * 0.5f, min.y + (size.y - textSize.y) * 0.5f),
                                     ImGui::GetColorU32(ImGuiCol_TextDisabled), overlay);
                }
            }

            drawList.AddRect(min, max, ImGui::GetColorU32(ImGuiCol_Border));
        }

        void DrawAssetInfo(const TextureAsset* asset)
        {
            if (asset == nullptr)
            {
                ImGui::TextUnformatted("None");
                ImGui::TextDisabled("Drop a texture here");
                return;
            }

            AssetMetadata metadata;
            if (!AssetRegistry::TryGetMetadata(asset->GetHandle(), metadata))
            {
                ErrorText("Missing asset");
                return;
            }

            ImGui::TextUnformatted(ToUtf8(metadata.Path.filename()).c_str());

            switch (asset->GetState())
            {
                case AssetLoadState::Loading:
                    ImGui::TextDisabled("Loading...");
                    break;
                case AssetLoadState::Failed:
                    ErrorText("Failed to load");
                    break;
                case AssetLoadState::Loaded:
                {
                    const Texture2D& texture = *asset->GetTexture();
                    ImGui::TextDisabled("%u x %u, %s", texture.GetWidth(), texture.GetHeight(),
                                        texture.GetFilter() == TextureFilter::Nearest ? "Nearest" : "Linear");
                    break;
                }
            }
        }

        void DrawPreviewTooltip(const TextureAsset& asset)
        {
            if (asset.GetState() != AssetLoadState::Loaded || !ImGui::BeginItemTooltip()) return;

            const ImVec2 size = FitToBounds(*asset.GetTexture(), ImVec2(TooltipPreviewSize, TooltipPreviewSize));
            const ImVec2 min = ImGui::GetCursorScreenPos();
            ImGui::Dummy(size);
            DrawAssetPreview(*ImGui::GetWindowDrawList(), &asset, min, size);

            ImGui::TextDisabled("Double-click to open import settings");
            ImGui::EndTooltip();
        }

        bool AcceptTextureDrop(ImDrawList& drawList, Ref<TextureAsset>& asset, const ImVec2& min, const ImVec2& max)
        {
            const std::optional<AssetPayload> dragged = ReadAssetPayload(ImGui::GetDragDropPayload());
            if (!dragged)
                return false;

            const f32 rounding = ImGui::GetStyle().FrameRounding;
            const bool compatible = dragged->Type == AssetType::Texture2D;

            if (compatible)
                drawList.AddRect(min, max, ImGui::GetColorU32(ImGuiCol_DragDropTarget, 0.35f), rounding);

            if (!ImGui::BeginDragDropTarget())
                return false;

            bool changed = false;
            constexpr ImGuiDragDropFlags flags = ImGuiDragDropFlags_AcceptBeforeDelivery
                                               | ImGuiDragDropFlags_AcceptNoDrawDefaultRect;

            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(AssetPayloadType, flags))
            {
                const ImU32 color = compatible ? ImGui::GetColorU32(ImGuiCol_DragDropTarget)
                                               : ImGui::GetColorU32(ErrorColor);
                drawList.AddRect(min, max, color, rounding, 0, 2.0f);

                const UUID handle(dragged->Handle);
                if (compatible && payload->IsDelivery() && (!asset || asset->GetHandle() != handle))
                {
                    asset = AssetManager::LoadTexture2D(handle);
                    changed = true;
                }
            }

            ImGui::EndDragDropTarget();
            return changed;
        }

        void DrawPickerRow(const AssetMetadata& metadata, const ImVec2& min, const f32 rowHeight)
        {
            ImDrawList& drawList = *ImGui::GetWindowDrawList();

            const Ref<TextureAsset> candidate = AssetManager::LoadTexture2D(metadata.Handle);
            const ImVec2 thumbnailMin{ min.x, min.y + (rowHeight - PickerThumbnailSize) * 0.5f };
            DrawAssetPreview(drawList, candidate.get(), thumbnailMin,
                             ImVec2(PickerThumbnailSize, PickerThumbnailSize));

            const std::string name = ToUtf8(metadata.Path.filename());
            const std::string folder = metadata.Path.has_parent_path()
                                     ? "Assets/" + ToGenericUtf8(metadata.Path.parent_path()) : "Assets";

            const f32 lineHeight = ImGui::GetTextLineHeight();
            const ImVec2 textPos{ thumbnailMin.x + PickerThumbnailSize + ImGui::GetStyle().ItemSpacing.x,
                                  min.y + (rowHeight - lineHeight * 2.0f) * 0.5f };

            drawList.AddText(textPos, ImGui::GetColorU32(ImGuiCol_Text), name.c_str());
            drawList.AddText(ImVec2(textPos.x, textPos.y + lineHeight), ImGui::GetColorU32(ImGuiCol_TextDisabled),
                             folder.c_str());
        }

        bool DrawTexturePicker(Ref<TextureAsset>& asset)
        {
            ImGui::SetNextWindowSize(ImVec2(320.0f, 360.0f), ImGuiCond_Appearing);
            if (!ImGui::BeginPopup(PickerPopupId))
                return false;

            static std::string s_Filter;
            static std::vector<AssetMetadata> s_Candidates;

            if (ImGui::IsWindowAppearing())
                s_Candidates = AssetRegistry::GetAssetsOfType(AssetType::Texture2D);

            const bool submitted = PopupSearchField("Search textures...", s_Filter);
            ImGui::Separator();

            bool changed = false;
            ImGui::BeginChild("##results");

            if (ImGui::Selectable("None", asset == nullptr) && asset)
            {
                asset.reset();
                changed = true;
            }

            const std::string_view query = s_Filter;
            const f32 rowHeight = std::max(PickerThumbnailSize, ImGui::GetTextLineHeight() * 2.0f + 2.0f);
            bool anyMatch = false;

            for (const AssetMetadata& metadata : s_Candidates)
            {
                const std::string path = ToGenericUtf8(metadata.Path);
                if (!ContainsIgnoreCase(path, query)) continue;

                const bool firstMatch = !anyMatch;
                anyMatch = true;

                ImGui::PushID(path.c_str());

                const bool selected = asset && asset->GetHandle() == metadata.Handle;
                const bool clicked = ImGui::Selectable("##row", selected, ImGuiSelectableFlags_None,
                                                       ImVec2(0.0f, rowHeight));
                if (ImGui::IsItemVisible())
                    DrawPickerRow(metadata, ImGui::GetItemRectMin(), rowHeight);

                const bool pickedByEnter = submitted && firstMatch;
                if ((clicked || pickedByEnter) && !selected)
                {
                    asset = AssetManager::LoadTexture2D(metadata.Handle);
                    changed = true;
                }
                if (pickedByEnter)
                    ImGui::CloseCurrentPopup();

                ImGui::PopID();
            }

            if (!anyMatch)
                ImGui::TextDisabled("No textures match");

            ImGui::EndChild();
            ImGui::EndPopup();
            return changed;
        }

        std::string AssetLabel(const AssetMetadata& metadata)
        {
            return std::format("{}  {}", EditorIcons::Glyph(EditorIcons::ForFile(metadata.Path)),
                               metadata.GetDisplayName());
        }

        bool DrawAssetPicker(const AssetType type, UUID& handle)
        {
            ImGui::SetNextWindowSize(ImVec2(300.0f, 280.0f), ImGuiCond_Appearing);
            if (!ImGui::BeginPopup(AssetPickerPopupId))
                return false;

            static std::string s_Filter;
            static std::vector<AssetMetadata> s_Candidates;

            if (ImGui::IsWindowAppearing())
                s_Candidates = AssetRegistry::GetAssetsOfType(type);

            const bool submitted = PopupSearchField("Search...", s_Filter);
            ImGui::Separator();

            bool changed = false;
            const bool hasAsset = handle.IsSet();

            ImGui::BeginChild("##results");

            if (ImGui::Selectable("None", !hasAsset) && hasAsset)
            {
                handle = UUID(0);
                changed = true;
            }

            const std::string_view query = s_Filter;
            bool anyMatch = false;

            for (const AssetMetadata& metadata : s_Candidates)
            {
                const std::string path = ToGenericUtf8(metadata.Path);
                if (!ContainsIgnoreCase(path, query) && !ContainsIgnoreCase(metadata.GetDisplayName(), query)) continue;

                const bool pickedByEnter = submitted && !anyMatch;
                anyMatch = true;

                PushID(static_cast<u64>(metadata.Handle));

                const bool selected = handle == metadata.Handle;
                if ((ImGui::Selectable(AssetLabel(metadata).c_str(), selected) || pickedByEnter) && !selected)
                {
                    handle = metadata.Handle;
                    changed = true;
                }
                ImGui::SetItemTooltip("Assets/%s", path.c_str());

                if (pickedByEnter)
                    ImGui::CloseCurrentPopup();

                ImGui::PopID();
            }

            if (!anyMatch)
                ImGui::TextDisabled("No assets match");

            ImGui::EndChild();
            ImGui::EndPopup();
            return changed;
        }

        void DrawSpritePreview(ImDrawList& drawList, const Sprite* sprite, const ImVec2& min, const ImVec2& size)
        {
            if (sprite == nullptr || sprite->GetTextureAsset()->GetState() != AssetLoadState::Loaded)
            {
                DrawAssetPreview(drawList, sprite != nullptr ? sprite->GetTextureAsset().get() : nullptr, min, size);
                return;
            }

            const ImVec2 max{ min.x + size.x, min.y + size.y };
            DrawCheckerboard(drawList, min, max);
            DrawSpriteImage(drawList, *sprite, min, max);
            drawList.AddRect(min, max, ImGui::GetColorU32(ImGuiCol_Border));
        }

        void DrawSpriteInfo(const Sprite* sprite)
        {
            if (sprite == nullptr)
            {
                ImGui::TextUnformatted("None");
                ImGui::TextDisabled("Drop a sprite or texture here");
                return;
            }

            AssetMetadata metadata;
            if (!sprite->IsAsset())
            {
                const bool known = AssetRegistry::TryGetMetadata(sprite->GetTextureAsset()->GetHandle(), metadata);
                ImGui::TextUnformatted(known ? ToUtf8(metadata.Path.filename()).c_str() : "Missing texture");
                ImGui::TextDisabled("Texture region, one unit large");
                ImGui::SetItemTooltip("Saved before sprite assets existed. Drop a sprite to use pixels per unit and pivot.");
                return;
            }

            if (!AssetRegistry::TryGetMetadata(sprite->GetHandle(), metadata))
            {
                ErrorText("Missing sprite");
                return;
            }

            ImGui::TextUnformatted(metadata.GetDisplayName().c_str());
            const glm::vec2 pixels = sprite->GetPixelSize();
            ImGui::TextDisabled("%s, %.0f x %.0f px", ToUtf8(metadata.Path.filename()).c_str(), pixels.x, pixels.y);
        }

        UUID ResolveSpriteHandle(const AssetPayload& payload)
        {
            if (payload.Type == AssetType::Sprite)
                return UUID(payload.Handle);
            if (payload.Type != AssetType::Texture2D)
                return UUID(0);

            const std::vector<UUID> sprites = AssetRegistry::GetSubAssets(UUID(payload.Handle));
            return sprites.empty() ? UUID(0) : sprites.front();
        }

        bool AcceptSpriteDrop(ImDrawList& drawList, Ref<Sprite>& sprite, const ImVec2& min, const ImVec2& max)
        {
            const std::optional<AssetPayload> dragged = ReadAssetPayload(ImGui::GetDragDropPayload());
            if (!dragged)
                return false;

            const f32 rounding = ImGui::GetStyle().FrameRounding;
            const UUID handle = ResolveSpriteHandle(*dragged);
            const bool compatible = handle.IsSet();

            if (compatible)
                drawList.AddRect(min, max, ImGui::GetColorU32(ImGuiCol_DragDropTarget, 0.35f), rounding);

            if (!ImGui::BeginDragDropTarget())
                return false;

            bool changed = false;
            constexpr ImGuiDragDropFlags flags = ImGuiDragDropFlags_AcceptBeforeDelivery
                                               | ImGuiDragDropFlags_AcceptNoDrawDefaultRect;

            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(AssetPayloadType, flags))
            {
                const ImU32 color = compatible ? ImGui::GetColorU32(ImGuiCol_DragDropTarget)
                                               : ImGui::GetColorU32(ErrorColor);
                drawList.AddRect(min, max, color, rounding, 0, 2.0f);

                if (compatible && payload->IsDelivery() && (!sprite || sprite->GetHandle() != handle))
                {
                    sprite = AssetManager::LoadSprite(handle);
                    changed = true;
                }
            }

            ImGui::EndDragDropTarget();
            return changed;
        }

        void DrawSpritePickerRow(const AssetMetadata& metadata, const std::string& name,
                                 const ImVec2& min, const f32 rowHeight)
        {
            ImDrawList& drawList = *ImGui::GetWindowDrawList();

            const Ref<Sprite> candidate = AssetManager::LoadSprite(metadata.Handle);
            const ImVec2 thumbnailMin{ min.x, min.y + (rowHeight - PickerThumbnailSize) * 0.5f };
            DrawSpritePreview(drawList, candidate.get(), thumbnailMin, ImVec2(PickerThumbnailSize, PickerThumbnailSize));

            const std::string source = "Assets/" + ToGenericUtf8(metadata.Path);

            const f32 lineHeight = ImGui::GetTextLineHeight();
            const ImVec2 textPos{ thumbnailMin.x + PickerThumbnailSize + ImGui::GetStyle().ItemSpacing.x,
                                  min.y + (rowHeight - lineHeight * 2.0f) * 0.5f };

            drawList.AddText(textPos, ImGui::GetColorU32(ImGuiCol_Text), name.c_str());
            drawList.AddText(ImVec2(textPos.x, textPos.y + lineHeight), ImGui::GetColorU32(ImGuiCol_TextDisabled),
                             source.c_str());
        }

        bool DrawSpritePicker(Ref<Sprite>& sprite)
        {
            ImGui::SetNextWindowSize(ImVec2(320.0f, 360.0f), ImGuiCond_Appearing);
            if (!ImGui::BeginPopup(SpritePickerPopupId))
                return false;

            static std::string s_Filter;
            static std::vector<AssetMetadata> s_Candidates;

            if (ImGui::IsWindowAppearing())
                s_Candidates = AssetRegistry::GetAssetsOfType(AssetType::Sprite);

            const bool submitted = PopupSearchField("Search sprites...", s_Filter);
            ImGui::Separator();

            bool changed = false;
            ImGui::BeginChild("##results");

            if (ImGui::Selectable("None", sprite == nullptr) && sprite)
            {
                sprite.reset();
                changed = true;
            }

            const std::string_view query = s_Filter;
            const f32 rowHeight = std::max(PickerThumbnailSize, ImGui::GetTextLineHeight() * 2.0f + 2.0f);
            bool anyMatch = false;

            for (const AssetMetadata& metadata : s_Candidates)
            {
                const std::string name = metadata.GetDisplayName();
                if (!ContainsIgnoreCase(name, query) && !ContainsIgnoreCase(ToGenericUtf8(metadata.Path), query))
                    continue;

                const bool firstMatch = !anyMatch;
                anyMatch = true;

                PushID(static_cast<u64>(metadata.Handle));

                const bool selected = sprite && sprite->GetHandle() == metadata.Handle;
                const bool clicked = ImGui::Selectable("##row", selected, ImGuiSelectableFlags_None,
                                                       ImVec2(0.0f, rowHeight));
                if (ImGui::IsItemVisible())
                    DrawSpritePickerRow(metadata, name, ImGui::GetItemRectMin(), rowHeight);

                const bool pickedByEnter = submitted && firstMatch;
                if ((clicked || pickedByEnter) && !selected)
                {
                    sprite = AssetManager::LoadSprite(metadata.Handle);
                    changed = true;
                }
                if (pickedByEnter)
                    ImGui::CloseCurrentPopup();

                ImGui::PopID();
            }

            if (!anyMatch)
                ImGui::TextDisabled("No sprites match");

            ImGui::EndChild();
            ImGui::EndPopup();
            return changed;
        }
    }

    void ErrorText(const char* format, ...)
    {
        va_list args;
        va_start(args, format);
        ImGui::TextColoredV(ErrorColor, format, args);
        va_end(args);
    }

    void ErrorTextWrapped(const char* format, ...)
    {
        const ScopedStyleColor color(ImGuiCol_Text, ErrorColor);

        va_list args;
        va_start(args, format);
        ImGui::TextWrappedV(format, args);
        va_end(args);
    }

    void DrawInsertionLine(const f32 y, const f32 minX, const f32 maxX)
    {
        ImGui::GetWindowDrawList()->AddLine(ImVec2(minX, y), ImVec2(maxX, y),
                                            ImGui::GetColorU32(ImGuiCol_DragDropTarget), 2.0f);
    }

    void DrawInsertionLine(const f32 y)
    {
        DrawInsertionLine(y, ImGui::GetItemRectMin().x, ImGui::GetItemRectMax().x);
    }

    bool PopupSearchField(const char* hint, std::string& query, const f32 width)
    {
        if (ImGui::IsWindowAppearing())
        {
            query.clear();
            ImGui::SetKeyboardFocusHere();
        }

        ImGui::SetNextItemWidth(width);
        return ImGui::InputTextWithHint("##search", hint, &query, ImGuiInputTextFlags_EnterReturnsTrue);
    }

    bool TextureAssetField(const char* label, Ref<TextureAsset>& asset, Selection& selection)
    {
        const ImGuiStyle& style = ImGui::GetStyle();
        ImDrawList& drawList = *ImGui::GetWindowDrawList();
        bool changed = false;

        ImGui::PushID(label);

        const ImVec2 start = ImGui::GetCursorScreenPos();
        const ImVec2 fieldSize{ std::max(ImGui::GetContentRegionAvail().x, 180.0f), PreviewSize + FieldPadding * 2.0f };
        const ImVec2 end{ start.x + fieldSize.x, start.y + fieldSize.y };

        drawList.AddRectFilled(start, end, ImGui::GetColorU32(ImGuiCol_FrameBg), style.FrameRounding);

        const ImVec2 previewMin{ start.x + FieldPadding, start.y + FieldPadding };
        ImGui::SetCursorScreenPos(previewMin);
        ImGui::InvisibleButton("##preview", ImVec2(PreviewSize, PreviewSize));
        DrawAssetPreview(drawList, asset.get(), previewMin, ImVec2(PreviewSize, PreviewSize));

        if (asset)
        {
            if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
                selection.SelectAsset(asset->GetHandle());
            else if (ImGui::GetDragDropPayload() == nullptr)
                DrawPreviewTooltip(*asset);
        }

        ImGui::SetCursorScreenPos(ImVec2(previewMin.x + PreviewSize + style.ItemSpacing.x, previewMin.y));
        ImGui::BeginGroup();
        ImGui::TextDisabled("%s", label);
        DrawAssetInfo(asset.get());
        ImGui::EndGroup();

        const f32 browseWidth = ButtonWidth("Browse");
        const f32 clearWidth = asset ? ButtonWidth("Clear") + style.ItemSpacing.x : 0.0f;
        ImGui::SetCursorScreenPos(ImVec2(end.x - FieldPadding - browseWidth - clearWidth, previewMin.y));

        if (asset)
        {
            if (ImGui::SmallButton("Clear"))
            {
                asset.reset();
                changed = true;
            }
            ImGui::SameLine();
        }

        if (ImGui::SmallButton("Browse"))
            ImGui::OpenPopup(PickerPopupId);

        ImGui::SetCursorScreenPos(start);
        ImGui::Dummy(fieldSize);
        changed |= AcceptTextureDrop(drawList, asset, start, end);

        changed |= DrawTexturePicker(asset);

        ImGui::PopID();
        return changed;
    }

    bool SpriteAssetField(const char* label, Ref<Sprite>& sprite, Selection& selection)
    {
        const ImGuiStyle& style = ImGui::GetStyle();
        ImDrawList& drawList = *ImGui::GetWindowDrawList();
        bool changed = false;

        ImGui::PushID(label);

        const ImVec2 start = ImGui::GetCursorScreenPos();
        const ImVec2 fieldSize{ std::max(ImGui::GetContentRegionAvail().x, 180.0f), PreviewSize + FieldPadding * 2.0f };
        const ImVec2 end{ start.x + fieldSize.x, start.y + fieldSize.y };

        drawList.AddRectFilled(start, end, ImGui::GetColorU32(ImGuiCol_FrameBg), style.FrameRounding);

        const ImVec2 previewMin{ start.x + FieldPadding, start.y + FieldPadding };
        ImGui::SetCursorScreenPos(previewMin);
        ImGui::InvisibleButton("##preview", ImVec2(PreviewSize, PreviewSize));
        DrawSpritePreview(drawList, sprite.get(), previewMin, ImVec2(PreviewSize, PreviewSize));

        if (sprite)
        {
            if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
                selection.SelectAsset(sprite->IsAsset() ? sprite->GetHandle() : sprite->GetTextureAsset()->GetHandle());
            else if (ImGui::GetDragDropPayload() == nullptr && ImGui::BeginItemTooltip())
            {
                const ImVec2 tooltipMin = ImGui::GetCursorScreenPos();
                ImGui::Dummy(ImVec2(TooltipPreviewSize, TooltipPreviewSize));
                DrawSpritePreview(*ImGui::GetWindowDrawList(), sprite.get(), tooltipMin,
                                  ImVec2(TooltipPreviewSize, TooltipPreviewSize));
                ImGui::EndTooltip();
            }
        }

        ImGui::SetCursorScreenPos(ImVec2(previewMin.x + PreviewSize + style.ItemSpacing.x, previewMin.y));
        ImGui::BeginGroup();
        ImGui::TextDisabled("%s", label);
        DrawSpriteInfo(sprite.get());
        ImGui::EndGroup();

        const f32 browseWidth = ButtonWidth("Browse");
        const f32 clearWidth = sprite ? ButtonWidth("Clear") + style.ItemSpacing.x : 0.0f;
        ImGui::SetCursorScreenPos(ImVec2(end.x - FieldPadding - browseWidth - clearWidth, previewMin.y));

        if (sprite)
        {
            if (ImGui::SmallButton("Clear"))
            {
                sprite.reset();
                changed = true;
            }
            ImGui::SameLine();
        }

        if (ImGui::SmallButton("Browse"))
            ImGui::OpenPopup(SpritePickerPopupId);

        ImGui::SetCursorScreenPos(start);
        ImGui::Dummy(fieldSize);
        changed |= AcceptSpriteDrop(drawList, sprite, start, end);

        changed |= DrawSpritePicker(sprite);

        ImGui::PopID();
        return changed;
    }

    void DrawSpriteImage(ImDrawList& drawList, const Sprite& sprite, const ImVec2& min, const ImVec2& max)
    {
        const glm::vec2 pixels = sprite.GetPixelSize();
        if (pixels.x <= 0.0f || pixels.y <= 0.0f) return;

        const ImVec2 bounds(max.x - min.x, max.y - min.y);
        const f32 scale = std::min(bounds.x / pixels.x, bounds.y / pixels.y);
        const ImVec2 size(pixels.x * scale, pixels.y * scale);
        const ImVec2 imageMin(min.x + (bounds.x - size.x) * 0.5f, min.y + (bounds.y - size.y) * 0.5f);

        const glm::vec2 uvMin = sprite.GetUVMin();
        const glm::vec2 uvMax = sprite.GetUVMax();
        UI::DrawImage(drawList, sprite.GetTexture(), imageMin, ImVec2(imageMin.x + size.x, imageMin.y + size.y),
                      IM_COL32_WHITE, ImVec2(uvMin.x, uvMin.y), ImVec2(uvMax.x, uvMax.y));
    }

    std::optional<TileGridPick> TileGrid(const TilesetData& tileset, const std::span<const u32> highlighted,
                                         const f32 thumbnailSize)
    {
        static ImGuiID s_DragGrid = 0;
        static usize s_DragStart = 0;
        static usize s_DragCurrent = 0;

        const ImGuiID gridId = ImGui::GetID("##tileGrid");
        const ImGuiStyle& style = ImGui::GetStyle();
        const usize columns = std::max<usize>(1, static_cast<usize>((ImGui::GetContentRegionAvail().x + style.ItemSpacing.x)
                                                                  / (thumbnailSize + style.ItemSpacing.x)));

        const ImVec2 origin = ImGui::GetCursorScreenPos();
        const ImVec2 pitch{ thumbnailSize + style.ItemSpacing.x, thumbnailSize + style.ItemSpacing.y };
        const bool dragging = s_DragGrid == gridId;

        ImDrawList& drawList = *ImGui::GetWindowDrawList();

        for (usize i = 0; i < tileset.Tiles.size(); ++i)
        {
            const TileData& tile = tileset.Tiles[i];
            if (i % columns != 0)
                ImGui::SameLine();

            ImGui::PushID(static_cast<i32>(tile.Id));

            const ImVec2 min = ImGui::GetCursorScreenPos();
            const ImVec2 max{ min.x + thumbnailSize, min.y + thumbnailSize };
            ImGui::InvisibleButton("##tile", ImVec2(thumbnailSize, thumbnailSize));

            if (ImGui::IsItemActivated())
            {
                s_DragGrid = gridId;
                s_DragStart = i;
                s_DragCurrent = i;
            }

            if (s_DragGrid == gridId && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem))
                s_DragCurrent = i;

            AssetMetadata metadata;
            const bool known = AssetRegistry::TryGetMetadata(tile.Sprite, metadata);
            if (!dragging)
                ImGui::SetItemTooltip("%s", known ? metadata.GetDisplayName().c_str() : "Missing sprite");

            drawList.AddRectFilled(min, max, ImGui::GetColorU32(ImGuiCol_FrameBg), 3.0f);

            if (known)
            {
                const Ref<Sprite> sprite = AssetManager::LoadSprite(tile.Sprite);
                if (sprite->GetTextureAsset()->GetState() == AssetLoadState::Loaded)
                    DrawSpriteImage(drawList, *sprite, ImVec2(min.x + 3.0f, min.y + 3.0f), ImVec2(max.x - 3.0f, max.y - 3.0f));
            }

            if (tile.Collision == TileCollision::Full)
                drawList.AddTriangleFilled(ImVec2(max.x - 10.0f, max.y), max, ImVec2(max.x, max.y - 10.0f),
                                           ImGui::GetColorU32(ImGuiCol_PlotHistogram));

            if (std::ranges::find(highlighted, tile.Id) != highlighted.end())
                drawList.AddRect(min, max, ImGui::GetColorU32(ImGuiCol_NavHighlight), 3.0f, 0, 2.0f);

            ImGui::PopID();
        }

        std::optional<TileGridPick> picked;
        if (s_DragGrid == gridId)
        {
            const usize firstColumn = std::min(s_DragStart % columns, s_DragCurrent % columns);
            const usize lastColumn = std::max(s_DragStart % columns, s_DragCurrent % columns);
            const usize firstRow = std::min(s_DragStart / columns, s_DragCurrent / columns);
            const usize lastRow = std::max(s_DragStart / columns, s_DragCurrent / columns);

            const ImVec2 min{ origin.x + static_cast<f32>(firstColumn) * pitch.x - 2.0f,
                              origin.y + static_cast<f32>(firstRow) * pitch.y - 2.0f };
            const ImVec2 max{ origin.x + static_cast<f32>(lastColumn) * pitch.x + thumbnailSize + 2.0f,
                              origin.y + static_cast<f32>(lastRow) * pitch.y + thumbnailSize + 2.0f };
            drawList.AddRect(min, max, ImGui::GetColorU32(ImGuiCol_DragDropTarget), 4.0f, 0, 2.0f);

            if (ImGui::IsMouseReleased(ImGuiMouseButton_Left))
            {
                picked = TileGridPick{ s_DragStart, s_DragCurrent, columns };
                s_DragGrid = 0;
            }
        }

        return picked;
    }

    bool AssetReferenceField(const char* label, const AssetType type, UUID& handle,
                             Selection& selection, const char* noneText)
    {
        bool changed = false;
        ImGui::PushID(label);

        const bool hasAsset = handle.IsSet();
        AssetMetadata metadata;
        const bool known = hasAsset && AssetRegistry::TryGetMetadata(handle, metadata);

        const std::string text = !hasAsset ? std::string(noneText) : known ? AssetLabel(metadata) : "Missing asset";
        const std::string buttonLabel = text + "###field";

        ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.0f, 0.5f));
        {
            const ScopedStyleColor missingColor(ImGuiCol_Text, ErrorColor, hasAsset && !known);

            if (ImGui::Button(buttonLabel.c_str(), ImVec2(ImGui::CalcItemWidth(), 0.0f)))
                ImGui::OpenPopup(AssetPickerPopupId);
        }
        ImGui::PopStyleVar();

        if (known)
            ImGui::SetItemTooltip("Assets/%s", ToGenericUtf8(metadata.Path).c_str());

        if (ImGui::BeginDragDropTarget())
        {
            const std::optional<AssetPayload> dragged = ReadAssetPayload(ImGui::GetDragDropPayload());
            if (dragged && dragged->Type == type && ImGui::AcceptDragDropPayload(AssetPayloadType))
            {
                handle = UUID(dragged->Handle);
                changed = true;
            }
            ImGui::EndDragDropTarget();
        }

        if (ImGui::BeginPopupContextItem("##fieldMenu"))
        {
            if (ImGui::MenuItem("Select Asset", nullptr, false, known))
                selection.SelectAsset(handle);

            if (ImGui::MenuItem("Clear", nullptr, false, hasAsset))
            {
                handle = UUID(0);
                changed = true;
            }
            ImGui::EndPopup();
        }

        changed |= DrawAssetPicker(type, handle);

        ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
        ImGui::TextUnformatted(label);

        ImGui::PopID();
        return changed;
    }

    bool EntityReferenceField(const char* label, EntityRef& reference, Scene& scene)
    {
        bool changed = false;
        ImGui::PushID(label);

        const bool wantsComponent = !reference.Component.empty();
        const std::string_view typeLabel = wantsComponent ? ComponentTypeLabel(reference.Component) : std::string_view{};

        const auto accepts = [&](const Entity entity)
        {
            return !wantsComponent || HasComponentType(entity, reference.Component);
        };

        const Entity target = reference.IsSet() ? scene.FindEntityByUUID(reference.Id) : Entity{};
        const bool missing = reference.IsSet() && !target.IsValid();
        const bool lacksComponent = target.IsValid() && !accepts(target);

        std::string preview;
        if (!reference.IsSet())
            preview = wantsComponent ? std::format("None ({})", typeLabel) : "None";
        else if (missing)
            preview = "Missing entity";
        else if (lacksComponent)
            preview = std::format("{} (no {})", target.GetTag(), typeLabel);
        else
            preview = wantsComponent ? std::format("{} ({})", target.GetTag(), typeLabel) : target.GetTag();

        const bool error = missing || lacksComponent;

        bool open = false;
        {
            const ScopedStyleColor errorColor(ImGuiCol_Text, ErrorColor, error);
            open = ImGui::BeginCombo(label, preview.c_str());
        }

        if (open)
        {
            if (ImGui::Selectable("None", !reference.IsSet()) && reference.IsSet())
            {
                reference.Id = UUID(0);
                changed = true;
            }

            scene.Each<TagComponent>([&](const Entity entity, const TagComponent& tag)
            {
                if (!accepts(entity)) return;

                EditorUI::PushID(entity.GetUUID());

                const bool selected = target == entity;
                if (ImGui::Selectable(tag.Tag.c_str(), selected) && !selected)
                {
                    reference.Id = entity.GetUUID();
                    changed = true;
                }

                ImGui::PopID();
            });

            ImGui::EndCombo();
        }

        if (ImGui::BeginDragDropTarget())
        {
            const ImGuiPayload* peek = ImGui::GetDragDropPayload();
            if (peek != nullptr && peek->IsDataType(EntityPayloadType) && peek->DataSize == static_cast<i32>(sizeof(u64)))
            {
                u64 id = 0;
                std::memcpy(&id, peek->Data, sizeof(id));

                const Entity dragged = scene.FindEntityByUUID(UUID(id));
                if (dragged.IsValid() && accepts(dragged) && ImGui::AcceptDragDropPayload(EntityPayloadType))
                {
                    reference.Id = UUID(id);
                    changed = true;
                }
            }
            ImGui::EndDragDropTarget();
        }

        if (lacksComponent)
        {
            ImGui::SetItemTooltip("'%s' has no %.*s anymore", target.GetTag().c_str(),
                                  static_cast<int>(typeLabel.size()), typeLabel.data());
        }

        ImGui::PopID();
        return changed;
    }

    bool IconButton(const char* id, const Ref<Texture2D>& icon, const bool active)
    {
        const f32 size = ImGui::GetTextLineHeight();

        if (active)
            ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));

        const bool pressed = UI::ImageButton(id, icon, ImVec2(size, size), ImGui::GetStyleColorVec4(ImGuiCol_Text));

        if (active)
            ImGui::PopStyleColor();

        return pressed;
    }

    bool EnumCombo(const char* label, const std::string_view enumName, i32& value)
    {
        const ScriptEnum* scriptEnum = ScriptAPI::Get().FindEnum(enumName);
        if (scriptEnum == nullptr)
            return ImGui::DragInt(label, &value);

        const ScriptEnumValue* current = scriptEnum->Find(value);
        const std::string preview = current != nullptr ? NicifyString(current->Name)
                                                       : std::format("Invalid ({})", value);

        bool changed = false;
        if (ImGui::BeginCombo(label, preview.c_str(), ImGuiComboFlags_HeightLarge))
        {
            for (usize i = 0; i < scriptEnum->Values.size(); ++i)
            {
                const ScriptEnumValue& entry = scriptEnum->Values[i];
                const bool selected = entry.Value == value;

                ImGui::PushID(static_cast<i32>(i));
                if (ImGui::Selectable(NicifyString(entry.Name).c_str(), selected) && !selected)
                {
                    value = entry.Value;
                    changed = true;
                }
                ImGui::PopID();

                if (selected)
                    ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
        return changed;
    }
}
