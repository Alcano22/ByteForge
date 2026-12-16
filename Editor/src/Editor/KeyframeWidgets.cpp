#include "Editor/KeyframeWidgets.h"

#include <glm/gtc/type_ptr.hpp>
#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <format>
#include <vector>

namespace ByteForge::EditorUI
{
    namespace
    {
        constexpr f32 PickRadius      = 6.0f;
        constexpr f32 MarkerHalfWidth = 5.0f;
        constexpr f32 MarkerHeight    = 8.0f;
        constexpr f32 PointRadius     = 3.5f;
        constexpr f32 CheckerCell     = 6.0f;

        struct WidgetState
        {
            ImGuiStorage& Storage = *ImGui::GetStateStorage();

            ImGuiID SelectedId = ImGui::GetID("selected");
            ImGuiID DraggingId = ImGui::GetID("dragging");
            ImGuiID MovedId    = ImGui::GetID("moved");

            [[nodiscard]] i32 Selected(const usize count) const
            {
                const i32 selected = Storage.GetInt(SelectedId, -1);
                return selected < static_cast<i32>(count) ? selected : -1;
            }

            void Select(const i32 index) const { Storage.SetInt(SelectedId, index); }

            [[nodiscard]] bool Dragging() const { return Storage.GetBool(DraggingId, false); }

            void BeginDrag() const
            {
                Storage.SetBool(DraggingId, true);
                Storage.SetBool(MovedId, false);
            }

            void MarkMoved() const { Storage.SetBool(MovedId, true); }

            [[nodiscard]] bool EndDrag() const
            {
                Storage.SetBool(DraggingId, false);
                return Storage.GetBool(MovedId, false);
            }
        };

        template<typename TKey>
        f32 ClampBetweenNeighbors(const std::vector<TKey>& keys, const usize index, const f32 time)
        {
            const f32 low = index > 0 ? keys[index - 1].Time : 0.0f;
            const f32 high = index + 1 < keys.size() ? keys[index + 1].Time : 1.0f;
            return std::clamp(time, low, high);
        }

        ImU32 ToColor(const glm::vec4& color)
        {
            return ImGui::ColorConvertFloat4ToU32(ImVec4(color.r, color.g, color.b, color.a));
        }

        void DrawCheckerboard(ImDrawList& drawList, const ImVec2& min, const ImVec2& max)
        {
            drawList.AddRectFilled(min, max, IM_COL32(204, 204, 204, 255));

            u32 row = 0;
            for (f32 y = min.y; y < max.y; y += CheckerCell, ++row)
            {
                const f32 offset = static_cast<f32>(row % 2) * CheckerCell;
                for (f32 x = min.x + offset; x < max.x; x += 2.0f * CheckerCell)
                {
                    drawList.AddRectFilled(ImVec2(x, y),
                                           ImVec2(std::min(x + CheckerCell, max.x), std::min(y + CheckerCell, max.y)),
                                           IM_COL32(128, 128, 128, 255));
                }
            }
        }

        void DrawLabel(const char* label)
        {
            ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
            ImGui::TextUnformatted(label);
        }

        void Track(const bool changed, KeyframeEdit& edit)
        {
            edit.Changed |= changed;
            edit.Committed |= ImGui::IsItemDeactivatedAfterEdit();
        }
    }

    KeyframeEdit GradientField(const char* label, ColorGradient& gradient)
    {
        KeyframeEdit edit;
        ImGui::PushID(label);

        const WidgetState state;
        std::vector<ColorGradientKey> keys = gradient.GetKeys();
        i32 selected = state.Selected(keys.size());

        const f32 width = ImGui::CalcItemWidth();
        const f32 barHeight = ImGui::GetFrameHeight();
        const ImVec2 origin = ImGui::GetCursorScreenPos();

        ImGui::InvisibleButton("##gradient", ImVec2(width, barHeight + MarkerHeight + 2.0f),
                               ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
        const bool hovered = ImGui::IsItemHovered();
        DrawLabel(label);

        const auto toX = [&](const f32 time) { return origin.x + time * width; };
        const auto toTime = [&](const f32 x) { return std::clamp((x - origin.x) / width, 0.0f, 1.0f); };
        const ImVec2 mouse = ImGui::GetIO().MousePos;

        const auto pick = [&]() -> i32
        {
            i32 nearest = -1;
            f32 best = PickRadius;
            for (usize i = 0; i < keys.size(); ++i)
            {
                const f32 distance = std::abs(toX(keys[i].Time) - mouse.x);
                if (distance <= best)
                {
                    best = distance;
                    nearest = static_cast<i32>(i);
                }
            }
            return nearest;
        };

        if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        {
            selected = pick();
            state.BeginDrag();

            if (selected < 0)
            {
                const f32 time = toTime(mouse.x);
                const auto at = std::ranges::upper_bound(keys, time, {}, &ColorGradientKey::Time);
                selected = static_cast<i32>(at - keys.begin());
                keys.insert(at, { .Time = time, .Color = gradient.Evaluate(time) });

                edit.Changed = true;
                state.MarkMoved();
            }
        }

        if (state.Dragging() && selected >= 0 && ImGui::IsMouseDown(ImGuiMouseButton_Left))
        {
            const usize index = static_cast<usize>(selected);
            const f32 time = ClampBetweenNeighbors(keys, index, toTime(mouse.x));
            if (time != keys[index].Time)
            {
                keys[index].Time = time;
                edit.Changed = true;
                state.MarkMoved();
            }
        }

        if (state.Dragging() && ImGui::IsMouseReleased(ImGuiMouseButton_Left))
            edit.Committed |= state.EndDrag();

        if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right) && keys.size() > 1)
        {
            if (const i32 hit = pick(); hit >= 0)
            {
                keys.erase(keys.begin() + hit);
                selected = -1;
                edit.Changed = edit.Committed = true;
            }
        }

