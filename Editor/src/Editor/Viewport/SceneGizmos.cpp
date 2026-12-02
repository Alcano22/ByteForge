#include "Editor/Viewport/SceneGizmos.h"
#include "Editor/Viewport/EditorCamera2D.h"
#include "Editor/Viewport/EditorCamera3D.h"
#include "Editor/Theme/EditorColors.h"

#include <Engine/Renderer/LineRenderer.h>
#include <Engine/Scene/ColliderGeometry.h>
#include <Engine/Scene/Components.h>
#include <Engine/Scene/Entity.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/TilemapCollision.h>

#include <glm/glm.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <span>

namespace ByteForge::SceneGizmos
{
    namespace
    {
        constexpr f32 MinLineSpacingPixels = 12.0f;
        constexpr i64 MaxLinesPerAxis = 1000;
        constexpr i64 GridCells3D = 50;
        constexpr i32 GridSegments3D = 16;

        constexpr f32 DashPixels = 6.0f;
        constexpr usize MaxDashesPerOutline = 200;
        constexpr f32 CirclePixelsPerSegment = 6.0f;
        constexpr usize MinCircleSegments = 12;
        constexpr usize MaxCircleSegments = 64;
        constexpr f32 UnselectedAlpha = 0.55f;
        constexpr f32 InactiveAlpha = 0.35f;

        constexpr u32 MaxLinesPerCollider = static_cast<u32>(MaxDashesPerOutline + MaxCircleSegments);
        constexpr u32 ReservedLines = 64;

        glm::vec4 LineColor(const i64 index, const glm::vec4& axisColor)
        {
            if (index == 0)
                return axisColor;

            return EditorColors::GetVec4(index % 10 == 0 ? EditorColor::GridMajor : EditorColor::GridMinor);
        }

        struct ColliderPass
        {
            glm::vec2 VisibleMin;
            glm::vec2 VisibleMax;
            f32 WorldUnitsPerPixel = 1.0f;
            f32 Dash = 0.0f;
            Entity Selected;
        };

        struct BodyFrame
        {
            glm::vec2 Position;
            glm::vec2 Scale{ 1.0f };
            f32 Cos = 1.0f;
            f32 Sin = 0.0f;

            [[nodiscard]] glm::vec2 ToWorld(const glm::vec2 local) const
            {
                return Position + glm::vec2(local.x * Cos - local.y * Sin, local.x * Sin + local.y * Cos);
            }
        };

        BodyFrame GetBodyFrame(const Entity entity)
        {
            const TransformComponent world = entity.GetWorldTransform();
            const f32 angle = world.GetRotation2D();
            return {
                .Position = glm::vec2(world.Position),
                .Scale    = world.GetScale2D(),
                .Cos      = std::cos(angle),
                .Sin      = std::sin(angle)
            };
        }

        bool IsVisible(const glm::vec2 center, const f32 radius, const ColliderPass& pass)
        {
            return center.x + radius >= pass.VisibleMin.x && center.x - radius <= pass.VisibleMax.x &&
                   center.y + radius >= pass.VisibleMin.y && center.y - radius <= pass.VisibleMax.y;
        }

        glm::vec4 GetColliderColor(const Entity entity, const ColliderPass& pass)
        {
            glm::vec4 color = EditorColors::GetVec4(EditorColor::Collider);

            if (entity != pass.Selected)
                color.a *= UnselectedAlpha;
            if (!entity.HasComponent<Rigidbody2DComponent>())
                color.a *= InactiveAlpha;

            return color;
        }

        void DrawOutline(LineRenderer& lines, const std::span<const glm::vec2> points,
                         const glm::vec4& color, f32 dash)
        {
            const usize count = points.size();
            if (count < 2) return;

            const auto next = [&](const usize i) { return points[(i + 1) % count]; };

            if (dash <= 0.0f)
            {
                for (usize i = 0; i < count; ++i)
                    lines.DrawLine(glm::vec3(points[i], 0.0f), glm::vec3(next(i), 0.0f), color);
                return;
            }

            f32 perimeter = 0.0f;
            for (usize i = 0; i < count; ++i)
                perimeter += glm::distance(points[i], next(i));

            dash = std::max(dash, perimeter / static_cast<f32>(MaxDashesPerOutline * 2));

            bool drawing = true;
            f32 left = dash;

            for (usize i = 0; i < count; ++i)
            {
                const glm::vec2 from = points[i];
                const glm::vec2 to = next(i);

                const f32 length = glm::distance(from, to);
                if (length <= 0.0f) continue;

                const glm::vec2 direction = (to - from) / length;

                f32 position = 0.0f;
                while (position < length)
                {
                    const f32 step = std::min(left, length - position);

                    if (drawing)
                    {
                        lines.DrawLine(glm::vec3(from + direction * position, 0.0f),
                                       glm::vec3(from + direction * (position + step), 0.0f), color);
                    }

                    position += step;
                    left -= step;

                    if (left <= 0.0f)
                    {
                        drawing = !drawing;
                        left = dash;
                    }
                }
            }
        }

