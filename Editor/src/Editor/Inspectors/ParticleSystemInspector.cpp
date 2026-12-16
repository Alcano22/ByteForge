#include "Editor/Inspectors/ParticleSystemInspector.h"
#include "Editor/EditorContext.h"
#include "Editor/EditorWidgets.h"
#include "Editor/KeyframeWidgets.h"

#include <Engine/Assets/AssetManager.h>
#include <Engine/Assets/ParticleSystem.h>

#include <glm/gtc/type_ptr.hpp>
#include <imgui.h>
#include <magic_enum/magic_enum.hpp>

#include <cfloat>
#include <format>

namespace ByteForge
{
    namespace
    {
        struct Edit
        {
            bool Changed = false;
            bool Committed = false;

            void Track(const bool changed)
            {
                Changed |= changed;
                Committed |= ImGui::IsItemDeactivatedAfterEdit();
            }

            void Instant(const bool changed)
            {
                Changed |= changed;
                Committed |= changed;
            }

            void Apply(const EditorUI::KeyframeEdit& keyframes)
            {
                Changed |= keyframes.Changed;
                Committed |= keyframes.Committed;
            }
        };

        void RangeField(const char* label, FloatRange& range, const f32 speed,
                        const f32 min, const f32 max, const char* format, Edit& edit)
        {
            edit.Track(ImGui::DragFloatRange2(label, &range.Min, &range.Max, speed, min, max, format));
            ImGui::SetItemTooltip("Each particle picks a random value between the two");
        }

        void DrawMain(ParticleSystemData& data, Edit& edit)
        {
            ImGui::SeparatorText("Main");

            edit.Track(ImGui::DragFloat("Duration", &data.Duration, 0.05f, 0.01f, FLT_MAX, "%.2f s"));
            ImGui::SetItemTooltip("Length of one emission cycle; bursts are timed within it");

            edit.Instant(ImGui::Checkbox("Looping", &data.Looping));

            i32 maxParticles = static_cast<i32>(data.MaxParticles);
            edit.Track(ImGui::DragInt("Max Particles", &maxParticles, 10.0f, 1, static_cast<i32>(MaxParticleCount)));
            data.MaxParticles = static_cast<u32>(maxParticles);
            ImGui::SetItemTooltip("Size of the GPU pool, emission stops while it is full");

            edit.Instant(EditorUI::EnumCombo<ParticleSpace>("Simulation Space", data.Space,
                                                            magic_enum::enum_values<ParticleSpace>()));
            ImGui::SetItemTooltip("Local: particles move with the emitter. World: they stay where they were emitted");
        }

        void DrawEmission(ParticleSystemData& data, Edit& edit)
        {
            ImGui::SeparatorText("Emission");

            edit.Track(ImGui::DragFloat("Rate", &data.RateOverTime, 0.5f, 0.0f, FLT_MAX, "%.1f / s"));

            usize removed = data.Bursts.size();
            for (usize i = 0; i < data.Bursts.size(); ++i)
            {
                ParticleBurst& burst = data.Bursts[i];
                ImGui::PushID(static_cast<i32>(i));

                const f32 width = (ImGui::CalcItemWidth() - ImGui::GetFrameHeight()
                                - ImGui::GetStyle().ItemInnerSpacing.x * 2.0f) * 0.5f;

                ImGui::SetNextItemWidth(width);
                edit.Track(ImGui::DragFloat("##time", &burst.Time, 0.01f, 0.0f, data.Duration, "at %.2f s"));

                ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
                i32 count = static_cast<i32>(burst.Count);
                ImGui::SetNextItemWidth(width);
                edit.Track(ImGui::DragInt("##count", &count, 1.0f, 0,
                                          static_cast<i32>(data.MaxParticles), "%d particles"));
                burst.Count = static_cast<u32>(count);

                ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
                if (ImGui::Button("x", ImVec2(ImGui::GetFrameHeight(), 0.0f)))
                    removed = i;

                ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
                ImGui::TextUnformatted(std::format("Burst {}", i + 1).c_str());

                ImGui::PopID();
            }

            if (removed < data.Bursts.size())
            {
                data.Bursts.erase(data.Bursts.begin() + static_cast<std::ptrdiff_t>(removed));
                edit.Instant(true);
            }

            if (ImGui::Button("Add Burst"))
            {
                data.Bursts.push_back({});
                edit.Instant(true);
            }
        }