        ImDrawList& drawList = *ImGui::GetWindowDrawList();
        const ImVec2 barMax(origin.x + width, origin.y + barHeight);

        DrawCheckerboard(drawList, origin, barMax);
        drawList.AddRectFilled(origin, ImVec2(toX(keys.front().Time), barMax.y), ToColor(keys.front().Color));
        for (usize i = 0; i + 1 < keys.size(); ++i)
        {
            const ImU32 left = ToColor(keys[i].Color);
            const ImU32 right = ToColor(keys[i + 1].Color);
            drawList.AddRectFilledMultiColor(ImVec2(toX(keys[i].Time), origin.y),
                                             ImVec2(toX(keys[i + 1].Time), barMax.y), left, right, right, left);
        }
        drawList.AddRectFilled(ImVec2(toX(keys.back().Time), origin.y), barMax, ToColor(keys.back().Color));
        drawList.AddRect(origin, barMax, ImGui::GetColorU32(ImGuiCol_Border));

        const f32 markerTop = barMax.y + 2.0f;
        for (usize i = 0; i < keys.size(); ++i)
        {
            const f32 x = toX(keys[i].Time);
            const ImVec2 tip(x, markerTop);
            const ImVec2 left(x - MarkerHalfWidth, markerTop + MarkerHeight);
            const ImVec2 right(x + MarkerHalfWidth, markerTop + MarkerHeight);

            drawList.AddTriangleFilled(tip, left, right, ToColor(glm::vec4(glm::vec3(keys[i].Color), 1.0f)));
            const bool isSelected = static_cast<i32>(i) == selected;
            drawList.AddTriangle(tip, left, right, ImGui::GetColorU32(isSelected ? ImGuiCol_Text : ImGuiCol_Border),
                                 isSelected ? 2.0f : 1.0f);
        }

        if (selected >= 0)
        {
            ColorGradientKey& key = keys[static_cast<usize>(selected)];

            Track(ImGui::ColorEdit4("Key Color", glm::value_ptr(key.Color),
                                    ImGuiColorEditFlags_HDR | ImGuiColorEditFlags_Float), edit);

            f32 time = key.Time;
            const bool moved = ImGui::DragFloat("Key Location", &time, 0.005f, 0.0f, 1.0f, "%.3f");
            if (moved)
                key.Time = ClampBetweenNeighbors(keys, static_cast<usize>(selected), time);
            Track(moved, edit);
        } else
            ImGui::TextDisabled("Click to add a key, right-click a key to remove it");

        state.Select(selected);
        if (edit.Changed)
            gradient.SetKeys(std::move(keys));

