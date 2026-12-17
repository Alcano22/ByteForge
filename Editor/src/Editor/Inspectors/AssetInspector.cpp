#include "Editor/Inspectors/AssetInspector.h"
#include "Editor/Inspectors/ScriptInspector.h"
#include "Editor/Inspectors/TextureSettingsEditor.h"
#include "Editor/Inspectors/ParticleSystemInspector.h"
#include "Editor/EditorContext.h"
#include "Editor/EditorWidgets.h"
#include "Editor/Panels/AnimationClipPanel.h"
#include "Editor/Panels/InputActionsPanel.h"
#include "Editor/Panels/SpriteEditorPanel.h"
#include "Editor/Panels/TilePalettePanel.h"
#include "Editor/Commands/EnvironmentCommand.h"
#include "Editor/AssetPayload.h"

#include <Engine/Core/Log.h>
#include <Engine/Assets/AssetMetadata.h>
#include <Engine/Assets/AssetRegistry.h>
#include <Engine/Assets/AssetManager.h>
#include <Engine/Assets/AssetType.h>
#include <Engine/Assets/Tileset.h>
#include <Engine/Assets/Model.h>
#include <Engine/ImGui/ImGuiWidgets.h>
#include <Engine/Scripting/Visual/GraphSchema.h>
#include <Engine/Scripting/Visual/ScriptGraphSerializer.h>

#include <glm/gtc/type_ptr.hpp>