        void DrawBoxCollider(LineRenderer& lines, const Entity entity, const BoxCollider2DComponent& collider,
                             const ColliderPass& pass)
        {
            const BodyFrame body = GetBodyFrame(entity);
            const BoxColliderGeometry geometry = GetColliderGeometry(collider, body.Scale);
            const glm::vec2 center = geometry.Center;
            const glm::vec2 half = geometry.HalfExtents;

            if (!IsVisible(body.ToWorld(center), glm::length(half), pass)) return;

            const std::array<glm::vec2, 4> corners{
                body.ToWorld(collider.Offset + glm::vec2(-half.x, -half.y)),
                body.ToWorld(collider.Offset + glm::vec2( half.x, -half.y)),
                body.ToWorld(collider.Offset + glm::vec2( half.x,  half.y)),
                body.ToWorld(collider.Offset + glm::vec2(-half.x,  half.y))
            };

            DrawOutline(lines, corners, GetColliderColor(entity, pass), collider.IsSensor ? pass.Dash : 0.0f);
        }

        void DrawCircleCollider(LineRenderer& lines, const Entity entity, const CircleCollider2DComponent& collider,
                                const ColliderPass& pass)
        {
            const BodyFrame body = GetBodyFrame(entity);
            const CircleColliderGeometry geometry = GetColliderGeometry(collider, body.Scale);
            const glm::vec2 center = body.ToWorld(geometry.Center);
            const f32 radius = geometry.Radius;

            if (!IsVisible(center, radius, pass)) return;

            const f32 circumferencePixels = 2.0f * std::numbers::pi_v<f32> * radius / pass.WorldUnitsPerPixel;
            const auto segments = static_cast<usize>(std::clamp(circumferencePixels / CirclePixelsPerSegment,
                                                                static_cast<f32>(MinCircleSegments),
                                                                static_cast<f32>(MaxCircleSegments)));

            std::array<glm::vec2, MaxCircleSegments> points{};
            for (usize i = 0; i < segments; ++i)
            {
                const f32 angle = 2.0f * std::numbers::pi_v<f32> * static_cast<f32>(i) / static_cast<f32>(segments);
                points[i] = center + radius * glm::vec2(std::cos(angle), std::sin(angle));
            }

            DrawOutline(lines, std::span(points.data(), segments), GetColliderColor(entity, pass),
                        collider.IsSensor ? pass.Dash : 0.0f);
        }

        void DrawTilemapCollider(LineRenderer& lines, const Entity entity, const TilemapCollider2DComponent& collider,
                                 const ColliderPass& pass)
        {
            const auto* tilemap = entity.TryGetComponent<TilemapComponent>();
            if (tilemap == nullptr) return;

            const BodyFrame body = GetBodyFrame(entity);
            const glm::vec4 color = GetColliderColor(entity, pass);

            for (const BoxColliderGeometry& box : GetTilemapColliderBoxes(*tilemap, body.Scale))
            {
                if (lines.GetRemainingLines() <= MaxLinesPerCollider + ReservedLines) return;
                if (!IsVisible(body.ToWorld(box.Center), glm::length(box.HalfExtents), pass)) continue;

                const glm::vec2 half = box.HalfExtents;
                const std::array<glm::vec2, 4> corners{
                    body.ToWorld(box.Center + glm::vec2(-half.x, -half.y)),
                    body.ToWorld(box.Center + glm::vec2( half.x, -half.y)),
                    body.ToWorld(box.Center + glm::vec2( half.x,  half.y)),
                    body.ToWorld(box.Center + glm::vec2(-half.x,  half.y))
                };

                DrawOutline(lines, corners, color, collider.IsSensor ? pass.Dash : 0.0f);
            }
        }
    }

    void DrawGrid(LineRenderer& lines, const EditorCamera2D& camera)
    {
        const f32 spacing =
            std::pow(10.0f, std::ceil(std::log10(camera.GetWorldUnitsPerPixel() * MinLineSpacingPixels)));

        const glm::vec2 min = camera.GetVisibleMin();
        const glm::vec2 max = camera.GetVisibleMax();

        const auto firstX = static_cast<i64>(std::floor(min.x / spacing));
        const auto lastX = static_cast<i64>(std::ceil(max.x / spacing));
        const auto firstY = static_cast<i64>(std::floor(min.y / spacing));
        const auto lastY = static_cast<i64>(std::ceil(max.y / spacing));

        if (lastX - firstX > MaxLinesPerAxis || lastY - firstY > MaxLinesPerAxis) return;

        const glm::vec4 axisColorX = EditorColors::GetVec4(EditorColor::AxisX);
        const glm::vec4 axisColorY = EditorColors::GetVec4(EditorColor::AxisY);

        for (i64 i = firstX; i <= lastX; ++i)
        {
            const f32 x = static_cast<f32>(i) * spacing;
            lines.DrawLine({ x, min.y, 0.0f }, { x, max.y, 0.0f }, LineColor(i, axisColorX));
        }

        for (i64 i = firstY; i <= lastY; ++i)
        {
            const f32 y = static_cast<f32>(i) * spacing;
            lines.DrawLine({ min.x, y, 0.0f }, { max.x, y, 0.0f }, LineColor(i, axisColorY));
        }
    }