        ImGui::PopID();
        return edit;
    }

    KeyframeEdit CurveField(const char* label, FloatCurve& curve)
    {
        KeyframeEdit edit;
        ImGui::PushID(label);

        const WidgetState state;
        std::vector<FloatCurveKey> keys = curve.GetKeys();
        i32 selected = state.Selected(keys.size());

        const f32 width = ImGui::CalcItemWidth();
        const f32 height = ImGui::GetFrameHeight() * 3.5f;
        const ImVec2 origin = ImGui::GetCursorScreenPos();

        ImGuiStorage& storage = *ImGui::GetStateStorage();
        const ImGuiID lowId = ImGui::GetID("low");
        const ImGuiID highId = ImGui::GetID("high");
        if (!state.Dragging())
        {
            const auto [minKey, maxKey] = std::ranges::minmax(keys, {}, &FloatCurveKey::Value);
            const f32 low = std::min(0.0f, minKey.Value);
            const f32 high = std::max({ 1.0f, maxKey.Value, low + 0.001f });
            storage.SetFloat(lowId, low);
            storage.SetFloat(highId, high);
        }
        const f32 low = storage.GetFloat(lowId, 0.0f);
        const f32 high = storage.GetFloat(highId, 1.0f);

        ImGui::InvisibleButton("##curve", ImVec2(width, height),
                               ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
        const bool hovered = ImGui::IsItemHovered();
        DrawLabel(label);

        const auto toX = [&](const f32 time) { return origin.x + time * width; };
        const auto toY = [&](const f32 value) { return origin.y + height - (value - low) / (high - low) * height; };
        const auto toTime = [&](const f32 x) { return std::clamp((x - origin.x) / width, 0.0f, 1.0f); };
        const auto toValue = [&](const f32 y) { return low + (origin.y + height - y) / height * (high - low); };
        const ImVec2 mouse = ImGui::GetIO().MousePos;

        const auto pick = [&]() -> i32
        {
            i32 nearest = -1;
            f32 best = PickRadius * PickRadius;
            for (usize i = 0; i < keys.size(); ++i)
            {
                const f32 dx = toX(keys[i].Time) - mouse.x;
                const f32 dy = toY(keys[i].Value) - mouse.y;
                if (dx * dx + dy * dy <= best)
                {
                    best = dx * dx + dy * dy;
                    nearest = static_cast<i32>(i);
                }
            }
            return nearest;
        };

        if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && pick() < 0)
        {
            const f32 time = toTime(mouse.x);
            const auto at = std::ranges::upper_bound(keys, time, {}, &FloatCurveKey::Time);
            selected = static_cast<i32>(at - keys.begin());
            keys.insert(at, { .Time = time, .Value = curve.Evaluate(time) });
            edit.Changed = edit.Committed = true;
        } else if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        {
            selected = pick();
            if (selected >= 0)
                state.BeginDrag();
        }

        if (state.Dragging() && selected >= 0 && ImGui::IsMouseDown(ImGuiMouseButton_Left))
        {
            const usize index = static_cast<usize>(selected);
            const f32 time = ClampBetweenNeighbors(keys, index, toTime(mouse.x));
            const f32 value = std::clamp(toValue(mouse.y), low, high);
            if (time != keys[index].Time || value != keys[index].Value)
            {
                keys[index] = { .Time = time, .Value = value };
                edit.Changed = true;
                state.MarkMoved();
            }
        }

        if (state.Dragging() && ImGui::IsMouseReleased(ImGuiMouseButton_Left))
            edit.Committed |= state.EndDrag();

        if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right) && keys.size() > 1)
        {
            if (const i32 hit = pick(); hit >= 0)
            {
                keys.erase(keys.begin() + hit);
                selected = -1;
                edit.Changed = edit.Committed = true;
            }
        }

        ImDrawList& drawList = *ImGui::GetWindowDrawList();
        const ImVec2 max(origin.x + width, origin.y + height);
        drawList.AddRectFilled(origin, max, ImGui::GetColorU32(ImGuiCol_FrameBg), ImGui::GetStyle().FrameRounding);

        for (const f32 reference : { 0.0f, 1.0f })
        {
            const f32 y = toY(reference);
            drawList.AddLine(ImVec2(origin.x, y), ImVec2(max.x, y), ImGui::GetColorU32(ImGuiCol_Border));
        }

        std::vector<ImVec2> points;
        points.reserve(keys.size() + 2);
        points.emplace_back(origin.x, toY(keys.front().Value));
        for (const FloatCurveKey& key : keys)
            points.emplace_back(toX(key.Time), toY(key.Value));
        points.emplace_back(max.x, toY(keys.back().Value));
        drawList.AddPolyline(points.data(), static_cast<i32>(points.size()), ImGui::GetColorU32(ImGuiCol_PlotLines),
                             ImDrawFlags_None, 1.5f);

        for (usize i = 0; i < keys.size(); ++i)
        {
            const bool isSelected = static_cast<i32>(i) == selected;
            drawList.AddCircleFilled(ImVec2(toX(keys[i].Time), toY(keys[i].Value)), PointRadius,
                                     ImGui::GetColorU32(isSelected ? ImGuiCol_Text : ImGuiCol_PlotLinesHovered));
        }

        const ImU32 hint = ImGui::GetColorU32(ImGuiCol_TextDisabled);
        drawList.AddText(ImVec2(origin.x + 3.0f, origin.y + 1.0f), hint, std::format("{:.2f}", high).c_str());
        drawList.AddText(ImVec2(origin.x + 3.0f, max.y - ImGui::GetFontSize() - 1.0f), hint,
                         std::format("{:.2f}", low).c_str());
        drawList.AddRect(origin, max, ImGui::GetColorU32(ImGuiCol_Border), ImGui::GetStyle().FrameRounding);

        if (selected >= 0)
        {
            FloatCurveKey& key = keys[static_cast<usize>(selected)];

            f32 time = key.Time;
            const bool moved = ImGui::DragFloat("Key Time", &time, 0.005f, 0.0f, 1.0f, "%.3f");
            if (moved)
                key.Time = ClampBetweenNeighbors(keys, static_cast<usize>(selected), time);
            Track(moved, edit);

            Track(ImGui::DragFloat("Key Value", &key.Value, 0.01f, -FLT_MAX, FLT_MAX, "%.3f"), edit);
        } else
            ImGui::TextDisabled("Double-click to add a key, right-click a key to remove it");

        state.Select(selected);
        if (edit.Changed)
            curve.SetKeys(std::move(keys));

        ImGui::PopID();
        return edit;
    }
}