#include <imgui.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <array>
#include <cfloat>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace ByteForge::EditorUI
{
    namespace
    {
        void DrawTextureAssetInspector(const AssetMetadata& metadata, EditorContext& context)
        {
            static UUID s_Handle{ 0 };
            static TextureAssetSettings s_Settings;

            if (s_Handle != metadata.Handle || !ImGui::IsAnyItemActive())
            {
                const TextureAssetSettings* stored = metadata.GetSettings<TextureAssetSettings>();
                s_Handle = metadata.Handle;
                s_Settings = stored != nullptr ? *stored : TextureAssetSettings{};
            }

            TextureAssetSettings& settings = s_Settings;
            bool apply = EnumCombo<TextureType>("Texture Type", settings.Type, magic_enum::enum_values<TextureType>());
            ImGui::SetItemTooltip("Normal Map loads the texture as linear data, as normal maps need");
            apply |= EditTextureSettings(settings.Sampling, settings.Type == TextureType::NormalMap);

            ImGui::SeparatorText("Sprite");

            if (ImGui::Button("Open Sprite Editor"))
                context.Open<SpriteEditorPanel>().OpenTexture(metadata.Handle);

            ImGui::DragFloat("Pixels Per Unit", &settings.PixelsPerUnit, 0.5f, 0.01f, 10000.0f, "%.2f",
                             ImGuiSliderFlags_AlwaysClamp);
            apply |= ImGui::IsItemDeactivatedAfterEdit();
            ImGui::SetItemTooltip("How many texture pixels make one world unit");

            if (settings.Mode == SpriteMode::Single)
            {
                ImGui::DragFloat2("Pivot", &settings.Pivot.x, 0.01f, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                apply |= ImGui::IsItemDeactivatedAfterEdit();
                ImGui::SetItemTooltip("Point of the sprite that sits on the entity position, (0, 0) is the bottom left");
            } else
                ImGui::TextDisabled("%zu sprites, each with its own pivot", settings.Sprites.size());

            if (apply)
                EditorContext::ApplyTextureSettings(metadata.Handle, settings);
        }

        void DrawSpriteInspector(const AssetMetadata& metadata, EditorContext& context)
        {
            const Ref<Sprite> sprite = AssetManager::LoadSprite(metadata.Handle);

            ImGui::TextDisabled("Part of %s", ToUtf8(metadata.Path.filename()).c_str());

            const glm::vec2 pixels = sprite->GetPixelSize();
            const glm::vec2 units = sprite->GetWorldSize();
            ImGui::Text("%.0f x %.0f px, %.2f x %.2f units", pixels.x, pixels.y, units.x, units.y);
            ImGui::Text("Pivot %.2f, %.2f", sprite->GetPivot().x, sprite->GetPivot().y);

            ImGui::Spacing();
            if (ImGui::Button("Open in Sprite Editor"))
                context.Open<SpriteEditorPanel>().OpenTexture(metadata.Parent, metadata.Handle);
        }

        void DrawTilesetInspector(const AssetMetadata& metadata, EditorContext& context)
        {
            constexpr std::array TileCollisions{ TileCollision::None, TileCollision::Full };

            static UUID s_Tileset{ 0 };
            static std::optional<u32> s_SelectedTile;
            if (s_Tileset != metadata.Handle)
            {
                s_Tileset = metadata.Handle;
                s_SelectedTile.reset();
            }

            TilesetData data = AssetManager::Load<TilesetAsset>(metadata.Handle)->GetData();
            bool changed = false;

            ImGui::TextDisabled("%zu tiles", data.Tiles.size());

            ImGui::Button("Drop a sprite sheet or sprites here", ImVec2(-1.0f, ImGui::GetFrameHeight() * 2.0f));
            if (ImGui::BeginDragDropTarget())
            {
                const std::optional<AssetPayload> dragged = ReadAssetPayload(ImGui::GetDragDropPayload());
                const bool usable = dragged && (dragged->Type == AssetType::Sprite ||
                                                dragged->Type == AssetType::Texture2D);

                if (usable && ImGui::AcceptDragDropPayload(AssetPayloadType) != nullptr)
                {
                    const std::vector<UUID> sprites = dragged->Type == AssetType::Sprite
                                                    ? std::vector{ UUID(dragged->Handle) }
                                                    : AssetRegistry::GetSubAssets(UUID(dragged->Handle));

                    usize added = 0;
                    for (const UUID sprite : sprites)
                    {
                        if (ContainsSprite(data, sprite)) continue;

                        AddTile(data, sprite);
                        ++added;
                    }

                    if (added == 0)
                        APP_INFO("These sprites already are tiles of '{}'", ToUtf8(metadata.Path.stem()));
                    changed = added > 0;
                }
                ImGui::EndDragDropTarget();
            }

            const std::array<u32, 1> highlighted{ s_SelectedTile.value_or(0) };
            if (const std::optional<EditorUI::TileGridPick> pick = EditorUI::TileGrid(data, highlighted))
                s_SelectedTile = data.Tiles[pick->Last].Id;

            if (ImGui::Button("Open in Tile Palette"))
                context.Open<TilePalettePanel>().ShowTileset(metadata.Handle);

            const auto selected = s_SelectedTile
                                ? std::ranges::find(data.Tiles, *s_SelectedTile, &TileData::Id)
                                : data.Tiles.end();
            if (selected != data.Tiles.end())
            {
                ImGui::SeparatorText(std::format("Tile {}", selected->Id).c_str());

                AssetMetadata spriteMetadata;
                const bool known = AssetRegistry::TryGetMetadata(selected->Sprite, spriteMetadata);
                ImGui::TextDisabled("%s", known ? std::format("{} in {}", spriteMetadata.GetDisplayName(),
                                                              ToUtf8(spriteMetadata.Path.filename())).c_str()
                                                : "Missing sprite");

                TileCollision collision = selected->Collision;
                if (EditorUI::EnumCombo("Collision", collision, std::span<const TileCollision>(TileCollisions)))
                {
                    selected->Collision = collision;
                    changed = true;
                }
                ImGui::SetItemTooltip("Used by a Tilemap Collider 2D: Full fills the cell, None lets everything pass");

                if (ImGui::Button("Remove Tile"))
                {
                    const u32 id = selected->Id;
                    std::erase_if(data.Tiles, [id](const TileData& tile) { return tile.Id == id; });
                    s_SelectedTile.reset();
                    changed = true;
                }
                ImGui::SetItemTooltip("Cells that use it in tilemaps become empty, its id is never reused");
            } else if (!data.Tiles.empty())
                ImGui::TextDisabled("Select a tile to edit it");

            if (changed)
            {
                AssetManager::Set<TilesetAsset>(metadata.Handle, std::move(data));
                AssetManager::Save<TilesetAsset>(metadata.Handle);
            }
        }

        void DrawFontInspector(const AssetMetadata& metadata)
        {
            const Ref<FontAsset> asset = AssetManager::LoadFont(metadata.Handle);

            switch (asset->GetState())
            {
                case AssetLoadState::Loading:
                    ImGui::TextDisabled("Generating the glyph atlas...");
                    return;
                case AssetLoadState::Failed:
                    ErrorTextWrapped("This font could not be loaded, see the console");
                    return;
                case AssetLoadState::Loaded:
                    break;
            }

            const Font& font = *asset->GetFont();
            const FontMetrics& metrics = font.GetMetrics();
            const Ref<Texture2D>& atlas = font.GetAtlas();

            ImGui::Text("%zu glyphs, %zu kerning pairs", font.GetGlyphCount(), font.GetKerningPairCount());
            ImGui::Text("Atlas %u x %u, %.0f px per em, range %.0f px", atlas->GetWidth(), atlas->GetHeight(),
                        font.GetGlyphSize(), font.GetDistanceRange());
            ImGui::Text("Ascender %.3f, descender %.3f, line height %.3f em",
                        metrics.Ascender, metrics.Descender, metrics.LineHeight);
        }

        void DrawPhysicsMaterial2DInspector(const AssetMetadata& metadata)
        {
            PhysicsMaterial2D material = AssetManager::Load<PhysicsMaterial2DAsset>(metadata.Handle)->GetData();

            bool changed = ImGui::DragFloat("Friction", &material.Friction, 0.01f, 0.0f, FLT_MAX, "%.2f");
            bool committed = ImGui::IsItemDeactivatedAfterEdit();

            changed |= ImGui::DragFloat("Bounciness", &material.Bounciness, 0.01f, 0.0f, 1.0f, "%.2f");
            committed |= ImGui::IsItemDeactivatedAfterEdit();

            if (changed)
                AssetManager::Set<PhysicsMaterial2DAsset>(metadata.Handle, material);
            if (committed)
                AssetManager::Save<PhysicsMaterial2DAsset>(metadata.Handle);
        }

        void DrawPhysicsMaterial3DInspector(const AssetMetadata& metadata)
        {
            PhysicsMaterial3D material = AssetManager::Load<PhysicsMaterial3DAsset>(metadata.Handle)->GetData();

            bool changed = ImGui::DragFloat("Friction", &material.Friction, 0.01f, 0.0f, FLT_MAX, "%.2f");
            bool committed = ImGui::IsItemDeactivatedAfterEdit();

            changed |= ImGui::DragFloat("Bounciness", &material.Bounciness, 0.01f, 0.0f, 1.0f, "%.2f");
            committed |= ImGui::IsItemDeactivatedAfterEdit();

            constexpr const char* combineTooltip =
                "How this value combines with the other material on contact. If the two disagree, the stronger "
                "rule wins: Average < Minimum < Multiply < Maximum";

            if (EditorUI::EnumCombo<PhysicsCombine>("Friction Combine", material.FrictionCombine,
                                                    magic_enum::enum_values<PhysicsCombine>()))
                changed = committed = true;
            ImGui::SetItemTooltip("%s", combineTooltip);

            if (EditorUI::EnumCombo<PhysicsCombine>("Bounce Combine", material.BounceCombine,
                                                    magic_enum::enum_values<PhysicsCombine>()))
                changed = committed = true;
            ImGui::SetItemTooltip("%s", combineTooltip);

            if (changed)
                AssetManager::Set<PhysicsMaterial3DAsset>(metadata.Handle, material);
            if (committed)
                AssetManager::Save<PhysicsMaterial3DAsset>(metadata.Handle);
        }

        void DrawAudioClipInspector(const AssetMetadata& metadata)
        {
            const AudioClipSettings* stored = metadata.GetSettings<AudioClipSettings>();
            AudioClipSettings settings = stored != nullptr ? *stored : AudioClipSettings{};

            if (ImGui::Checkbox("Stream", &settings.Stream))
                AssetRegistry::SetSettings(metadata.Handle, settings);
            ImGui::SetItemTooltip("Decode while playing instead of loading the whole clip (use for music)");
        }

        void DrawScriptGraphInspector(const AssetMetadata& metadata)
        {
            static u64 s_Handle = 0;
            static Result<ScriptGraph> s_Graph = Unexpected(std::string());
            static std::vector<GraphDiagnostic> s_Diagnostics;

            const bool reload = ImGui::Button("Reload");
            if (reload || s_Handle != static_cast<u64>(metadata.Handle))
            {
                s_Handle = metadata.Handle;
                s_Graph = LoadScriptGraph(AssetRegistry::Resolve(metadata.Handle));
                s_Diagnostics = s_Graph ? ValidateGraph(*s_Graph) : std::vector<GraphDiagnostic>{};
            }

            if (!s_Graph)
            {
                ErrorText("Cannot load: %s", s_Graph.error().c_str());
                return;
            }

            ImGui::Text("%zu nodes, %zu links, %zu variables", s_Graph->GetNodes().size(),
                        s_Graph->GetLinks().size(), s_Graph->GetVariables().size());

            if (s_Diagnostics.empty())
            {
                ImGui::TextDisabled("No problems");
                return;
            }

            for (const GraphDiagnostic& diagnostic : s_Diagnostics)
            {
                const GraphNode* node = s_Graph->FindNode(diagnostic.Node);
                const std::string where = node != nullptr ? DescribeNode(*s_Graph, *node).Title : "Graph";
                const ImVec4 color = diagnostic.Severity == GraphSeverity::Error ? ErrorColor
                                                                                 : ImVec4(1.0f, 0.8f, 0.3f, 1.0f);
                ImGui::TextColored(color, "%s: %s", where.c_str(), diagnostic.Message.c_str());
            }
        }

        void DrawAnimationClipInspector(const AssetMetadata& metadata, EditorContext& context)
        {
            const Ref<AnimationClipAsset> clip = AssetManager::Load<AnimationClipAsset>(metadata.Handle);
            const AnimationClipData& data = clip->GetData();

            ImGui::Text("%u frames at %.1f FPS (%.2f s)", clip->GetFrameCount(), data.FramesPerSecond, clip->GetDuration());
            ImGui::Text("Loop mode: %s", std::string(magic_enum::enum_name(data.LoopMode)).c_str());

            ImGui::Spacing();
            if (ImGui::Button("Edit"))
                context.Open<AnimationClipPanel>().OpenClip(metadata.Handle);
            ImGui::TextDisabled("or double-click it in the Assets panel");
        }

        void DrawInputActionsInspector(const AssetMetadata& metadata, EditorContext& context)
        {
            const InputActionsData& data = AssetManager::Load<InputActionsAsset>(metadata.Handle)->GetData();

            usize actionCount = 0;
            for (const InputActionMapData& map : data.Maps)
                actionCount += map.Actions.size();

            ImGui::Text("%zu action maps, %zu actions", data.Maps.size(), actionCount);
            for (const InputActionMapData& map : data.Maps)
                ImGui::BulletText("%s (%zu)", map.Name.c_str(), map.Actions.size());

            ImGui::Spacing();
            if (ImGui::Button("Edit"))
                context.Open<InputActionsPanel>().OpenAsset(metadata.Handle);
            ImGui::TextDisabled("or double-click it in the Assets panel");
        }

        std::optional<UUID> s_UnsavedMaterial;

        void SaveUnsavedMaterial()
        {
            if (const std::optional<UUID> handle = std::exchange(s_UnsavedMaterial, std::nullopt))
                AssetManager::Save<MaterialAsset>(*handle);
        }

        void DisabledTextWrapped(const std::string_view text)
        {
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextDisabled("%.*s", static_cast<int>(text.size()), text.data());
            ImGui::PopTextWrapPos();
        }

        std::string ShaderDisplayName(const UUID handle)
        {
            if (const BuiltInShader* builtIn = FindBuiltInShader(handle))
                return std::string(builtIn->DisplayName);

            AssetMetadata metadata;
            if (AssetRegistry::TryGetMetadata(handle, metadata))
                return ToUtf8(metadata.Path.stem());

            return handle.IsSet() ? std::format("Missing ({:016x})", static_cast<u64>(handle)) : std::string("None");
        }

        bool DrawShaderPicker(MaterialData& data)
        {
            const std::string preview = ShaderDisplayName(data.Shader);
            if (!ImGui::BeginCombo("Shader", preview.c_str()))
                return false;

            bool changed = false;
            const auto option = [&](const UUID handle, const std::string& name, const std::string_view tooltip)
            {
                const bool selected = handle == data.Shader;
                if (ImGui::Selectable(name.c_str(), selected) && !selected)
                {
                    data.Shader = handle;
                    changed = true;
                }

                if (!tooltip.empty())
                    ImGui::SetItemTooltip("%.*s", static_cast<int>(tooltip.size()), tooltip.data());

                if (selected)
                    ImGui::SetItemDefaultFocus();
            };

            const std::vector<AssetMetadata> projectShaders = AssetRegistry::GetAssetsOfType(AssetType::Shader);

            for (const ShaderDomain domain : { ShaderDomain::Sprite, ShaderDomain::Mesh })
            {
                ImGui::SeparatorText(std::string(magic_enum::enum_name(domain)).c_str());

                for (const BuiltInShader& shader : GetBuiltInShaders())
                {
                    if (shader.Domain == domain)
                        option(shader.Handle, std::string(shader.DisplayName), shader.Description);
                }

                for (const AssetMetadata& metadata : projectShaders)
                {
                    if (AssetManager::LoadShader(metadata.Handle)->GetDomain() != domain) continue;

                    const std::string path = ToGenericUtf8(metadata.Path);
                    ImGui::PushID(path.c_str());
                    option(metadata.Handle, ToUtf8(metadata.Path.stem()), path);
                    ImGui::PopID();
                }
            }

            ImGui::EndCombo();
            return changed;
        }

        void DrawNormalMapCheck(const UUID texture)
        {
            AssetMetadata metadata;
            if (!texture.IsSet() || !AssetRegistry::TryGetMetadata(texture, metadata)) return;

            const TextureAssetSettings* settings = metadata.GetSettings<TextureAssetSettings>();
            if (settings != nullptr && settings->Type == TextureType::NormalMap) return;

            ErrorTextWrapped("This texture is not marked as a normal map, so it loads as sRGB color.");
            if (ImGui::SmallButton("Mark as Normal Map"))
            {
                TextureAssetSettings fixedSettings = settings != nullptr ? *settings : TextureAssetSettings{};
                fixedSettings.Type = TextureType::NormalMap;
                EditorContext::ApplyTextureSettings(texture, fixedSettings);
            }
        }

        bool DrawMaterialProperty(const ShaderProperty& property, MaterialValue& value, EditorContext& context)
        {
            const char* label = property.DisplayName.c_str();
            bool changed = false;

            switch (property.Type)
            {
                case ShaderPropertyType::Float:
                {
                    f32& number = std::get<f32>(value);
                    changed = property.Range ? ImGui::SliderFloat(label, &number, property.Range->x, property.Range->y)
                                             : ImGui::DragFloat(label, &number, 0.01f);
                    break;
                }
                case ShaderPropertyType::Int:
                {
                    i32& number = std::get<i32>(value);
                    if (property.IsToggle)
                    {
                        bool enabled = number != 0;
                        changed = ImGui::Checkbox(label, &enabled);
                        if (changed)
                            number = enabled ? 1 : 0;
                    } else
                    {
                        changed = property.Range
                                ? ImGui::SliderInt(label, &number, static_cast<i32>(property.Range->x),
                                                   static_cast<i32>(property.Range->y))
                                : ImGui::DragInt(label, &number);
                    }
                    break;
                }
                case ShaderPropertyType::Vector2:
                    changed = ImGui::DragFloat2(label, glm::value_ptr(std::get<glm::vec2>(value)), 0.01f);
                    break;
                case ShaderPropertyType::Vector3:
                    changed = ImGui::DragFloat3(label, glm::value_ptr(std::get<glm::vec3>(value)), 0.01f);
                    break;
                case ShaderPropertyType::Vector4:
                    changed = ImGui::DragFloat4(label, glm::value_ptr(std::get<glm::vec4>(value)), 0.01f);
                    break;
                case ShaderPropertyType::Color:
                {
                    f32* color = glm::value_ptr(std::get<glm::vec4>(value));
                    changed = property.HasAlpha ? ImGui::ColorEdit4(label, color) : ImGui::ColorEdit3(label, color);
                    break;
                }
                case ShaderPropertyType::Texture:
                {
                    UUID& handle = std::get<MaterialTexture>(value).Handle;
                    changed = AssetReferenceField(label, AssetType::Texture2D, handle, context.SelectionContext,
                                                  property.IsNormalMap ? "Flat" : "White");
                    if (!property.Tooltip.empty())
                        ImGui::SetItemTooltip("%s", property.Tooltip.c_str());
                    if (property.IsNormalMap)
                        DrawNormalMapCheck(handle);
                    return changed;
                }
            }

            if (!property.Tooltip.empty())
                ImGui::SetItemTooltip("%s", property.Tooltip.c_str());

            return changed;
        }

        bool ResetMenu(const char* id, const bool enabled)
        {
            if (!enabled || !ImGui::BeginPopupContextItem(id))
                return false;

            const bool picked = ImGui::MenuItem("Reset to Default");
            ImGui::EndPopup();
            return picked;
        }

        bool DrawTextureTransform(const ShaderProperty& transform, const ShaderProperty& texture, MaterialData& data)
        {
            const bool stored = data.Parameters.contains(transform.Name);
            const bool hasTexture = std::get<MaterialTexture>(ResolveMaterialValue(data, texture)).Handle.IsSet();
            if (!stored && !hasTexture)
                return false;

            const glm::vec4 packed = std::get<glm::vec4>(ResolveMaterialValue(data, transform));
            glm::vec2 tiling(packed.x, packed.y);
            glm::vec2 offset(packed.z, packed.w);

            ImGui::PushID(transform.Name.c_str());
            ImGui::Indent();

            bool edited = ImGui::DragFloat2("Tiling", glm::value_ptr(tiling), 0.01f);
            ImGui::SetItemTooltip("How often this map repeats, on top of the material's Tiling");
            bool reset = ResetMenu("##ResetTiling", stored);

            edited |= ImGui::DragFloat2("Offset", glm::value_ptr(offset), 0.01f);
            ImGui::SetItemTooltip("Shifts this map, on top of the material's Offset; 1 is one full texture");
            reset |= ResetMenu("##ResetOffset", stored);

            ImGui::Unindent();
            ImGui::PopID();

            if (reset)
            {
                data.Parameters.erase(transform.Name);
                return true;
            }
            if (!edited)
                return false;

            data.Parameters.insert_or_assign(transform.Name, MaterialValue{ glm::vec4(tiling, offset) });
            return true;
        }

        void DrawMaterialInspector(const AssetMetadata& metadata, EditorContext& context)
        {
            MaterialData data = AssetManager::Load<MaterialAsset>(metadata.Handle)->GetData();
            bool changed = DrawShaderPicker(data);

            const Ref<ShaderAsset> shader = data.Shader.IsSet() ? AssetManager::LoadShader(data.Shader) : nullptr;
            const bool usable = shader && shader->GetProgram() && shader->GetDomain() != ShaderDomain::None;

            if (const BuiltInShader* builtIn = FindBuiltInShader(data.Shader))
                DisabledTextWrapped(builtIn->Description);

            if (!shader)
                ErrorTextWrapped("No shader, objects with this material are drawn magenta.");
            else if (shader->GetState() == ShaderAssetState::Include)
                ErrorTextWrapped("This is an include file, not a shader. Objects with this material are drawn magenta.");
            else if (!shader->GetProgram())
            {
                ErrorTextWrapped("The shader cannot be used, objects with this material are drawn magenta:");
                ImGui::TextWrapped("%s", shader->GetError().c_str());
            } else if (shader->GetState() == ShaderAssetState::Failed)
                ErrorTextWrapped("The shader's last change does not compile, the previous version is used.");

            if (usable && shader->GetDomain() == ShaderDomain::Mesh)
            {
                changed |= ImGui::Checkbox("Double Sided", &data.DoubleSided);
                ImGui::SetItemTooltip("Also draws the back faces, lit from their own side; "
                                      "for leaves, cloth and thin walls");

                changed |= EditorUI::EnumCombo<SurfaceType>("Surface", data.Surface,
                                                            magic_enum::enum_values<SurfaceType>());
                ImGui::SetItemTooltip("Transparent surfaces are drawn after everything opaque, farthest first, "
                                      "and blend with what is behind them");

                if (data.Surface == SurfaceType::Transparent)
                {
                    changed |= EditorUI::EnumCombo<TransparencyMode>("Blend", data.Transparency,
                                                                     magic_enum::enum_values<TransparencyMode>());
                    ImGui::SetItemTooltip("Alpha: everything fades with alpha\n"
                                          "Premultiplied: only the color fades, reflections stay, like glass\n"
                                          "Additive: adds light, for fire, lasers and force fields\n"
                                          "Multiply: tints what is behind, like colored glass");

                    changed |= ImGui::Checkbox("Cast Shadows##Transparent", &data.TransparentShadows);
                    ImGui::SetItemTooltip("Casts a shadow where the surface is at least half opaque");
                }
            }

            if (usable)
            {
                const std::vector<ShaderProperty>& properties = shader->GetProperties();
                if (!properties.empty())
                    ImGui::SeparatorText("Properties");

                for (const ShaderProperty& property : properties)
                {
                    if (!property.TransformsTexture.empty()) continue;

                    ImGui::PushID(property.Name.c_str());

                    MaterialValue value = ResolveMaterialValue(data, property);
                    if (DrawMaterialProperty(property, value, context))
                    {
                        data.Parameters.insert_or_assign(property.Name, std::move(value));
                        changed = true;
                    }

                    if (data.Parameters.contains(property.Name) && ImGui::BeginPopupContextItem("##Reset"))
                    {
                        if (ImGui::MenuItem("Reset to Default"))
                        {
                            data.Parameters.erase(property.Name);
                            changed = true;
                        }
                        ImGui::EndPopup();
                    }

                    ImGui::PopID();

                    if (property.Type == ShaderPropertyType::Texture)
                    {
                        const auto transform = std::ranges::find(properties, property.Name,
                                                                 &ShaderProperty::TransformsTexture);
                        if (transform != properties.end())
                            changed |= DrawTextureTransform(*transform, property, data);
                    }
                }

                const std::vector<std::string> unused = FindUnusedMaterialValues(data, properties);
                if (!unused.empty())
                {
                    ImGui::Spacing();
                    ImGui::TextDisabled("%zu stored value(s) this shader does not use", unused.size());

                    std::string names;
                    for (const std::string& name : unused)
                        names += (names.empty() ? "" : ", ") + name;
                    ImGui::SetItemTooltip("%s", names.c_str());

                    if (ImGui::SmallButton("Remove Unused Values"))
                    {
                        for (const std::string& name : unused)
                            data.Parameters.erase(name);
                        changed = true;
                    }
                }
            }

            if (changed)
            {
                AssetManager::Set<MaterialAsset>(metadata.Handle, std::move(data));
                s_UnsavedMaterial = metadata.Handle;
            }

            if (!ImGui::IsAnyItemActive())
                SaveUnsavedMaterial();
        }

        void DrawRenderPipelineInspector(const AssetMetadata& metadata)
        {
            RenderPipelineData pipeline = AssetManager::Load<RenderPipelineAsset>(metadata.Handle)->GetData();
            ShadowSettings& shadows = pipeline.Shadows.Quality;

            bool changed = false;
            bool committed = false;

            const auto toggle = [&](const char* label, bool& value, const char* tooltip)
            {
                if (ImGui::Checkbox(label, &value))
                    changed = committed = true;
                ImGui::SetItemTooltip("%s", tooltip);
            };

            const auto resolutionCombo = [&](const char* label, u32& value, const std::span<const u32> options,
                                             const char* tooltip)
            {
                const std::string preview = std::to_string(value);
                if (ImGui::BeginCombo(label, preview.c_str()))
                {
                    for (const u32 option : options)
                    {
                        if (ImGui::Selectable(std::to_string(option).c_str(), option == value) && option != value)
                        {
                            value = option;
                            changed = committed = true;
                        }
                    }
                    ImGui::EndCombo();
                }
                ImGui::SetItemTooltip("%s", tooltip);
            };

            ImGui::SeparatorText("Shadows");

            toggle("Sun Shadows", pipeline.Shadows.Sun, "Directional lights may cast shadows");
            ImGui::BeginDisabled(!pipeline.Shadows.Sun);
            {
                changed |= ImGui::DragFloat("Distance", &shadows.Distance, 0.5f, ShadowSettings::MinDistance,
                                            ShadowSettings::MaxDistance, "%.1f m", ImGuiSliderFlags_AlwaysClamp);
                committed |= ImGui::IsItemDeactivatedAfterEdit();
                ImGui::SetItemTooltip("How far from the camera sun shadows are drawn; shorter is sharper");

                auto cascades = static_cast<i32>(shadows.CascadeCount);
                if (ImGui::SliderInt("Cascades", &cascades, 1, static_cast<i32>(ShadowSettings::MaxCascades), "%d",
                                     ImGuiSliderFlags_AlwaysClamp))
                {
                    shadows.CascadeCount = static_cast<u32>(cascades);
                    changed = true;
                }
                committed |= ImGui::IsItemDeactivatedAfterEdit();
                ImGui::SetItemTooltip("More cascades keep shadows sharp near and far, each costs a pass");

                constexpr std::array<u32, 5> sunResolutions{ 512, 1024, 2048, 4096, 8192 };
                resolutionCombo("Resolution", shadows.Resolution, sunResolutions, "Size of each sun shadow cascade");
            }
            ImGui::EndDisabled();

            toggle("Light Shadows", pipeline.Shadows.LocalLights, "Spot and point lights may cast shadows");
            ImGui::BeginDisabled(!pipeline.Shadows.LocalLights);
            {
                constexpr std::array<u32, 4> atlasResolutions{ 1024, 2048, 4096, 8192 };
                resolutionCombo("Light Atlas", shadows.LocalResolution, atlasResolutions,
                                "Size of the atlas that spot and point light shadows share");
            }
            ImGui::EndDisabled();

            ImGui::SeparatorText("Ambient Occlusion");

            toggle("Ambient Occlusion", pipeline.AmbientOcclusion.Enabled,
                   "Scenes may use ambient occlusion; off skips the depth prepass and AO entirely");
            ImGui::BeginDisabled(!pipeline.AmbientOcclusion.Enabled);
            toggle("Half Resolution", pipeline.AmbientOcclusion.HalfResolution,
                   "Computes AO at half size and upsamples it; about a quarter of the cost");
            ImGui::EndDisabled();

            ImGui::SeparatorText("Reflections");

            toggle("Specular Reflections", pipeline.Reflections.Enabled,
                   "Surfaces reflect the environment; off leaves only the ambient light");
            ImGui::BeginDisabled(!pipeline.Reflections.Enabled);
            {
                constexpr std::array<u32, 3> reflectionResolutions{ 128, 256, 512 };
                resolutionCombo("Reflection Resolution", pipeline.Reflections.Resolution, reflectionResolutions,
                                "Size of each face of the prefiltered environment cube");
            }
            ImGui::EndDisabled();

            ImGui::SeparatorText("Transparency");

            toggle("Opaque Texture", pipeline.OpaqueTexture,
                   "Copies the opaque scene so transmissive materials can refract it; off makes them plain transparent");

            ImGui::SeparatorText("Post-Processing");

            toggle("Bloom", pipeline.PostProcessing.Bloom, "Cameras may use bloom");
            if (EditorUI::EnumCombo<AntiAliasingMode>("Max Anti-Aliasing", pipeline.PostProcessing.MaxAntiAliasing,
                                                      magic_enum::enum_values<AntiAliasingMode>()))
                changed = committed = true;
            ImGui::SetItemTooltip("Cameras asking for more are lowered to this");

            ImGui::Separator();

            const f64 sun = pipeline.Shadows.Sun
                          ? static_cast<f64>(shadows.Resolution) * shadows.Resolution * shadows.CascadeCount * 4.0 : 0.0;
            const f64 atlas = pipeline.Shadows.LocalLights
                            ? static_cast<f64>(shadows.LocalResolution) * shadows.LocalResolution * 4.0 : 0.0;
            const f64 reflections = pipeline.Reflections.Enabled
                                  ? static_cast<f64>(pipeline.Reflections.Resolution) * pipeline.Reflections.Resolution
                                    * 6.0 * 8.0 * 4.0 / 3.0 : 0.0;
            ImGui::TextDisabled("%.0f MB of shadow maps and reflections per view",
                                (sun + atlas + reflections) / (1024.0 * 1024.0));

            if (changed)
                AssetManager::Set<RenderPipelineAsset>(metadata.Handle, pipeline.Sanitized());
            if (committed)
                AssetManager::Save<RenderPipelineAsset>(metadata.Handle);
        }

        std::string MakeUniqueStateName(const AnimatorControllerData& data, const std::string& base,
                                        const std::optional<usize> ignore = std::nullopt)
        {
            const auto taken = [&](const std::string& name)
            {
                for (usize i = 0; i < data.States.size(); ++i)
                {
                    if (i != ignore && data.States[i].Name == name)
                        return true;
                }
                return false;
            };

            const std::string root = base.empty() ? "State" : base;
            if (!taken(root))
                return root;

            for (u32 suffix = 1;; ++suffix)
            {
                std::string candidate = std::format("{} {}", root, suffix);
                if (!taken(candidate))
                    return candidate;
            }
        }

        const char* ShaderPropertyTypeName(const ShaderProperty& property)
        {
            switch (property.Type)
            {
                case ShaderPropertyType::Float:   return "Float";
                case ShaderPropertyType::Vector2: return "Vector2";
                case ShaderPropertyType::Vector3: return "Vector3";
                case ShaderPropertyType::Vector4: return "Vector4";
                case ShaderPropertyType::Color:   return property.HasAlpha ? "Color" : "Color (RGB)";
                case ShaderPropertyType::Int:     return "Int";
                case ShaderPropertyType::Texture: return "Texture";
            }
            return "?";
        }

        const char* ShaderDomainName(const ShaderDomain domain)
        {
            switch (domain)
            {
                case ShaderDomain::Sprite: return "Sprite";
                case ShaderDomain::Mesh:   return "Mesh";
                case ShaderDomain::None:   return "Include";
            }
            return "?";
        }

        void DrawShaderInspector(const AssetMetadata& metadata)
        {
            const Ref<ShaderAsset> shader = AssetManager::LoadShader(metadata.Handle);

            if (ImGui::Button("Recompile"))
                AssetManager::Reload(metadata.Handle);

            switch (shader->GetState())
            {
                case ShaderAssetState::Include:
                    ImGui::TextUnformatted("Include file");
                    ImGui::TextDisabled("No @domain, so it is only compiled inside the shaders that include it");
                    break;
                case ShaderAssetState::Compiled:
                    ImGui::Text("Domain: %s", ShaderDomainName(shader->GetDomain()));
                    break;
                case ShaderAssetState::Failed:
                {
                    if (shader->GetProgram())
                        ErrorTextWrapped("The last change does not compile, the previous version stays in use:");
                    else
                        ErrorTextWrapped("This shader does not compile:");

                    const std::string& error = shader->GetError();
                    const f32 lines = static_cast<f32>(std::ranges::count(error, '\n') + 1);
                    const f32 height = ImGui::GetTextLineHeight() * std::min(lines, 16.0f)
                                     + ImGui::GetStyle().FramePadding.y * 2.0f;
                    ImGui::InputTextMultiline("##ShaderError", const_cast<char*>(error.c_str()), error.size() + 1,
                                              ImVec2(-1.0f, height), ImGuiInputTextFlags_ReadOnly);
                    break;
                }
            }

            const std::vector<ShaderProperty>& properties = shader->GetProperties();
            if (shader->GetProgram() && properties.empty())
                ImGui::TextDisabled("No material properties");

            if (!properties.empty() && ImGui::BeginTable("ShaderProperties", 3,
                                                         ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV))
            {
                ImGui::TableSetupColumn("Property");
                ImGui::TableSetupColumn("Type");
                ImGui::TableSetupColumn("HLSL");
                ImGui::TableHeadersRow();

                for (const ShaderProperty& property : properties)
                {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(property.DisplayName.c_str());
                    if (!property.Tooltip.empty())
                        ImGui::SetItemTooltip("%s", property.Tooltip.c_str());

                    ImGui::TableNextColumn();
                    if (property.Range)
                    {
                        ImGui::Text("%s [%g, %g]", ShaderPropertyTypeName(property),
                                    property.Range->x, property.Range->y);
                    } else
                        ImGui::TextUnformatted(ShaderPropertyTypeName(property));

                    ImGui::TableNextColumn();
                    ImGui::TextDisabled("%s", property.Name.c_str());
                }
                ImGui::EndTable();
            }

            const std::vector<fs::path>& includes = shader->GetIncludes();
            if (!includes.empty() && ImGui::TreeNode("Includes", "Includes (%zu)", includes.size()))
            {
                for (const fs::path& include : includes)
                {
                    const fs::path relative = include.lexically_relative(AssetRegistry::GetAssetRoot());
                    const bool engine = relative.empty() || *relative.begin() == "..";
                    if (engine)
                        ImGui::TextDisabled("%s (engine)", ToGenericUtf8(include.filename()).c_str());
                    else
                        ImGui::TextUnformatted(ToGenericUtf8(relative).c_str());
                }
                ImGui::TreePop();
            }
        }

        void DrawAnimatorControllerInspector(const AssetMetadata& metadata, EditorContext& context)
        {
            AnimatorControllerData data = AssetManager::Load<AnimatorControllerAsset>(metadata.Handle)->GetData();

            bool changed = false;
            bool committed = false;

            const char* preview = data.States.empty()
                                ? "None"
                                : data.States[std::min<usize>(data.DefaultState, data.States.size() - 1)].Name.c_str();

            if (ImGui::BeginCombo("Default State", preview))
            {
                for (usize i = 0; i < data.States.size(); ++i)
                {
                    ImGui::PushID(static_cast<i32>(i));
                    const bool selected = i == data.DefaultState;
                    if (ImGui::Selectable(data.States[i].Name.c_str(), selected) && !selected)
                    {
                        data.DefaultState = static_cast<u32>(i);
                        changed = true;
                        committed = true;
                    }
                    ImGui::PopID();
                }
                ImGui::EndCombo();
            }

            ImGui::SeparatorText("States");

            std::optional<usize> removed;

            constexpr ImGuiTableFlags tableFlags = ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg;
            if (!data.States.empty() && ImGui::BeginTable("##states", 4, tableFlags))
            {
                ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 1.0f);
                ImGui::TableSetupColumn("Clip", ImGuiTableColumnFlags_WidthStretch, 1.4f);
                ImGui::TableSetupColumn("Speed", ImGuiTableColumnFlags_WidthFixed, 60.0f);
                ImGui::TableSetupColumn("##remove", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight());
                ImGui::TableHeadersRow();

                for (usize i = 0; i < data.States.size(); ++i)
                {
                    AnimatorState& state = data.States[i];
                    ImGui::PushID(static_cast<i32>(i));
                    ImGui::TableNextRow();

                    ImGui::TableNextColumn();
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    changed |= ImGui::InputText("##name", &state.Name);
                    if (ImGui::IsItemDeactivatedAfterEdit())
                    {
                        state.Name = MakeUniqueStateName(data, state.Name, i);
                        changed = true;
                        committed = true;
                    }

                    ImGui::TableNextColumn();
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    if (AssetReferenceField("##clip", AssetType::AnimationClip, state.Clip, context.SelectionContext))
                    {
                        changed = true;
                        committed = true;
                    }

                    ImGui::TableNextColumn();
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    changed |= ImGui::DragFloat("##speed", &state.Speed, 0.01f, 0.0f, 10.0f, "%.2fx",
                                                ImGuiSliderFlags_AlwaysClamp);
                    committed |= ImGui::IsItemDeactivatedAfterEdit();

                    ImGui::TableNextColumn();
                    if (ImGui::Button("x", ImVec2(ImGui::GetFrameHeight(), 0.0f)))
                        removed = i;
                    ImGui::SetItemTooltip("Remove state");

                    ImGui::PopID();
                }

                ImGui::EndTable();
            }

            if (removed)
            {
                data.States.erase(data.States.begin() + static_cast<isize>(*removed));

                if (data.DefaultState > *removed)
                    --data.DefaultState;
                else if (data.DefaultState == *removed)
                    data.DefaultState = 0;

                changed = true;
                committed = true;
            }

            if (ImGui::Button("Add State"))
            {
                data.States.push_back(AnimatorState{ .Name = MakeUniqueStateName(data, "State") });
                changed = true;
                committed = true;
            }

            if (changed)
                AssetManager::Set<AnimatorControllerAsset>(metadata.Handle, std::move(data));
            if (committed)
                AssetManager::Save<AnimatorControllerAsset>(metadata.Handle);
        }

        void DrawEmbeddedMaterialInspector(const AssetMetadata& metadata, EditorContext& context)
        {
            DisabledTextWrapped("This material is part of a model. Use Extract Materials in the "
                                "model's inspector to get an editable copy.");

            ImGui::BeginDisabled();
            DrawMaterialInspector(metadata, context);
            ImGui::EndDisabled();
        }

        void DrawEmbeddedTextureInspector(const AssetMetadata& metadata, EditorContext& context)
        {
            DisabledTextWrapped("This image is part of a model, its settings follow how the model's materials use it. "
                                "Use Extract Textures in the model's inspector to get an editable file.");

            ImGui::BeginDisabled();
            DrawTextureAssetInspector(metadata, context);
            ImGui::EndDisabled();
        }

        void DrawEnvironmentMapInspector(const AssetMetadata& metadata, EditorContext& context)
        {
            const Ref<EnvironmentMapAsset> map = AssetManager::LoadEnvironmentMap(metadata.Handle);

            const auto* stored = metadata.GetSettings<EnvironmentMapSettings>();
            EnvironmentMapSettings settings = stored != nullptr ? *stored : EnvironmentMapSettings{};

            constexpr std::array<u32, 5> widths{ 512, 1024, 2048, 4096, 8192 };
            const std::string preview = std::to_string(settings.MaxWidth);
            if (ImGui::BeginCombo("Max Width", preview.c_str()))
            {
                for (const u32 width : widths)
                {
                    const std::string label = std::to_string(width);
                    if (ImGui::Selectable(label.c_str(), width == settings.MaxWidth) && width != settings.MaxWidth)
                    {
                        settings.MaxWidth = width;
                        AssetRegistry::SetSettings(metadata.Handle, settings);
                        AssetManager::Reload(metadata.Handle);
                    }
                }
                ImGui::EndCombo();
            }
            ImGui::SetItemTooltip("Larger images are scaled down on load; 2048 needs 16 MB and is sharp enough for most skies");

            switch (map->GetState())
            {
                case AssetLoadState::Loading:
                    ImGui::TextDisabled("Loading...");
                    break;
                case AssetLoadState::Failed:
                    ErrorTextWrapped("This image could not be loaded, see the console.");
                    break;
                case AssetLoadState::Loaded:
                {
                    const glm::uvec2 source = map->GetSourceSize();
                    const Ref<Texture2D>& texture = map->GetTexture();
                    ImGui::TextDisabled("%u x %u, loaded at %u x %u", source.x, source.y,
                                        texture->GetWidth(), texture->GetHeight());
                    break;
                }
            }

            if (context.ActiveScene != nullptr && ImGui::Button("Use as Scene Environment"))
            {
                Scene& scene = *context.ActiveScene;
                EnvironmentSettings after = scene.GetEnvironment();
                after.Mode = EnvironmentMode::Hdri;
                after.Map = metadata.Handle;

                if (after != scene.GetEnvironment())
                    context.History.Execute(MakeScope<EnvironmentCommand>(scene, scene.GetEnvironment(), after));
            }
            ImGui::SetItemTooltip("Lights the open scene with this image; undo brings the previous environment back");
        }

        void DrawModelInspector(const AssetMetadata& metadata, EditorContext& context)
        {
            static UUID s_Handle{ 0 };
            static ModelAssetSettings s_Settings;

            if (s_Handle != metadata.Handle || !ImGui::IsAnyItemActive())
            {
                const ModelAssetSettings* stored = metadata.GetSettings<ModelAssetSettings>();
                s_Handle = metadata.Handle;
                s_Settings = stored != nullptr ? *stored : ModelAssetSettings{};
            }

            ImGui::DragFloat("Import Scale", &s_Settings.ImportScale, 0.001f, 0.0001f, 10000.0f, "%.4f",
                             ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_Logarithmic);
            const bool apply = ImGui::IsItemDeactivatedAfterEdit();
            ImGui::SetItemTooltip("Multiplies all positions, e.g. 0.01 for a model made in centimetres");

            const bool reimport = ImGui::Button("Reimport");
            ImGui::SetItemTooltip("Reads the file again, e.g. after exporting it from Blender once more");

            ImGui::SameLine();
            if (ImGui::Button("Instantiate"))
                context.InstantiateModel(metadata.Handle);

            if (apply || reimport)
            {
                AssetRegistry::SetSettings(metadata.Handle, s_Settings);
                AssetManager::Reload(metadata.Handle);
            }

            ImGui::SeparatorText("Meshes");

            const Ref<const ModelData> model = AssetManager::LoadModel(metadata.Handle);
            if (model->Meshes.empty())
            {
                ImGui::TextDisabled("No meshes, see the console for errors");
                return;
            }

            constexpr ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV;
            if (ImGui::BeginTable("##meshes", 3, flags))
            {
                ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch);
                ImGui::TableSetupColumn("Vertices", ImGuiTableColumnFlags_WidthFixed);
                ImGui::TableSetupColumn("Triangles", ImGuiTableColumnFlags_WidthFixed);
                ImGui::TableHeadersRow();

                for (const ModelMeshData& mesh : model->Meshes)
                {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(mesh.Name.c_str());
                    ImGui::TableNextColumn();
                    ImGui::Text("%zu", mesh.Vertices.size());
                    ImGui::TableNextColumn();
                    ImGui::Text("%zu", mesh.Indices.size() / 3);
                }

                ImGui::EndTable();
            }

            ImGui::TextDisabled("%zu nodes, drag the model into the Scene or the Hierarchy", model->Nodes.size());

            std::vector<usize> embedded;
            for (usize i = 0; i < model->Images.size(); ++i)
            {
                if (model->Images[i].Uri.empty() && !model->Images[i].Extension.empty())
                    embedded.push_back(i);
            }

            if (!embedded.empty())
            {
                ImGui::SeparatorText("Embedded Textures");

                const auto* textures = metadata.GetSettings<ModelAssetSettings>();
                for (const usize i : embedded)
                {
                    const ModelImageData& image = model->Images[i];
                    ImGui::BulletText("%s (%s)", image.Name.c_str(), magic_enum::enum_name(image.Usage).data());

                    AssetMetadata extracted;
                    if (textures != nullptr)
                    {
                        if (const auto it = textures->ExtractedTextures.find(static_cast<u32>(i));
                            it != textures->ExtractedTextures.end() && AssetRegistry::TryGetMetadata(it->second, extracted))
                        {
                            ImGui::SameLine();
                            ImGui::TextDisabled("-> %s", ToGenericUtf8(extracted.Path).c_str());
                        }
                    }
                }

                if (ImGui::Button("Extract Textures"))
                {
                    if (const Result<usize> count = AssetManager::ExtractModelTextures(metadata.Handle))
                        APP_INFO("Extracted {} texture(s) of '{}'", *count, ToGenericUtf8(metadata.Path));
                    else
                    {
                        APP_ERROR("Cannot extract the textures of '{}': {}", ToGenericUtf8(metadata.Path),
                                  count.error());
                    }
                }
                ImGui::SetItemTooltip("Writes the images as files into a folder next to the model. "
                                      "Extract them before the materials, so extracted materials use the files.");
            }

            ImGui::SeparatorText("Materials");

            if (model->Materials.empty())
            {
                ImGui::TextDisabled("No materials, every part uses the default material");
                return;
            }

            const auto* stored = metadata.GetSettings<ModelAssetSettings>();
            ModelAssetSettings settings = stored != nullptr ? *stored : ModelAssetSettings{};
            bool remapped = false;

            for (usize i = 0; i < model->Materials.size(); ++i)
            {
                const ModelMaterialData& material = model->Materials[i];
                const auto index = static_cast<u32>(i);

                ImGui::PushID(static_cast<int>(i));

                UUID target{ 0 };
                if (const auto it = settings.RemappedMaterials.find(index); it != settings.RemappedMaterials.end())
                    target = it->second;

                if (EditorUI::AssetReferenceField(material.Name.c_str(), AssetType::Material, target,
                                                  context.SelectionContext, "Embedded"))
                {
                    if (target.IsSet())
                        settings.RemappedMaterials[index] = target;
                    else
                        settings.RemappedMaterials.erase(index);
                    remapped = true;
                }
                ImGui::SetItemTooltip("Parts with this material are drawn with the one set here; "
                                      "empty uses the material from the file");

                for (const std::string& warning : material.Warnings)
                    DisabledTextWrapped(std::format("! {}", warning));

                ImGui::PopID();
            }

            if (ImGui::Button("Extract Materials"))
            {
                if (const Result<usize> extracted = AssetManager::ExtractModelMaterials(metadata.Handle))
                    APP_INFO("Extracted {} material(s) of '{}'", *extracted, ToGenericUtf8(metadata.Path));
                else
                    APP_ERROR("Cannot extract the materials of '{}': {}", ToGenericUtf8(metadata.Path),
                              extracted.error());
            }
            else if (remapped)
                AssetRegistry::SetSettings(metadata.Handle, settings);
            ImGui::SetItemTooltip("Writes every embedded material as an editable .bfmat into a folder next to "
                                  "the model and uses those from now on");

            if (!settings.RemappedMaterials.empty())
            {
                ImGui::SameLine();
                if (ImGui::Button("Use Embedded"))
                {
                    settings.RemappedMaterials.clear();
                    AssetRegistry::SetSettings(metadata.Handle, settings);
                }
                ImGui::SetItemTooltip("The model uses its own materials again; extracted files are kept");
            }
        }
    }

    void DrawAssetInspector(const UUID handle, EditorContext& context)
    {
        if (s_UnsavedMaterial && *s_UnsavedMaterial != handle)
            SaveUnsavedMaterial();

        AssetMetadata metadata;
        if (!AssetRegistry::TryGetMetadata(handle, metadata))
        {
            ImGui::TextDisabled("Asset no longer exists");
            return;
        }

        const std::string title = metadata.IsSubAsset() ? metadata.GetDisplayName() : ToUtf8(metadata.Path.filename());
        ImGui::TextUnformatted(title.c_str());
        ImGui::TextDisabled("%s", AssetTypeToString(metadata.Type));
        ImGui::Separator();

        switch (metadata.Type)
        {
            case AssetType::Texture2D:
                if (metadata.IsSubAsset())
                    DrawEmbeddedTextureInspector(metadata, context);
                else
                    DrawTextureAssetInspector(metadata, context);
                break;
            case AssetType::Script:    DrawScriptAssetInspector(handle); break;
            case AssetType::Scene:
                if (ImGui::Button("Open Scene"))
                    context.Dialogs.RequestOpen(handle);
                ImGui::TextDisabled("or double-click it in the Assets panel");
                break;
            case AssetType::PhysicsMaterial2D:  DrawPhysicsMaterial2DInspector(metadata);           break;
            case AssetType::PhysicsMaterial3D:  DrawPhysicsMaterial3DInspector(metadata);           break;
            case AssetType::ParticleSystem:     DrawParticleSystemInspector(metadata, context);     break;
            case AssetType::AnimationClip:      DrawAnimationClipInspector(metadata, context);      break;
            case AssetType::AnimatorController: DrawAnimatorControllerInspector(metadata, context); break;
            case AssetType::AudioClip:          DrawAudioClipInspector(metadata);                   break;
            case AssetType::ScriptGraph:        DrawScriptGraphInspector(metadata);                 break;
            case AssetType::Prefab:
                if (ImGui::Button("Instantiate"))
                    context.InstantiatePrefab(handle);
                ImGui::TextDisabled("or drag it into the Scene or the Hierarchy");
                break;
            case AssetType::Font:         DrawFontInspector(metadata);                  break;
            case AssetType::InputActions: DrawInputActionsInspector(metadata, context); break;
            case AssetType::Material:
                if (metadata.IsSubAsset())
                    DrawEmbeddedMaterialInspector(metadata, context);
                else
                    DrawMaterialInspector(metadata, context);
                break;
            case AssetType::Sprite:  DrawSpriteInspector(metadata, context);       break;
            case AssetType::Tileset: DrawTilesetInspector(metadata, context);      break;
            case AssetType::Model:   DrawModelInspector(metadata, context);        break;
            case AssetType::Mesh:
                ImGui::TextDisabled("Drag it onto the Mesh field of a Mesh Renderer");
                break;
            case AssetType::Shader:         DrawShaderInspector(metadata);                  break;
            case AssetType::EnvironmentMap: DrawEnvironmentMapInspector(metadata, context); break;
            case AssetType::RenderPipeline: DrawRenderPipelineInspector(metadata);          break;
            case AssetType::None:                                                           break;
        }
    }
}