    void DrawGrid(LineRenderer& lines, const EditorCamera3D& camera)
    {
        const glm::vec3 eye = camera.GetCamera().GetPosition();
        const f32 height = std::max(std::abs(eye.y), 1.0f);
        const f32 spacing = std::pow(10.0f, std::floor(std::log10(height)));
        const f32 radius = spacing * static_cast<f32>(GridCells3D);

        const auto centerX = static_cast<i64>(std::floor(eye.x / spacing));
        const auto centerZ = static_cast<i64>(std::floor(eye.z / spacing));

        const glm::vec4 axisColorX = EditorColors::GetVec4(EditorColor::AxisX);
        const glm::vec4 axisColorZ = EditorColors::GetVec4(EditorColor::AxisZ);

        const auto drawFading = [&](const glm::vec3& from, const glm::vec3& to, const glm::vec4& color)
        {
            for (i32 i = 0; i < GridSegments3D; ++i)
            {
                const glm::vec3 start = glm::mix(from, to, static_cast<f32>(i) / GridSegments3D);
                const glm::vec3 end = glm::mix(from, to, static_cast<f32>(i + 1) / GridSegments3D);
                const glm::vec3 middle = (start + end) * 0.5f;

                const f32 distance = glm::distance(glm::vec2(middle.x, middle.z), glm::vec2(eye.x, eye.z));
                const f32 fade = 1.0f - std::min(distance / radius, 1.0f);
                if (fade <= 0.0f) continue;

                lines.DrawLine(start, end, { color.r, color.g, color.b, color.a * fade });
            }
        };

        for (i64 i = -GridCells3D; i <= GridCells3D; ++i)
        {
            const i64 indexX = centerX + i;
            const f32 x = static_cast<f32>(indexX) * spacing;
            drawFading({ x, 0.0f, eye.z - radius }, { x, 0.0f, eye.z + radius }, LineColor(indexX, axisColorZ));

            const i64 indexZ = centerZ + i;
            const f32 z = static_cast<f32>(indexZ) * spacing;
            drawFading({ eye.x - radius, 0.0f, z }, { eye.x + radius, 0.0f, z }, LineColor(indexZ, axisColorX));
        }
    }

    void DrawColliders(LineRenderer& lines, Scene& scene, const GizmoView& view,
                       const Entity selected, const ColliderVisibility visibility)
    {
        if (visibility == ColliderVisibility::Off) return;

        const ColliderPass pass{
            .VisibleMin         = view.VisibleMin,
            .VisibleMax         = view.VisibleMax,
            .WorldUnitsPerPixel = view.WorldUnitsPerPixel,
            .Dash               = view.WorldUnitsPerPixel * DashPixels,
            .Selected           = selected
        };

        const auto hasBudget = [&lines] { return lines.GetRemainingLines() > MaxLinesPerCollider + ReservedLines; };

        if (visibility == ColliderVisibility::Selected)
        {
            if (!selected.IsValid()) return;

            if (const auto* box = selected.TryGetComponent<BoxCollider2DComponent>(); box != nullptr && hasBudget())
                DrawBoxCollider(lines, selected, *box, pass);
            if (const auto* circle = selected.TryGetComponent<CircleCollider2DComponent>(); circle != nullptr && hasBudget())
                DrawCircleCollider(lines, selected, *circle, pass);
            if (const auto* tiles = selected.TryGetComponent<TilemapCollider2DComponent>())
                DrawTilemapCollider(lines, selected, *tiles, pass);
            return;
        }

        scene.Each<BoxCollider2DComponent>([&](const Entity entity, const BoxCollider2DComponent& collider)
        {
            if (hasBudget())
                DrawBoxCollider(lines, entity, collider, pass);
        });

        scene.Each<CircleCollider2DComponent>([&](const Entity entity, const CircleCollider2DComponent& collider)
        {
            if (hasBudget())
                DrawCircleCollider(lines, entity, collider, pass);
        });

        scene.Each<TilemapCollider2DComponent>([&](const Entity entity, const TilemapCollider2DComponent& collider)
        {
            DrawTilemapCollider(lines, entity, collider, pass);
        });
    }

    void DrawSelection(LineRenderer& lines, const Entity entity)
    {
        const TransformComponent transform = entity.GetWorldTransform();
        lines.DrawRect(transform.Position, glm::abs(transform.GetScale2D()), transform.GetRotation2D(),
                       EditorColors::GetVec4(EditorColor::Selection));
    }
}
