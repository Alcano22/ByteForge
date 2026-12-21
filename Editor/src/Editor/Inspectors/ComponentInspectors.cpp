#include "Editor/Inspectors/ComponentInspectors.h"
#include "Editor/Inspectors/ScriptEventField.h"
#include "Editor/EditorContext.h"
#include "Editor/EditorWidgets.h"
#include "Editor/Panels/TilePalettePanel.h"

#include <Engine/Assets/AssetManager.h>
#include <Engine/Assets/AssetRegistry.h>
#include <Engine/Scene/ComponentRegistry.h>
#include <Engine/Scene/Components.h>
#include <Engine/Scene/TilemapCollision.h>
#include <Engine/Scene/SceneCamera.h>
#include <Engine/Scene/ScenePhysics.h>
#include <Engine/Scene/ColliderGeometry3D.h>
#include <Engine/Scene/Collider3DQueries.h>

#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <imgui.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <array>
#include <cfloat>
#include <format>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace ByteForge
{
    namespace
    {
        constexpr f32 MaxFloat = std::numeric_limits<f32>::max();

        template<typename T>
        void ResetComponent(T& component) { component = T{}; }

        class EulerAngleCache
        {
        public:
            [[nodiscard]] glm::vec3 Get(const UUID entity, const glm::quat& rotation)
            {
                if (entity != m_Entity || rotation != m_Rotation)
                    Set(entity, rotation, glm::degrees(glm::eulerAngles(rotation)));

                return m_Degrees;
            }

            void Set(const UUID entity, const glm::quat& rotation, const glm::vec3& degrees)
            {
                m_Entity = entity;
                m_Rotation = rotation;
                m_Degrees = degrees;
            }

        private:
            UUID m_Entity{ 0 };
            glm::quat m_Rotation{ 1.0f, 0.0f, 0.0f, 0.0f };
            glm::vec3 m_Degrees{ 0.0f };
        };

        void DrawTransform(TransformComponent& transform, const Entity entity, EditorContext&)
        {
            static EulerAngleCache s_EulerAngles;

            bool changed = ImGui::DragFloat3("Position", glm::value_ptr(transform.Position), 0.1f);

            glm::vec3 degrees = s_EulerAngles.Get(entity.GetUUID(), transform.Rotation);
            if (ImGui::DragFloat3("Rotation", glm::value_ptr(degrees), 0.5f))
            {
                transform.Rotation = glm::quat(glm::radians(degrees));
                s_EulerAngles.Set(entity.GetUUID(), transform.Rotation, degrees);
                changed = true;
            }
            ImGui::SetItemTooltip("Euler angles in degrees, 2D objects only use Z");

            changed |= ImGui::DragFloat3("Scale", glm::value_ptr(transform.Scale), 0.1f);

            if (changed && entity.GetScene().IsRunning())
                entity.GetScene().GetPhysics().SyncRuntimeBodies(entity);
        }

        void DrawSpriteRenderer(SpriteRendererComponent& spriteRenderer, Entity, EditorContext& context)
        {
            ImGui::ColorEdit4("Color", glm::value_ptr(spriteRenderer.Color));

            EditorUI::SpriteAssetField("Sprite", spriteRenderer.Sprite, context.SelectionContext);

            ImGui::Checkbox("Flip X", &spriteRenderer.FlipX);
            ImGui::SetItemTooltip("Mirrors the sprite around its pivot");
            ImGui::SameLine();
            ImGui::Checkbox("Flip Y", &spriteRenderer.FlipY);
            ImGui::SetItemTooltip("Mirrors the sprite around its pivot");

            UUID material = spriteRenderer.Material ? spriteRenderer.Material->GetHandle() : UUID(0);
            if (EditorUI::AssetReferenceField("Material", AssetType::Material, material, context.SelectionContext,
                                              "None (Sprite Unlit)"))
                spriteRenderer.Material = material.IsSet() ? AssetManager::Load<MaterialAsset>(material) : nullptr;

            ImGui::DragInt("Sorting Layer", &spriteRenderer.SortingLayer, 0.1f);
            if (ImGui::IsItemHovered())
            {
                ImGui::SetItemTooltip("Higher layers are drawn in front of lower ones.\n"
                                      "Within a layer, a higher Z is in front.");
            }
        }

        void DrawTilemap(TilemapComponent& tilemap, Entity, EditorContext& context)
        {
            ImGui::DragFloat2("Cell Size", glm::value_ptr(tilemap.CellSize), 0.01f, 0.01f, 1000.0f, "%.2f",
                              ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetItemTooltip("Size of one cell in the entity's local units");

            ImGui::ColorEdit4("Color", glm::value_ptr(tilemap.Color));

            UUID material = tilemap.Material ? tilemap.Material->GetHandle() : UUID(0);
            if (EditorUI::AssetReferenceField("Material", AssetType::Material, material, context.SelectionContext,
                                              "None (Sprite Unlit)"))
                tilemap.Material = material.IsSet() ? AssetManager::Load<MaterialAsset>(material) : nullptr;

            ImGui::DragInt("Sorting Layer", &tilemap.SortingLayer, 0.1f);
            ImGui::SetItemTooltip("Sorted together with sprites: higher layers are drawn in front");

            ImGui::Spacing();
            if (const std::optional<CellBounds> bounds = tilemap.GetBounds())
            {
                const glm::ivec2 size = bounds->Max - bounds->Min;
                ImGui::TextDisabled("%zu tiles in %zu chunks, %d x %d cells", tilemap.GetTileCount(),
                                    tilemap.GetChunks().size(), size.x, size.y);
            } else
                ImGui::TextDisabled("No tiles yet");

            if (ImGui::Button("Open Tile Palette"))
                context.Open<TilePalettePanel>();
            ImGui::SameLine();

            ImGui::BeginDisabled(tilemap.IsEmpty());
            if (ImGui::Button("Clear All Tiles"))
                tilemap.Clear();
            ImGui::EndDisabled();
        }

        void DrawCamera(CameraComponent& camera, Entity, EditorContext& context)
        {
            constexpr ImGuiSliderFlags clamp = ImGuiSliderFlags_AlwaysClamp;

            ImGui::Checkbox("Primary", &camera.Primary);

            EditorUI::EnumCombo<CameraProjection>("Projection", camera.Projection,
                                                  magic_enum::enum_values<CameraProjection>());

            if (camera.Projection == CameraProjection::Orthographic)
            {
                ImGui::DragFloat("Size", &camera.OrthographicSize, 0.05f, 0.01f, MaxFloat);
                ImGui::DragFloat("Near", &camera.OrthographicNear, 0.05f);
                ImGui::DragFloat("Far", &camera.OrthographicFar, 0.05f);
            } else
            {
                ImGui::SliderFloat("Field of View", &camera.FieldOfView, SceneCamera::MinFieldOfView,
                                   SceneCamera::MaxFieldOfView, "%.0f deg", clamp);
                ImGui::SetItemTooltip("Vertical field of view");
                ImGui::DragFloat("Near", &camera.PerspectiveNear, 0.01f, SceneCamera::MinNearPlane, MaxFloat, "%.3f", clamp);
                ImGui::DragFloat("Far", &camera.PerspectiveFar, 1.0f, SceneCamera::MinNearPlane, MaxFloat, "%.1f", clamp);
            }

            EditorUI::EnumCombo<CameraBackground>("Background", camera.Background,
                                                  magic_enum::enum_values<CameraBackground>());
            ImGui::SetItemTooltip("Skybox shows the scene's environment (Lighting window) behind meshes");

            if (camera.Background == CameraBackground::SolidColor)
                ImGui::ColorEdit4("Clear Color", glm::value_ptr(camera.ClearColor));

            ImGui::Checkbox("Fixed Aspect", &camera.UseFixedAspect);
            if (camera.UseFixedAspect)
                ImGui::DragFloat("Aspect Ratio", &camera.FixedAspect, 0.01f, 0.1f, 10.0f);

            EditorUI::EnumCombo<Tonemapper>("Tonemapping", camera.Tonemap.Mode, magic_enum::enum_values<Tonemapper>());
            ImGui::SetItemTooltip("Maps HDR mesh lighting to the screen; sprites and UI are not affected");
            ImGui::DragFloat("Exposure", &camera.Tonemap.Exposure, 0.01f, -10.0f, 10.0f, "%.2f EV", clamp);
            ImGui::SetItemTooltip("Brightness in stops before tonemapping, +1 doubles it");

            EditorUI::EnumCombo<AntiAliasingMode>("Anti-Aliasing", camera.Tonemap.AntiAliasing,
                                                  magic_enum::enum_values<AntiAliasingMode>());
            ImGui::SetItemTooltip("FXAA smooths edges in one pass. TAA collects samples over frames: smoother, "
                                  "also for small details and shadow edges, but can trail behind fast motion");

            if (camera.Tonemap.AntiAliasing == AntiAliasingMode::TAA)
            {
                ImGui::SliderFloat("Sharpness", &camera.Tonemap.Sharpness, 0.0f, 1.0f, "%.2f",
                                   ImGuiSliderFlags_AlwaysClamp);
                ImGui::SetItemTooltip("TAA softens the image a little, this sharpens it again; 0 turns it off");
            }

            ImGui::SeparatorText("Bloom");
            BloomSettings& bloom = camera.Tonemap.Bloom;
            ImGui::Checkbox("Enabled##Bloom", &bloom.Enabled);

            ImGui::BeginDisabled(!bloom.Enabled);
            ImGui::SliderFloat("Intensity##Bloom", &bloom.Intensity, 0.0f, 1.0f, "%.3f",
                               ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_Logarithmic);
            ImGui::SetItemTooltip("Share of the blurred image mixed in. Small values look natural, "
                                  "only bright light glows visibly");
            ImGui::SliderFloat("Radius##Bloom", &bloom.Radius, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetItemTooltip("How far the glow spreads");
            ImGui::ColorEdit3("Tint##Bloom", glm::value_ptr(bloom.Tint));
            EditorUI::AssetReferenceField("Lens Dirt", AssetType::Texture2D, bloom.LensDirt, context.SelectionContext);
            ImGui::SetItemTooltip("Dust and smudges on the lens: a dark texture with bright spots, "
                                  "only visible where light glows");

            ImGui::BeginDisabled(!bloom.LensDirt.IsSet());
            ImGui::SliderFloat("Dirt Intensity##Bloom", &bloom.LensDirtIntensity, 0.0f, MaxLensDirtIntensity,
                               "%.1f", clamp);
            ImGui::EndDisabled();
            ImGui::EndDisabled();
        }

        void DrawMaterialSlot(const char* label, MeshRendererComponent& meshRenderer,
                              const usize slot, const UUID fallback, EditorContext& context)
        {
            std::string noneText = "Default (Mesh Standard)";
            AssetMetadata fallbackMetadata;
            if (fallback.IsSet() && AssetRegistry::TryGetMetadata(fallback, fallbackMetadata))
                noneText = std::format("From Model ({})", fallbackMetadata.GetDisplayName());

            UUID material = meshRenderer.GetMaterial(slot);
            if (EditorUI::AssetReferenceField(label, AssetType::Material, material, context.SelectionContext,
                                              noneText.c_str()))
                meshRenderer.SetMaterial(slot, material);

            if (!material.IsSet()) return;

            const Ref<ShaderAsset>& shader = AssetManager::Load<MaterialAsset>(material)->GetShader();
            if (shader && shader->GetProgram() && shader->GetDomain() != ShaderDomain::Mesh)
                EditorUI::ErrorTextWrapped("This material uses a sprite shader, this part is drawn magenta");
        }

        void DrawMeshRenderer(MeshRendererComponent& meshRenderer, Entity, EditorContext& context)
        {
            EditorUI::AssetReferenceField("Mesh", AssetType::Mesh, meshRenderer.Mesh, context.SelectionContext,
                                          "Built-in Shape");

            if (!meshRenderer.Mesh.IsSet())
                EditorUI::EnumCombo<PrimitiveShape>("Shape", meshRenderer.Shape, magic_enum::enum_values<PrimitiveShape>());

            usize slots = 1;
            std::vector<UUID> fallbacks;
            if (meshRenderer.Mesh.IsSet())
            {
                if (const Ref<Mesh> mesh = AssetManager::LoadMesh(meshRenderer.Mesh))
                    slots = mesh->GetSubmeshes().size();

                const std::span<const UUID> assigned = AssetManager::GetMeshMaterials(meshRenderer.Mesh);
                fallbacks.assign(assigned.begin(), assigned.end());
            }

            const auto fallbackOf = [&](const usize slot) { return slot < fallbacks.size() ? fallbacks[slot] : UUID{ 0 }; };

            if (slots == 1 && meshRenderer.Materials.size() <= 1)
                DrawMaterialSlot("Material", meshRenderer, 0, fallbackOf(0), context);
            else if (ImGui::TreeNodeEx("Materials", ImGuiTreeNodeFlags_DefaultOpen, "Materials (%zu)", slots))
            {
                const usize shown = std::max(slots, meshRenderer.Materials.size());
                for (usize slot = 0; slot < shown; ++slot)
                {
                    ImGui::PushID(static_cast<int>(slot));
                    const std::string label = std::format("Element {}", slot);
                    DrawMaterialSlot(label.c_str(), meshRenderer, slot, fallbackOf(slot), context);
                    if (slot >= slots)
                        ImGui::TextDisabled("Unused, the mesh has only %zu part(s)", slots);
                    ImGui::PopID();
                }

                if (meshRenderer.Materials.size() > slots && ImGui::Button("Remove Unused Slots"))
                    meshRenderer.Materials.resize(slots);

                ImGui::TreePop();
            }

            ImGui::ColorEdit3("Color", glm::value_ptr(meshRenderer.Color));
            ImGui::SetItemTooltip("Multiplied with the material's base color");

            ImGui::Checkbox("Cast Shadows", &meshRenderer.CastShadows);
            ImGui::Checkbox("Receive Shadows", &meshRenderer.ReceiveShadows);
        }

        void DrawLight2D(Light2DComponent& light, Entity, EditorContext&)
        {
            constexpr ImGuiSliderFlags clamp = ImGuiSliderFlags_AlwaysClamp;

            EditorUI::EnumCombo<Light2DType>("Type", light.Type, magic_enum::enum_values<Light2DType>());
            ImGui::ColorEdit3("Color", glm::value_ptr(light.Color));
            ImGui::DragFloat("Intensity", &light.Intensity, 0.01f, 0.0f, MaxFloat, "%.2f", clamp);

            if (light.Type == Light2DType::Global)
            {
                ImGui::TextDisabled("Lights every Sprite Lit sprite evenly, like ambient light");
                return;
            }

            ImGui::DragFloat("Radius", &light.Radius, 0.05f, 0.0f, MaxFloat, "%.2f", clamp);
            ImGui::DragFloat("Inner Radius", &light.InnerRadius, 0.05f, 0.0f, light.Radius, "%.2f", clamp);
            ImGui::SetItemTooltip("Full intensity up to here, fading out towards the radius");

            light.InnerRadius = std::min(light.InnerRadius, light.Radius);

            if (light.Type != Light2DType::Spot) return;

            f32 outerDegrees = glm::degrees(light.OuterAngle);
            if (ImGui::DragFloat("Outer Angle", &outerDegrees, 0.5f, 0.0f, 360.0f, "%.1f deg", clamp))
                light.OuterAngle = glm::radians(outerDegrees);

            f32 innerDegrees = glm::degrees(light.InnerAngle);
            if (ImGui::DragFloat("Inner Angle", &innerDegrees, 0.5f, 0.0f, outerDegrees, "%.1f deg", clamp))
                light.InnerAngle = glm::radians(innerDegrees);
            ImGui::SetItemTooltip("Full intensity inside this cone, fading out towards the outer angle");

            light.InnerAngle = std::min(light.InnerAngle, light.OuterAngle);

            ImGui::TextDisabled("Shines along the entity's local X axis, turn it with the rotation");
        }

        void DrawLightShadows(Light3DComponent& light)
        {
            constexpr ImGuiSliderFlags clamp = ImGuiSliderFlags_AlwaysClamp;

            ImGui::Checkbox("Cast Shadows", &light.CastShadows);
            ImGui::SetItemTooltip("%s", light.Type == Light3DType::Directional
                ? "Only the brightest directional light with shadows casts them"
                : "Shares the light atlas with other lights; the nearer to the camera, the sharper its shadow");
            if (!light.CastShadows) return;

            ImGui::SliderFloat("Shadow Strength", &light.ShadowStrength, 0.0f, 1.0f, "%.2f", clamp);
            ImGui::DragFloat("Depth Bias", &light.ShadowDepthBias, 0.01f, 0.0f, 10.0f, "%.2f", clamp);
            ImGui::SetItemTooltip("Pushes shadows away from the light; raise it against stripes on lit surfaces "
                                  "(shadow acne), lower it if shadows come loose from their objects");
            ImGui::DragFloat("Normal Bias", &light.ShadowNormalBias, 0.01f, 0.0f, 10.0f, "%.2f", clamp);
            ImGui::SetItemTooltip("Shrinks shadows along the surface normal; helps against acne on steep surfaces");

            if (light.Type != Light3DType::Directional)
                ImGui::TextDisabled("Turn off Cast Shadows on the lamp's own mesh, or it blocks the light");
        }

        void DrawLight3D(Light3DComponent& light, Entity, EditorContext&)
        {
            constexpr ImGuiSliderFlags clamp = ImGuiSliderFlags_AlwaysClamp;

            EditorUI::EnumCombo<Light3DType>("Type", light.Type, magic_enum::enum_values<Light3DType>());
            ImGui::ColorEdit3("Color", glm::value_ptr(light.Color));
            ImGui::DragFloat("Intensity", &light.Intensity, 0.01f, 0.0f, MaxFloat, "%.2f", clamp);

            if (light.Type == Light3DType::Directional)
            {
                ImGui::TextDisabled("Shines along the entity's local -Z axis "
                                    "like the sun, its position does not matter");
                DrawLightShadows(light);
                return;
            }

            ImGui::DragFloat("Range", &light.Range, 0.05f, 0.0f, MaxFloat, "%.2f", clamp);
            ImGui::SetItemTooltip("Full strength at the light, fading out to nothing at this distance");

            if (light.Type == Light3DType::Spot)
            {
                const f32 maxDegrees = glm::degrees(Light3D::MaxSpotAngle);

                f32 outerDegrees = glm::degrees(light.OuterAngle);
                if (ImGui::DragFloat("Outer Angle", &outerDegrees, 0.5f, 0.0f, maxDegrees, "%.1f deg", clamp))
                    light.OuterAngle = glm::radians(outerDegrees);
                if (light.CastShadows && outerDegrees > 160.0f)
                    ImGui::SetItemTooltip("Shadows cover at most 160 degrees of the cone");

                f32 innerDegrees = glm::degrees(light.InnerAngle);
                if (ImGui::DragFloat("Inner Angle", &innerDegrees, 0.5f, 0.0f, outerDegrees, "%.1f deg", clamp))
                    light.InnerAngle = glm::radians(innerDegrees);
                ImGui::SetItemTooltip("Full strength inside this cone, fading out towards the outer angle");

                light.InnerAngle = std::min(light.InnerAngle, light.OuterAngle);

                ImGui::TextDisabled("Shines along the entity's local -Z axis, turn it with the rotation");
            }

            DrawLightShadows(light);
        }

        void DrawParticleEmitter(ParticleEmitterComponent& emitter, Entity, EditorContext& context)
        {
            EditorUI::AssetReferenceField("Particle System", AssetType::ParticleSystem, emitter.System,
                                          context.SelectionContext);
            if (!emitter.System.IsSet())
                ImGui::TextDisabled("Create one in the Assets panel: Create > Particle System");

            ImGui::Checkbox("Play On Start", &emitter.PlayOnStart);
            ImGui::SetItemTooltip("Start emitting when the scene starts playing");

            ImGui::DragScalar("Seed", ImGuiDataType_U32, &emitter.Seed, 1.0f);
            ImGui::SetItemTooltip("0 picks a new random seed on every start; any other value makes the effect "
                                  "play the same way every time");

            ImGui::DragInt("Sorting Layer", &emitter.SortingLayer, 0.1f);
            ImGui::SetItemTooltip("Draw order among sprites, higher layers draw on top");
        }

        bool EditPhysicsMaterial(const char* label, Ref<PhysicsMaterial2DAsset>& material,
                                 Selection& selection, const char* noneText)
        {
            UUID handle = material ? material->GetHandle() : UUID(0);
            if (!EditorUI::AssetReferenceField(label, AssetType::PhysicsMaterial2D, handle, selection, noneText))
                return false;

            material = handle.IsSet() ? AssetManager::Load<PhysicsMaterial2DAsset>(handle) : nullptr;
            return true;
        }

        bool DrawColliderSettings(f32& density, bool& isSensor, Ref<PhysicsMaterial2DAsset>& material,
                                  Selection& selection)
        {
            bool changed = ImGui::DragFloat("Density", &density, 0.05f, 0.0f, MaxFloat);
            changed |= EditPhysicsMaterial("Material", material, selection, "None (from Rigidbody)");
            changed |= ImGui::Checkbox("Is Sensor", &isSensor);
            return changed;
        }

        bool DrawCollisionMask(const char* label, u32& mask)
        {
            const char* preview = mask == PhysicsLayers::AllLayers ? "Everything"
                                : mask == 0                        ? "Nothing"
                                                                   : "Mixed";

            if (!ImGui::BeginCombo(label, preview)) return false;

            const u32 before = mask;

            if (ImGui::Button("All"))
                mask = PhysicsLayers::AllLayers;
            ImGui::SameLine();
            if (ImGui::Button("None"))
                mask = 0;

            for (u32 layer = 0; layer < PhysicsLayers::Count; ++layer)
            {
                ImGui::PushID(static_cast<i32>(layer));

                bool enabled = (mask & PhysicsLayers::ToBit(layer)) != 0;
                if (ImGui::Checkbox(std::format("Layer {}", layer).c_str(), &enabled))
                    mask = enabled ? (mask | PhysicsLayers::ToBit(layer)) : (mask & ~PhysicsLayers::ToBit(layer));

                ImGui::PopID();
            }

            ImGui::EndCombo();
            return mask != before;
        }

        void DrawRigidbody2D(Rigidbody2DComponent& rigidbody, const Entity entity, EditorContext& context)
        {
            bool changed = EditorUI::EnumCombo<Rigidbody2DComponent::BodyType>(
                "Body Type", rigidbody.Type, magic_enum::enum_values<Rigidbody2DComponent::BodyType>());
            changed |= ImGui::Checkbox("Fixed Rotation", &rigidbody.FixedRotation);
            changed |= ImGui::DragFloat("Gravity Scale", &rigidbody.GravityScale, 0.05f);

            i32 layer = static_cast<i32>(rigidbody.Layer);
            if (ImGui::SliderInt("Layer", &layer, 0, static_cast<i32>(PhysicsLayers::Count) - 1))
            {
                rigidbody.Layer = static_cast<u32>(layer);
                changed = true;
            }
            changed |= DrawCollisionMask("Collides with", rigidbody.CollisionMask);

            changed |= EditPhysicsMaterial("Material", rigidbody.Material, context.SelectionContext, "None (default)");

            if (changed && rigidbody.HasRuntimeBody())
                entity.GetScene().GetPhysics().RebuildRuntimeBody(entity);
        }

        void DrawBoxCollider2D(BoxCollider2DComponent& collider, const Entity entity, EditorContext& context)
        {
            bool changed = ImGui::DragFloat2("Offset", glm::value_ptr(collider.Offset), 0.02f);
            changed |= ImGui::DragFloat2("Size", glm::value_ptr(collider.Size), 0.02f, 0.01f, MaxFloat);
            changed |= DrawColliderSettings(collider.Density, collider.IsSensor, collider.Material,
                                            context.SelectionContext);

            if (changed && entity.GetScene().IsRunning())
                entity.GetScene().GetPhysics().RebuildRuntimeBody(entity);
        }

        void DrawCircleCollider2D(CircleCollider2DComponent& collider, const Entity entity, EditorContext& context)
        {
            bool changed = ImGui::DragFloat2("Offset", glm::value_ptr(collider.Offset), 0.02f);
            changed |= ImGui::DragFloat("Radius", &collider.Radius, 0.02f, 0.01f, MaxFloat);
            changed |= DrawColliderSettings(collider.Density, collider.IsSensor, collider.Material,
                                            context.SelectionContext);

            if (changed && entity.GetScene().IsRunning())
                entity.GetScene().GetPhysics().RebuildRuntimeBody(entity);
        }

        void DrawTilemapCollider2D(TilemapCollider2DComponent& collider, const Entity entity, EditorContext& context)
        {
            const bool changed = DrawColliderSettings(collider.Density, collider.IsSensor,
                                                      collider.Material, context.SelectionContext);
            if (changed && entity.GetScene().IsRunning())
                entity.GetScene().GetPhysics().RebuildRuntimeBody(entity);

            ImGui::Spacing();

            if (const auto* tilemap = entity.TryGetComponent<TilemapComponent>())
            {
                const std::vector<CellRect> rects = MergeCollidingCells(*tilemap, IsCollidingTile);

                usize cells = 0;
                for (const CellRect& rect : rects)
                    cells += static_cast<usize>(rect.Size.x) * static_cast<usize>(rect.Size.y);

                ImGui::TextDisabled("%zu colliding tiles merged into %zu boxes", cells, rects.size());
                ImGui::SetItemTooltip("Tiles collide when their tileset sets Collision to Full");
            } else
                EditorUI::ErrorText("Needs a Tilemap on the same entity");

            if (!entity.HasComponent<Rigidbody2DComponent>())
                ImGui::TextDisabled("Add a Rigidbody 2D (usually Static) so it takes part in physics");
        }

        bool DrawAxisLocks(const char* label, glm::bvec3& locks)
        {
            constexpr std::array<const char*, 3> axes{ "X", "Y", "Z" };

            ImGui::PushID(label);
            ImGui::TextUnformatted(label);

            bool changed = false;
            for (glm::length_t i = 0; i < 3; ++i)
            {
                ImGui::SameLine();
                bool locked = locks[i];
                if (!ImGui::Checkbox(axes[static_cast<usize>(i)], &locked)) continue;

                locks[i] = locked;
                changed = true;
            }

            ImGui::PopID();
            return changed;
        }

        bool EditPhysicsMaterial3D(const char* label, Ref<PhysicsMaterial3DAsset>& material,
                                   Selection& selection, const char* noneText)
        {
            UUID handle = material ? material->GetHandle() : UUID(0);
            if (!EditorUI::AssetReferenceField(label, AssetType::PhysicsMaterial3D, handle, selection, noneText))
                return false;

            material = handle.IsSet() ? AssetManager::Load<PhysicsMaterial3DAsset>(handle) : nullptr;
            return true;
        }

        void RebuildWhileRunning(const Entity entity, const bool changed)
        {
            if (changed && entity.GetScene().IsRunning())
                entity.GetScene().GetPhysics().RebuildRuntimeBody(entity);
        }

        void DrawRigidbody3DHint(const Entity entity)
        {
            if (!FindRigidbody3DOwner(entity).IsValid())
                ImGui::TextDisabled("Add a Rigidbody 3D here or on a parent so it takes part in physics");
        }

        bool DrawCollider3DSettings(Ref<PhysicsMaterial3DAsset>& material, bool& isSensor, EditorContext& context)
        {
            bool changed = EditPhysicsMaterial3D("Material", material, context.SelectionContext, "None (from Rigidbody)");
            changed |= ImGui::Checkbox("Is Sensor", &isSensor);
            ImGui::SetItemTooltip("Reports overlaps as sensor events instead of blocking other bodies");
            return changed;
        }

        void DrawRigidbody3D(Rigidbody3DComponent& rigidbody, const Entity entity, EditorContext& context)
        {
            bool changed = EditorUI::EnumCombo<Rigidbody3DComponent::BodyType>(
                "Body Type", rigidbody.Type, magic_enum::enum_values<Rigidbody3DComponent::BodyType>());

            ImGui::BeginDisabled(rigidbody.Type != Rigidbody3DComponent::BodyType::Dynamic);
            changed |= ImGui::DragFloat("Mass", &rigidbody.Mass, 0.05f, Rigidbody3DComponent::MinMass, MaxFloat,
                                        "%.2f kg", ImGuiSliderFlags_AlwaysClamp);
            changed |= ImGui::DragFloat("Linear Damping", &rigidbody.LinearDamping, 0.01f, 0.0f, 10.0f, "%.2f",
                                        ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetItemTooltip("Slows movement down over time, like air resistance");
            changed |= ImGui::DragFloat("Angular Damping", &rigidbody.AngularDamping, 0.01f, 0.0f, 10.0f, "%.2f",
                                        ImGuiSliderFlags_AlwaysClamp);
            changed |= ImGui::DragFloat("Gravity Scale", &rigidbody.GravityScale, 0.05f);
            changed |= ImGui::Checkbox("Continuous Collision", &rigidbody.ContinuousCollision);
            ImGui::SetItemTooltip("For fast, small bodies like bullets: sweeps them so they cannot pass through "
                                  "thin walls between two steps");
            changed |= DrawAxisLocks("Lock Position", rigidbody.LockPosition);
            changed |= DrawAxisLocks("Lock Rotation", rigidbody.LockRotation);
            ImGui::EndDisabled();

            i32 layer = static_cast<i32>(rigidbody.Layer);
            if (ImGui::SliderInt("Layer", &layer, 0, static_cast<i32>(PhysicsLayers::Count) - 1))
            {
                rigidbody.Layer = static_cast<u32>(layer);
                changed = true;
            }
            changed |= DrawCollisionMask("Collides with", rigidbody.CollisionMask);
            changed |= EditPhysicsMaterial3D("Material", rigidbody.Material, context.SelectionContext, "None (default)");

            RebuildWhileRunning(entity, changed);

            if (!HasBodyCollider3D(entity))
                ImGui::TextDisabled("Add a 3D collider here or on a child to give the body a shape");
        }

        void DrawBoxCollider3D(BoxCollider3DComponent& collider, const Entity entity, EditorContext& context)
        {
            bool changed = ImGui::DragFloat3("Center", glm::value_ptr(collider.Center), 0.02f);
            changed |= ImGui::DragFloat3("Size", glm::value_ptr(collider.Size), 0.02f, MinColliderExtent, MaxFloat);
            changed |= DrawCollider3DSettings(collider.Material, collider.IsSensor, context);
            RebuildWhileRunning(entity, changed);
            DrawRigidbody3DHint(entity);
        }

        void DrawSphereCollider3D(SphereCollider3DComponent& collider, const Entity entity, EditorContext& context)
        {
            bool changed = ImGui::DragFloat3("Center", glm::value_ptr(collider.Center), 0.02f);
            changed |= ImGui::DragFloat("Radius", &collider.Radius, 0.02f, MinColliderExtent, MaxFloat);
            changed |= DrawCollider3DSettings(collider.Material, collider.IsSensor, context);
            RebuildWhileRunning(entity, changed);
            DrawRigidbody3DHint(entity);
        }

        void DrawCapsuleCollider3D(CapsuleCollider3DComponent& collider, const Entity entity, EditorContext& context)
        {
            bool changed = ImGui::DragFloat3("Center", glm::value_ptr(collider.Center), 0.02f);
            changed |= ImGui::DragFloat("Radius", &collider.Radius, 0.02f, MinColliderExtent, MaxFloat);
            changed |= ImGui::DragFloat("Height", &collider.Height, 0.02f, MinColliderExtent, MaxFloat);
            ImGui::SetItemTooltip("Total height including both rounded ends; below twice the radius it is a sphere");
            changed |= EditorUI::EnumCombo<ColliderAxis>("Axis", collider.Axis, magic_enum::enum_values<ColliderAxis>());
            changed |= DrawCollider3DSettings(collider.Material, collider.IsSensor, context);
            RebuildWhileRunning(entity, changed);
            DrawRigidbody3DHint(entity);
        }

        void DrawConvexHullCollider3D(ConvexHullCollider3DComponent& collider,
                                      const Entity entity, EditorContext& context)
        {
            bool changed = EditorUI::AssetReferenceField("Mesh", AssetType::Mesh, collider.Mesh,
                                                         context.SelectionContext, "None");
            ImGui::SetItemTooltip("The hull wraps all vertices of this mesh; a simple version of the model is faster");
            changed |= DrawCollider3DSettings(collider.Material, collider.IsSensor, context);
            RebuildWhileRunning(entity, changed);

            if (!collider.Mesh.IsSet())
                ImGui::TextDisabled("Pick a mesh, e.g. from a model in the Assets panel");
            DrawRigidbody3DHint(entity);
        }

        void DrawMeshCollider3D(MeshCollider3DComponent& collider, const Entity entity, EditorContext& context)
        {
            bool changed = EditorUI::AssetReferenceField("Mesh", AssetType::Mesh, collider.Mesh,
                                                         context.SelectionContext, "None");
            ImGui::SetItemTooltip("Collides with exactly these triangles; use a low-poly collision mesh where you can");
            changed |= DrawCollider3DSettings(collider.Material, collider.IsSensor, context);
            RebuildWhileRunning(entity, changed);

            if (!collider.Mesh.IsSet())
                ImGui::TextDisabled("Pick a mesh, e.g. from a model in the Assets panel");

            const Entity owner = FindRigidbody3DOwner(entity);
            if (owner.IsValid() && owner.GetComponent<Rigidbody3DComponent>().Type != Rigidbody3DComponent::BodyType::Static)
            {
                EditorUI::ErrorText("Only static bodies can use exact triangles; this one uses the convex hull of "
                                    "the mesh instead");
            }
            DrawRigidbody3DHint(entity);
        }

        void DrawCharacterController3D(CharacterController3DComponent& controller, const Entity entity, EditorContext&)
        {
            bool changed = ImGui::DragFloat3("Center", glm::value_ptr(controller.Center), 0.02f);
            changed |= ImGui::DragFloat("Radius", &controller.Radius, 0.02f, MinColliderExtent, MaxFloat);
            changed |= ImGui::DragFloat("Height", &controller.Height, 0.02f, MinColliderExtent, MaxFloat);
            ImGui::SetItemTooltip("Total height including both rounded ends; the capsule always stands upright");
            changed |= ImGui::DragFloat("Slope Limit", &controller.SlopeLimit, 0.5f, 0.0f, 89.0f, "%.1f deg",
                                        ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetItemTooltip("The steepest slope it can walk up");
            changed |= ImGui::DragFloat("Step Offset", &controller.StepOffset, 0.01f, 0.0f, MaxFloat, "%.2f",
                                        ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetItemTooltip("The highest step it climbs without jumping");
            changed |= ImGui::DragFloat("Skin Width", &controller.SkinWidth, 0.001f, 0.001f, 0.5f, "%.3f",
                                        ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetItemTooltip("Gap kept to other colliders: too small and it can get stuck, too large and it floats");
            changed |= ImGui::DragFloat("Mass", &controller.Mass, 0.5f, CharacterController3DComponent::MinMass,
                                        MaxFloat, "%.1f kg", ImGuiSliderFlags_AlwaysClamp);
            changed |= ImGui::DragFloat("Push Strength", &controller.PushStrength, 1.0f, 0.0f, MaxFloat, "%.0f N",
                                        ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetItemTooltip("The strongest push it gives to dynamic bodies in its way");

            i32 layer = static_cast<i32>(controller.Layer);
            if (ImGui::SliderInt("Layer", &layer, 0, static_cast<i32>(PhysicsLayers::Count) - 1))
            {
                controller.Layer = static_cast<u32>(layer);
                changed = true;
            }
            changed |= DrawCollisionMask("Collides with", controller.CollisionMask);

            RebuildWhileRunning(entity, changed);

            if (entity.HasComponent<Rigidbody3DComponent>())
            {
                EditorUI::ErrorText("A Character Controller 3D moves on its own; with a Rigidbody 3D on the same "
                                    "entity the controller is skipped");
            }
        }

        void DrawAudioSpatial(AudioSpatialSettings& spatial)
        {
            constexpr ImGuiSliderFlags clamp = ImGuiSliderFlags_AlwaysClamp;

            ImGui::SeparatorText("3D Sound");

            const char* blendFormat = spatial.SpatialBlend <= 0.0f ? "2D" : spatial.SpatialBlend >= 1.0f ? "3D" : "%.2f";
            ImGui::SliderFloat("Spatial Blend", &spatial.SpatialBlend, 0.0f, 1.0f, blendFormat, clamp);
            ImGui::SetItemTooltip("2D plays the clip as it is; 3D places it at the entity, quieter with distance "
                                  "and panned to its side");
            if (spatial.SpatialBlend <= 0.0f) return;

            ImGui::DragFloat("Min Distance", &spatial.MinDistance, 0.05f, AudioSpatialSettings::MinRange, MaxFloat,
                             "%.2f m", clamp);
            ImGui::SetItemTooltip("Full volume up to this distance");
            ImGui::DragFloat("Max Distance", &spatial.MaxDistance, 0.1f, spatial.MinDistance, MaxFloat, "%.1f m", clamp);
            ImGui::SetItemTooltip("Silent from this distance on");

            EditorUI::EnumCombo<AudioRolloff>("Rolloff", spatial.Rolloff, magic_enum::enum_values<AudioRolloff>());
            ImGui::SetItemTooltip("Logarithmic sounds natural, Linear fades evenly, Exponential drops quickly "
                                  "near the source");

            ImGui::DragFloat("Doppler", &spatial.DopplerLevel, 0.01f, 0.0f, AudioSpatialSettings::MaxDopplerLevel,
                             "%.2f", clamp);
            ImGui::SetItemTooltip("How much the pitch shifts when the source or the listener moves fast; 0 turns it off");
            ImGui::DragFloat("Spread", &spatial.Spread, 1.0f, 0.0f, AudioSpatialSettings::MaxAngle, "%.0f deg", clamp);
            ImGui::SetItemTooltip("0 pans fully to the source's side, 360 keeps it centered");

            if (ImGui::TreeNodeEx("Cone", ImGuiTreeNodeFlags_SpanAvailWidth))
            {
                ImGui::DragFloat("Inner Angle", &spatial.ConeInnerAngle, 0.5f, 0.0f, AudioSpatialSettings::MaxAngle,
                                 "%.0f deg", clamp);
                ImGui::SetItemTooltip("Full volume inside this cone around the entity's -Z axis");
                ImGui::DragFloat("Outer Angle", &spatial.ConeOuterAngle, 0.5f, spatial.ConeInnerAngle,
                                 AudioSpatialSettings::MaxAngle, "%.0f deg", clamp);
                ImGui::SetItemTooltip("Outside this cone the volume is the outer volume; 360 turns the cone off");
                ImGui::SliderFloat("Outer Volume", &spatial.ConeOuterVolume, 0.0f, 1.0f, "%.2f", clamp);
                ImGui::TreePop();
            }

            spatial = spatial.Sanitized();
        }

        void DrawAudioSource(AudioSourceComponent& source, const Entity entity, EditorContext& context)
        {
            EditorUI::AssetReferenceField("Clip", AssetType::AudioClip, source.Clip, context.SelectionContext);
            ImGui::SliderFloat("Volume", &source.Volume, 0.0f, 1.0f, "%.2f");
            ImGui::DragFloat("Pitch", &source.Pitch, 0.01f, 0.01f, 4.0f, "%.2f");
            ImGui::Checkbox("Loop", &source.Loop);
            ImGui::Checkbox("Play On Start", &source.PlayOnStart);

            DrawAudioSpatial(source.Spatial);

            ImGui::Separator();

            if (entity.GetScene().IsRunning())
            {
                const bool playing = source.IsPlaying();
                if (ImGui::Button(playing ? "Stop###playback" : "Play###playback"))
                {
                    if (playing)
                        source.Stop();
                    else
                        source.Play();
                }
                return;
            }

            AudioSourcePreview& preview = context.AudioPreview;
            const bool previewing = preview.IsPlaying(entity);

            ImGui::BeginDisabled(!source.Clip.IsSet());
            if (ImGui::Button(previewing ? "Stop Preview###preview" : "Preview###preview"))
            {
                if (previewing)
                    preview.Stop();
                else
                    preview.Play(entity, source);
            }
            ImGui::EndDisabled();
            ImGui::SetItemTooltip("Plays the clip with this volume, pitch and loop; the 3D settings apply in play mode");
        }

        void DrawAudioListener(AudioListenerComponent& listener, const Entity entity, EditorContext&)
        {
            ImGui::SliderFloat("Volume", &listener.Volume, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetItemTooltip("Scales everything the game plays");

            usize listeners = 0;
            entity.GetScene().Each<AudioListenerComponent>([&listeners](const Entity other, AudioListenerComponent&)
            {
                if (other.IsActiveInHierarchy())
                    ++listeners;
            });

            if (listeners > 1)
                EditorUI::ErrorText("%zu audio listeners in the scene, only one of them is used", listeners);
            else
                ImGui::TextDisabled("Hears the 3D sounds; without a listener the main camera hears them");
        }

        void DrawAnimator(AnimatorComponent& animator, const Entity entity, EditorContext& context)
        {
            EditorUI::AssetReferenceField("Controller", AssetType::AnimatorController,
                                          animator.Controller, context.SelectionContext);
            ImGui::DragFloat("Speed", &animator.Speed, 0.01f, 0.0f, 10.0f, "%.2fx", ImGuiSliderFlags_AlwaysClamp);
            ImGui::Checkbox("Play on Start", &animator.PlayOnStart);

            if (!entity.HasComponent<SpriteRendererComponent>())
                EditorUI::ErrorText("Needs a Sprite Renderer to show its frames");

            if (!entity.GetScene().IsRunning()) return;

            ImGui::Separator();

            const std::string state = animator.GetCurrentState();
            ImGui::Text("State: %s", state.empty() ? "None" : state.c_str());
            ImGui::ProgressBar(animator.GetNormalizedTime(), ImVec2(-FLT_MIN, 0.0f),
                               animator.IsPlaying() ? "Playing" : "Stopped");

            if (!animator.Controller.IsSet()) return;

            const Ref<AnimatorControllerAsset> controller = AssetManager::Load<AnimatorControllerAsset>(animator.Controller);
            for (u32 i = 0; i < controller->GetStateCount(); ++i)
            {
                const std::string& name = controller->GetState(i).Name;

                ImGui::PushID(static_cast<i32>(i));
                if (i > 0)
                    ImGui::SameLine();
                if (ImGui::SmallButton(name.c_str()))
                    animator.Play(name, true);
                ImGui::PopID();
            }
        }

        bool IsInsideCanvas(const Entity entity)
        {
            for (Entity parent = entity.GetParent(); parent.IsValid(); parent = parent.GetParent())
            {
                if (parent.HasComponent<CanvasComponent>())
                    return true;
            }
            return false;
        }

        struct AnchorPreset
        {
            const char* Name;
            f32 MinX, MinY, MaxX, MaxY;
        };

        constexpr std::array AnchorPresets{
            AnchorPreset{ "Top Left",       0.0f, 1.0f, 0.0f, 1.0f },
            AnchorPreset{ "Top Center",     0.5f, 1.0f, 0.5f, 1.0f },
            AnchorPreset{ "Top Right",      1.0f, 1.0f, 1.0f, 1.0f },
            AnchorPreset{ "Middle Left",    0.0f, 0.5f, 0.0f, 0.5f },
            AnchorPreset{ "Center",         0.5f, 0.5f, 0.5f, 0.5f },
            AnchorPreset{ "Middle Right",   1.0f, 0.5f, 1.0f, 0.5f },
            AnchorPreset{ "Bottom Left",    0.0f, 0.0f, 0.0f, 0.0f },
            AnchorPreset{ "Bottom Center",  0.5f, 0.0f, 0.5f, 0.0f },
            AnchorPreset{ "Bottom Right",   1.0f, 0.0f, 1.0f, 0.0f },
            AnchorPreset{ "Stretch Top",    0.0f, 1.0f, 1.0f, 1.0f },
            AnchorPreset{ "Stretch Middle", 0.0f, 0.5f, 1.0f, 0.5f },
            AnchorPreset{ "Stretch Bottom", 0.0f, 0.0f, 1.0f, 0.0f },
            AnchorPreset{ "Stretch Left",   0.0f, 0.0f, 0.0f, 1.0f },
            AnchorPreset{ "Stretch Center", 0.5f, 0.0f, 0.5f, 1.0f },
            AnchorPreset{ "Stretch Right",  1.0f, 0.0f, 1.0f, 1.0f },
            AnchorPreset{ "Stretch All",    0.0f, 0.0f, 1.0f, 1.0f }
        };

        bool Matches(const AnchorPreset& preset, const RectTransformComponent& transform)
        {
            return transform.AnchorMin == glm::vec2(preset.MinX, preset.MinY) &&
                   transform.AnchorMax == glm::vec2(preset.MaxX, preset.MaxY);
        }

        void ApplyPreset(const AnchorPreset& preset, RectTransformComponent& transform)
        {
            const glm::vec2 min{ preset.MinX, preset.MinY };
            const glm::vec2 max{ preset.MaxX, preset.MaxY };

            for (glm::length_t axis = 0; axis < 2; ++axis)
            {
                const bool wasStretched = transform.AnchorMin[axis] != transform.AnchorMax[axis];
                const bool stretched = min[axis] != max[axis];

                transform.Pivot[axis] = stretched ? 0.5f : min[axis];
                transform.Position[axis] = 0.0f;

                if (stretched)
                    transform.Size[axis] = 0.0f;
                else if (wasStretched)
                    transform.Size[axis] = 100.0f;
            }

            transform.AnchorMin = min;
            transform.AnchorMax = max;
        }

        void DrawRectTransform(RectTransformComponent& transform, const Entity entity, EditorContext&)
        {
            if (!IsInsideCanvas(entity))
                EditorUI::ErrorTextWrapped("Not inside a Canvas: move it below an entity with a Canvas to show it");

            const auto preset = std::ranges::find_if(AnchorPresets, [&](const AnchorPreset& candidate)
            {
                return Matches(candidate, transform);
            });

            if (ImGui::BeginCombo("Anchors", preset != AnchorPresets.end() ? preset->Name : "Custom"))
            {
                for (usize i = 0; i < AnchorPresets.size(); ++i)
                {
                    if (i == 9 || i == 12 || i == 15)
                        ImGui::Separator();

                    if (ImGui::Selectable(AnchorPresets[i].Name, Matches(AnchorPresets[i], transform)))
                        ApplyPreset(AnchorPresets[i], transform);
                }
                ImGui::EndCombo();
            }

            ImGui::DragFloat2("Position", glm::value_ptr(transform.Position), 1.0f);
            ImGui::DragFloat2("Size", glm::value_ptr(transform.Size), 1.0f);
            ImGui::SetItemTooltip("With stretching anchors: what is added to the stretched span "
                                  "(negative values leave a margin)");

            if (ImGui::TreeNode("Anchors and Pivot"))
            {
                ImGui::DragFloat2("Anchor Min", glm::value_ptr(transform.AnchorMin), 0.01f, 0.0f, 1.0f);
                ImGui::DragFloat2("Anchor Max", glm::value_ptr(transform.AnchorMax), 0.01f, 0.0f, 1.0f);
                ImGui::DragFloat2("Pivot", glm::value_ptr(transform.Pivot), 0.01f, 0.0f, 1.0f);
                ImGui::TreePop();
            }
        }

        void DrawCanvas(CanvasComponent& canvas, const Entity entity, EditorContext&)
        {
            if (IsInsideCanvas(entity))
                ImGui::TextDisabled("Inside another canvas: laid out as one of its elements");

            EditorUI::EnumCombo<CanvasComponent::ScaleMode>("Scale Mode", canvas.Scaling,
                                                            magic_enum::enum_values<CanvasComponent::ScaleMode>());

            if (canvas.Scaling == CanvasComponent::ScaleMode::ScaleWithScreenSize)
            {
                ImGui::DragFloat2("Reference Resolution", glm::value_ptr(canvas.ReferenceResolution),
                                  1.0f, 1.0f, MaxFloat, "%.0f");
                ImGui::SliderFloat("Match", &canvas.MatchWidthOrHeight, 0.0f, 1.0f, "%.2f");
                ImGui::SetItemTooltip("Which side the scale follows when the screen's shape differs from the "
                                      "reference: 0 the width, 1 the height");
            } else
                ImGui::DragFloat("Scale Factor", &canvas.ScaleFactor, 0.01f, 0.01f, 100.0f);

            ImGui::DragInt("Sort Order", &canvas.SortOrder, 0.1f);
            ImGui::SetItemTooltip("Canvases with a higher order are drawn over those with a lower one");
        }

        void DrawImage(ImageComponent& image, const Entity entity, EditorContext& context)
        {
            ImGui::ColorEdit4("Color", glm::value_ptr(image.Color));

            EditorUI::SpriteAssetField("Sprite", image.Sprite, context.SelectionContext);

            EditorUI::EnumCombo<ImageComponent::DrawMode>("Mode", image.Mode,
                                                          magic_enum::enum_values<ImageComponent::DrawMode>());

            if (image.Mode == ImageComponent::DrawMode::Sliced)
            {
                ImGui::DragFloat4("Border", glm::value_ptr(image.Border), 0.5f, 0.0f, MaxFloat, "%.0f");
                ImGui::SetItemTooltip("Left, bottom, right, top in texture pixels: these parts keep their size, "
                                      "the middle stretches");
            }

            auto* transform = entity.TryGetComponent<RectTransformComponent>();
            ImGui::BeginDisabled(!image.Sprite || transform == nullptr);
            if (ImGui::Button("Set Native Size") && image.Sprite && transform != nullptr)
                transform->Size = image.Sprite->GetPixelSize();
            ImGui::EndDisabled();
            ImGui::SetItemTooltip("Makes the element as large as the sprite's pixels (in canvas units)");
        }

        void DrawButton(ButtonComponent& button, const Entity entity, EditorContext&)
        {
            ImGui::Checkbox("Interactable", &button.Interactable);

            ImGui::ColorEdit4("Normal", glm::value_ptr(button.NormalColor));
            ImGui::ColorEdit4("Hovered", glm::value_ptr(button.HoveredColor));
            ImGui::ColorEdit4("Pressed", glm::value_ptr(button.PressedColor));
            ImGui::ColorEdit4("Disabled", glm::value_ptr(button.DisabledColor));

            if (!entity.HasComponent<ImageComponent>())
                ImGui::TextDisabled("Add an Image to see the button and its tint");

            ImGui::Spacing();
            EditorUI::ScriptEventField("On Click", button.OnClick, entity.GetScene());

            if (!entity.GetScene().IsRunning()) return;

            const char* state = !button.Interactable             ? "Disabled"
                              : button.Pressed && button.Hovered ? "Pressed"
                              : button.Hovered                   ? "Hovered"
                                                                 : "Normal";
            ImGui::Text("State: %s", state);
        }

        template<typename T, usize N>
        bool SegmentedEnum(const char* label, T& value, const std::array<T, N>& options)
        {
            ImGui::PushID(label);

            const f32 spacing = ImGui::GetStyle().ItemInnerSpacing.x;
            const f32 width = (ImGui::CalcItemWidth() - spacing * static_cast<f32>(N - 1)) / static_cast<f32>(N);

            bool changed = false;
            for (usize i = 0; i < N; ++i)
            {
                if (i > 0)
                    ImGui::SameLine(0.0f, spacing);

                const bool selected = options[i] == value;
                const EditorUI::ScopedStyleColor highlight(ImGuiCol_Button,
                                                           ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive), selected);

                const std::string name(magic_enum::enum_name(options[i]));
                if (ImGui::Button(name.c_str(), ImVec2(width, 0.0f)) && !selected)
                {
                    value = options[i];
                    changed = true;
                }
            }

            ImGui::SameLine(0.0f, spacing);
            ImGui::TextUnformatted(label);

            ImGui::PopID();
            return changed;
        }

        void DrawTextComponent(TextComponent& text, Entity, EditorContext& context)
        {
            const ImVec2 size{ -FLT_MIN, ImGui::GetTextLineHeightWithSpacing() * 4.0f };
            ImGui::InputTextMultiline("##text", &text.Text, size);

            EditorUI::AssetReferenceField("Font", AssetType::Font, text.Font, context.SelectionContext,
                                          "Inter (built-in)");

            ImGui::DragFloat("Font Size", &text.FontSize, 0.25f, 1.0f, 1000.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetItemTooltip("In canvas units: scales with the canvas like the Rect Transform");

            ImGui::ColorEdit4("Color", glm::value_ptr(text.Color));

            SegmentedEnum("Horizontal", text.Horizontal, magic_enum::enum_values<HorizontalAlignment>());
            SegmentedEnum("Vertical", text.Vertical, magic_enum::enum_values<VerticalAlignment>());

            ImGui::Checkbox("Rich Text", &text.RichText);
            ImGui::SetItemTooltip("Tags: <b>, <i>, <u>, <s> and <color=#RRGGBB> or <color=#RRGGBBAA> or "
                                  "<color=red>, each closed with </b>, </color> and so on");

            ImGui::Checkbox("Word Wrap", &text.WordWrap);
            ImGui::SetItemTooltip("Break lines at spaces to stay within the rectangle's width");

            SegmentedEnum("Overflow", text.Overflow, magic_enum::enum_values<TextOverflow>());
            ImGui::SetItemTooltip("Overflow: drawn past the edges\nClip: cut off at the edges\n"
                                  "Shrink: made smaller until it fits");

            if (text.Overflow == TextOverflow::Shrink)
            {
                ImGui::DragFloat("Min Size", &text.MinFontSize, 0.25f, 1.0f, text.FontSize, "%.1f",
                                 ImGuiSliderFlags_AlwaysClamp);
                ImGui::SetItemTooltip("Shrink stops here, the text overflows below it");
            }

            if (text.Font.IsSet() && AssetManager::LoadFont(text.Font)->GetState() == AssetLoadState::Failed)
                EditorUI::ErrorTextWrapped("This font cannot be loaded, the built-in one is shown instead");
        }

        template<typename T, auto DrawFn>
        constexpr ComponentInspector Inspect(const char* name, const EditorIcon icon,
                                             const ComponentCategory category, const bool removable = true)
        {
            return {
                .Name      = name,
                .Icon      = icon,
                .Category  = category,
                .Removable = removable,
                .TypeId    = ComponentTypeId<T>(),
                .Has       = [](const Entity entity) { return entity.HasComponent<T>(); },
                .Add       = [](const Entity entity) { entity.AddComponent<T>(); },
                .Remove    = [](const Entity entity) { entity.RemoveComponent<T>(); },
                .Reset     = [](const Entity entity) { ResetComponent(entity.GetComponent<T>()); },
                .Draw      = [](const Entity entity, EditorContext& context)
                {
                    DrawFn(entity.GetComponent<T>(), entity, context);
                }
            };
        }

        template<typename T, auto DrawFn>
        constexpr ComponentInspector InspectUIElement(const char* name, const EditorIcon icon)
        {
            ComponentInspector inspector = Inspect<T, DrawFn>(name, icon, ComponentCategory::UI);
            inspector.Add = [](const Entity entity)
            {
                if (!entity.HasComponent<RectTransformComponent>())
                    entity.AddComponent<RectTransformComponent>();
                entity.AddComponent<T>();
            };
            return inspector;
        }

        constexpr ComponentInspector InspectTransform()
        {
            ComponentInspector inspector = Inspect<TransformComponent, DrawTransform>(
                "Transform", EditorIcon::ComponentTransform, ComponentCategory::None, false);
            inspector.Has = [](const Entity entity)
            {
                return entity.HasComponent<TransformComponent>() && !entity.HasComponent<RectTransformComponent>();
            };
            return inspector;
        }

        constexpr std::array Inspectors{
            InspectTransform(),
            Inspect<SpriteRendererComponent, DrawSpriteRenderer>("Sprite Renderer", EditorIcon::ComponentSprite, ComponentCategory::Rendering),
            Inspect<TilemapComponent, DrawTilemap>("Tilemap", EditorIcon::ComponentTilemap, ComponentCategory::Rendering),
            Inspect<MeshRendererComponent, DrawMeshRenderer>("Mesh Renderer", EditorIcon::ComponentMeshRenderer, ComponentCategory::Rendering),
            Inspect<CameraComponent, DrawCamera>("Camera", EditorIcon::ComponentCamera, ComponentCategory::Rendering),
            Inspect<Light2DComponent, DrawLight2D>("Light 2D", EditorIcon::ComponentLight2D, ComponentCategory::Lighting),
            Inspect<Light3DComponent, DrawLight3D>("Light 3D", EditorIcon::ComponentLight3D, ComponentCategory::Lighting),
            Inspect<Rigidbody2DComponent, DrawRigidbody2D>("Rigidbody 2D", EditorIcon::ComponentRigidbody2D, ComponentCategory::Physics2D),
            Inspect<BoxCollider2DComponent, DrawBoxCollider2D>("Box Collider 2D", EditorIcon::ComponentBoxCollider2D, ComponentCategory::Physics2D),
            Inspect<CircleCollider2DComponent, DrawCircleCollider2D>("Circle Collider 2D", EditorIcon::ComponentCircleCollider, ComponentCategory::Physics2D),
            Inspect<TilemapCollider2DComponent, DrawTilemapCollider2D>("Tilemap Collider 2D", EditorIcon::ComponentTilemapCollider, ComponentCategory::Physics2D),
            Inspect<AudioSourceComponent, DrawAudioSource>("Audio Source", EditorIcon::ComponentAudioSource, ComponentCategory::Audio),
            Inspect<AudioListenerComponent, DrawAudioListener>("Audio Listener", EditorIcon::ComponentAudioListener, ComponentCategory::Audio),
            Inspect<AnimatorComponent, DrawAnimator>("Animator", EditorIcon::ComponentAnimator, ComponentCategory::Animation),
            Inspect<RectTransformComponent, DrawRectTransform>("Rect Transform", EditorIcon::ComponentTransform, ComponentCategory::None, false),
            Inspect<CanvasComponent, DrawCanvas>("Canvas", EditorIcon::ComponentCanvas, ComponentCategory::UI),
            Inspect<Rigidbody3DComponent, DrawRigidbody3D>("Rigidbody 3D", EditorIcon::ComponentRigidbody3D, ComponentCategory::Physics3D),
            Inspect<BoxCollider3DComponent, DrawBoxCollider3D>("Box Collider 3D", EditorIcon::ComponentBoxCollider3D, ComponentCategory::Physics3D),
            Inspect<SphereCollider3DComponent, DrawSphereCollider3D>("Sphere Collider 3D", EditorIcon::ComponentSphereCollider, ComponentCategory::Physics3D),
            Inspect<CapsuleCollider3DComponent, DrawCapsuleCollider3D>("Capsule Collider 3D", EditorIcon::ComponentCapsuleCollider, ComponentCategory::Physics3D),
            Inspect<ConvexHullCollider3DComponent, DrawConvexHullCollider3D>("Convex Hull Collider 3D", EditorIcon::ComponentConvexCollider, ComponentCategory::Physics3D),
            Inspect<MeshCollider3DComponent, DrawMeshCollider3D>("Mesh Collider 3D", EditorIcon::ComponentMeshCollider, ComponentCategory::Physics3D),
            Inspect<CharacterController3DComponent, DrawCharacterController3D>("Character Controller 3D", EditorIcon::ComponentCharacterController, ComponentCategory::Physics3D),
            Inspect<ParticleEmitterComponent, DrawParticleEmitter>("Particle Emitter", EditorIcon::ComponentParticleEmitter, ComponentCategory::Effects),
            InspectUIElement<ImageComponent, DrawImage>("Image", EditorIcon::ComponentImage),
            InspectUIElement<ButtonComponent, DrawButton>("Button", EditorIcon::ComponentButton),
            InspectUIElement<TextComponent, DrawTextComponent>("Text", EditorIcon::ComponentText)
        };
    }

    std::span<const ComponentInspector> GetComponentInspectors() { return Inspectors; }

    void ValidateComponentInspectors()
    {
        for (const ComponentDescriptor& descriptor : ComponentRegistry::GetAll())
        {
            if (descriptor.Hidden) continue;

            const auto it = std::ranges::find(Inspectors, descriptor.TypeId, &ComponentInspector::TypeId);
            if (it == Inspectors.end())
            {
                throw LogicError("Component '{}' is registered in the ComponentRegistry but has no"
                                 "inspector (add an Inspect<...> entry in ComponentInspectors.cpp)", descriptor.Key);
            }

            if (it->Removable != descriptor.Removable)
            {
                throw LogicError("Component '{}': the inspector '{}' and the ComponentRegistry "
                                 "disagree on 'removable'", descriptor.Key, it->Name);
            }
        }

        for (const ComponentInspector& inspector : Inspectors)
        {
            if (ComponentRegistry::FindByType(inspector.TypeId) == nullptr)
            {
                throw LogicError("Inspector '{}' has no entry in the ComponentRegistry (add a "
                                 "Describe<...> line in ComponentRegistry.cpp)", inspector.Name);
            }

            if (inspector.Removable && inspector.Category == ComponentCategory::None)
            {
                throw LogicError("Inspector '{}' has no category, so Add Component would not list it",
                                 inspector.Name);
            }
        }
    }
}