        void DrawShape(ParticleSystemData& data, Edit& edit)
        {
            ImGui::SeparatorText("Shape");

            ParticleEmitterShape& shape = data.Shape;
            edit.Instant(EditorUI::EnumCombo<ParticleShape>("Shape", shape.Shape,
                                                            magic_enum::enum_values<ParticleShape>()));

            switch (shape.Shape)
            {
                case ParticleShape::Point:
                    break;

                case ParticleShape::Sphere:
                case ParticleShape::Hemisphere:
                case ParticleShape::Circle:
                    edit.Track(ImGui::DragFloat("Radius", &shape.Radius, 0.01f, 0.0f, FLT_MAX, "%.2f"));
                    edit.Instant(ImGui::Checkbox("From Surface", &shape.FromSurface));
                    ImGui::SetItemTooltip("Emit from the edge only instead of the whole volume");
                    break;

                case ParticleShape::Cone:
                    edit.Track(ImGui::DragFloat("Radius", &shape.Radius, 0.01f, 0.0f, FLT_MAX, "%.2f"));
                    edit.Track(ImGui::DragFloat("Angle", &shape.Angle, 0.5f, 0.0f, 90.0f, "%.1f deg"));
                    ImGui::SetItemTooltip("Half-angle of the cone, 0 shoots straight along the emitter's Y axis");
                    break;

                case ParticleShape::Box:
                    edit.Track(ImGui::DragFloat3("Size", glm::value_ptr(shape.BoxSize), 0.01f, 0.0f, FLT_MAX, "%.2f"));
                    break;
            }
        }

        void DrawStart(ParticleSystemData& data, Edit& edit)
        {
            ImGui::SeparatorText("Start");

            RangeField("Lifetime", data.Lifetime, 0.01f, 0.01f, FLT_MAX, "%.2f s", edit);
            RangeField("Speed", data.Speed, 0.05f, -FLT_MAX, FLT_MAX, "%.2f", edit);
            RangeField("Size", data.Size, 0.005f, 0.0f, FLT_MAX, "%.3f", edit);
            RangeField("Rotation", data.Rotation, 1.0f, -360.0f, 360.0f, "%.0f deg", edit);
            RangeField("Rotation Speed", data.RotationSpeed, 1.0f, -FLT_MAX, FLT_MAX, "%.0f deg/s", edit);

            edit.Track(ImGui::ColorEdit4("Color", glm::value_ptr(data.StartColor),
                                         ImGuiColorEditFlags_HDR | ImGuiColorEditFlags_Float));
            ImGui::SetItemTooltip("Values above 1 make additive particles glow under bloom");
        }

        void DrawForces(ParticleSystemData& data, Edit& edit)
        {
            ImGui::SeparatorText("Forces");

            edit.Track(ImGui::DragFloat("Gravity Scale", &data.GravityScale, 0.01f, -FLT_MAX, FLT_MAX, "%.2f"));
            ImGui::SetItemTooltip("Multiplier of Earth's gravity (9.81 m/s\xc2\xb2 downwards)");

            edit.Track(ImGui::DragFloat("Drag", &data.Drag, 0.01f, 0.0f, FLT_MAX, "%.2f"));
            ImGui::SetItemTooltip("How quickly particles slow down, 0 keeps their speed");
        }

        void DrawRenderer(ParticleSystemData& data, Edit& edit, EditorContext& context)
        {
            ImGui::SeparatorText("Renderer");

            edit.Instant(EditorUI::AssetReferenceField("Texture", AssetType::Texture2D, data.Texture,
                                                       context.SelectionContext, "Soft Dot"));

            edit.Instant(EditorUI::EnumCombo<ParticleBlend>("Blend", data.Blend,
                                                            magic_enum::enum_values<ParticleBlend>()));
            ImGui::SetItemTooltip("Additive: fire, sparks, magic. Alpha: smoke, dust; drawn unsorted");

            i32 tiles[2] = { static_cast<i32>(data.FlipbookColumns), static_cast<i32>(data.FlipbookRows) };
            edit.Track(ImGui::DragInt2("Flipbook", tiles, 0.1f, 1, static_cast<i32>(MaxFlipbookTiles), "%d"));
            data.FlipbookColumns = static_cast<u32>(tiles[0]);
            data.FlipbookRows = static_cast<u32>(tiles[1]);
            ImGui::SetItemTooltip("Columns and rows of the sprite sheet, 1 x 1 for a single image");

            if (data.FlipbookColumns * data.FlipbookRows > 1)
            {
                edit.Track(ImGui::DragFloat("Cycles", &data.FlipbookCycles, 0.05f, 0.0f, FLT_MAX, "%.2f"));
                ImGui::SetItemTooltip("How often the sheet plays over a particle's life");
            }
        }
    }

    void DrawParticleSystemInspector(const AssetMetadata& metadata, EditorContext& context)
    {
        const Ref<ParticleSystemAsset> asset = AssetManager::Load<ParticleSystemAsset>(metadata.Handle);
        if (!asset)
        {
            EditorUI::ErrorText("The particle system could not be loaded");
            return;
        }

        ParticleSystemData data = asset->GetData();
        Edit edit;

        DrawMain(data, edit);
        DrawEmission(data, edit);
        DrawShape(data, edit);
        DrawStart(data, edit);
        DrawForces(data, edit);

        ImGui::SeparatorText("Over Lifetime");
        edit.Apply(EditorUI::GradientField("Color", data.ColorOverLifetime));
        edit.Apply(EditorUI::CurveField("Size", data.SizeOverLifetime));

        DrawRenderer(data, edit, context);

        if (edit.Changed)
            AssetManager::Set<ParticleSystemAsset>(metadata.Handle, SanitizeParticleSystem(std::move(data)));
        if (edit.Committed)
            AssetManager::Save<ParticleSystemAsset>(metadata.Handle);
    }
}
