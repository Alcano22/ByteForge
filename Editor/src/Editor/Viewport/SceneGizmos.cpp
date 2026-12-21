#include "Editor/Viewport/SceneGizmos.h"
#include "Editor/Viewport/EditorCamera2D.h"
#include "Editor/Viewport/EditorCamera3D.h"
#include "Editor/Theme/EditorColors.h"

#include <Engine/Assets/AssetManager.h>
#include <Engine/Assets/ParticleSystem.h>
#include <Engine/Scene/ColliderGeometry.h>
#include <Engine/Scene/ColliderGeometry3D.h>
#include <Engine/Scene/Collider3DQueries.h>
#include <Engine/Scene/Components.h>
#include <Engine/Scene/Entity.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/TilemapCollision.h>
#include <Engine/Renderer/LineRenderer.h>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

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
            std::span<const Entity> Selected;
        };

        bool IsSelected(const Entity entity, const std::span<const Entity> selected)
        {
            return std::ranges::find(selected, entity) != selected.end();
        }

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

            if (!IsSelected(entity, pass.Selected))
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

        void DrawCircle3D(LineRenderer& lines, const glm::vec3& center, const glm::vec3& axisA,
                          const glm::vec3& axisB, const f32 radius, const glm::vec4& color)
        {
            constexpr i32 Segments = 48;

            glm::vec3 previous = center + axisA * radius;
            for (i32 i = 1; i <= Segments; ++i)
            {
                const f32 angle = 2.0f * std::numbers::pi_v<f32> * static_cast<f32>(i) / Segments;
                const glm::vec3 point = center + (axisA * std::cos(angle) + axisB * std::sin(angle)) * radius;
                lines.DrawLine(previous, point, color);
                previous = point;
            }
        }

        struct Frame3D
        {
            glm::vec3 Position{ 0.0f };
            glm::quat Rotation{ 1.0f, 0.0f, 0.0f, 0.0f };

            [[nodiscard]] glm::vec3 ToWorld(const glm::vec3& local) const { return Position + Rotation * local; }
            [[nodiscard]] glm::vec3 Direction(const glm::vec3& local) const { return Rotation * local; }
        };

        Frame3D GetFrame3D(const Entity entity)
        {
            const TransformComponent world = entity.GetWorldTransform();
            return { .Position = world.Position, .Rotation = glm::normalize(world.Rotation) };
        }

        glm::vec4 GetCollider3DColor(const Entity entity, const std::span<const Entity> selected)
        {
            glm::vec4 color = EditorColors::GetVec4(EditorColor::Collider);
            if (!IsSelected(entity, selected))
                color.a *= UnselectedAlpha;
            if (!entity.HasComponent<Rigidbody3DComponent>())
                color.a *= InactiveAlpha;
            return color;
        }

        void DrawArc3D(LineRenderer& lines, const glm::vec3& center, const glm::vec3& axisA, const glm::vec3& axisB,
                       const f32 radius, const f32 from, const f32 to, const glm::vec4& color)
        {
            constexpr i32 Segments = 24;

            glm::vec3 previous = center + (axisA * std::cos(from) + axisB * std::sin(from)) * radius;
            for (i32 i = 1; i <= Segments; ++i)
            {
                const f32 angle = from + (to - from) * static_cast<f32>(i) / Segments;
                const glm::vec3 point = center + (axisA * std::cos(angle) + axisB * std::sin(angle)) * radius;
                lines.DrawLine(previous, point, color);
                previous = point;
            }
        }

        void DrawOrientedBox(LineRenderer& lines, const Frame3D& frame, const glm::vec3& center,
                             const glm::vec3& halfExtents, const glm::vec4& color)
        {
            std::array<glm::vec3, 8> corners{};
            for (usize i = 0; i < corners.size(); ++i)
            {
                const glm::vec3 sign((i & 1) ? 1.0f : -1.0f, (i & 2) ? 1.0f : -1.0f, (i & 4) ? 1.0f : -1.0f);
                corners[i] = frame.ToWorld(center + sign * halfExtents);
            }

            for (usize i = 0; i < corners.size(); ++i)
            {
                for (const usize bit : { 1u, 2u, 4u })
                {
                    if ((i & bit) == 0)
                        lines.DrawLine(corners[i], corners[i | bit], color);
                }
            }
        }

        void DrawBoxCollider3D(LineRenderer& lines, const Entity entity, const BoxCollider3DComponent& collider,
                               const glm::vec4& color)
        {
            const BoxGeometry3D geometry = GetColliderGeometry(collider, entity.GetWorldTransform().Scale);
            DrawOrientedBox(lines, GetFrame3D(entity), geometry.Center, geometry.HalfExtents, color);
        }

        void DrawMeshBounds3D(LineRenderer& lines, const Entity entity, const UUID mesh, const glm::vec4& color)
        {
            if (!mesh.IsSet()) return;

            const Ref<Mesh> geometry = AssetManager::LoadMesh(mesh);
            if (!geometry) return;

            const glm::vec3 scale = entity.GetWorldTransform().Scale;
            const glm::vec3 center = (geometry->GetBoundsMin() + geometry->GetBoundsMax()) * 0.5f * scale;
            const glm::vec3 half = glm::abs((geometry->GetBoundsMax() - geometry->GetBoundsMin()) * 0.5f * scale);
            DrawOrientedBox(lines, GetFrame3D(entity), center, half, color);
        }

        void DrawSphereCollider3D(LineRenderer& lines, const Entity entity, const SphereCollider3DComponent& collider,
                                  const glm::vec4& color)
        {
            const TransformComponent world = entity.GetWorldTransform();
            const Frame3D frame = GetFrame3D(entity);
            const SphereGeometry3D geometry = GetColliderGeometry(collider, world.Scale);

            const glm::vec3 center = frame.ToWorld(geometry.Center);
            const glm::vec3 x = frame.Direction({ 1.0f, 0.0f, 0.0f });
            const glm::vec3 y = frame.Direction({ 0.0f, 1.0f, 0.0f });
            const glm::vec3 z = frame.Direction({ 0.0f, 0.0f, 1.0f });

            DrawCircle3D(lines, center, x, y, geometry.Radius, color);
            DrawCircle3D(lines, center, x, z, geometry.Radius, color);
            DrawCircle3D(lines, center, y, z, geometry.Radius, color);
        }

        void DrawCapsuleLines(LineRenderer& lines, const glm::vec3& center, const glm::vec3& axis,
                              const glm::vec3& u, const glm::vec3& v, const f32 radius,
                              const f32 halfHeight, const glm::vec4& color)
        {
            constexpr f32 pi = std::numbers::pi_v<f32>;
            const glm::vec3 top = center + axis * halfHeight;
            const glm::vec3 bottom = center - axis * halfHeight;

            DrawCircle3D(lines, top, u, v, radius, color);
            DrawCircle3D(lines, bottom, u, v, radius, color);

            for (const glm::vec3& side : { u, -u, v, -v })
                lines.DrawLine(top + side * radius, bottom + side * radius, color);

            DrawArc3D(lines, top, u, axis, radius, 0.0f, pi, color);
            DrawArc3D(lines, top, v, axis, radius, 0.0f, pi, color);
            DrawArc3D(lines, bottom, u, -axis, radius, 0.0f, pi, color);
            DrawArc3D(lines, bottom, v, -axis, radius, 0.0f, pi, color);
        }

        void DrawCapsuleCollider3D(LineRenderer& lines, const Entity entity, const CapsuleCollider3DComponent& collider,
                                   const glm::vec4& color)
        {
            const TransformComponent world = entity.GetWorldTransform();
            const Frame3D frame = GetFrame3D(entity);
            const CapsuleGeometry3D geometry = GetColliderGeometry(collider, world.Scale);

            const glm::vec3 localAxis = GetAxisVector(geometry.Axis);
            const glm::vec3 localU = geometry.Axis == ColliderAxis::X ? glm::vec3(0.0f, 1.0f, 0.0f)
                                                                       : glm::vec3(1.0f, 0.0f, 0.0f);

            DrawCapsuleLines(lines, frame.ToWorld(geometry.Center), frame.Direction(localAxis), frame.Direction(localU),
                             frame.Direction(glm::cross(localAxis, localU)), geometry.Radius, geometry.HalfHeight, color);
        }

        void DrawCharacterController3D(LineRenderer& lines, const Entity entity,
                                       const CharacterController3DComponent& controller,
                                       const std::span<const Entity> selected)
        {
            glm::vec4 color = EditorColors::GetVec4(EditorColor::Collider);
            if (!IsSelected(entity, selected))
                color.a *= UnselectedAlpha;

            const TransformComponent world = entity.GetWorldTransform();
            const CharacterGeometry3D geometry = GetControllerGeometry(controller, world.Scale);

            DrawCapsuleLines(lines, world.Position + geometry.Center, { 0.0f, 1.0f, 0.0f }, { 1.0f, 0.0f, 0.0f },
                             { 0.0f, 0.0f, 1.0f }, geometry.Radius, geometry.HalfHeight, color);
        }

        void DrawEntityColliders3D(LineRenderer& lines, const Entity entity, const std::span<const Entity> selected)
        {
            const glm::vec4 color = GetCollider3DColor(entity, selected);
            if (const auto* box = entity.TryGetComponent<BoxCollider3DComponent>())
                DrawBoxCollider3D(lines, entity, *box, color);
            if (const auto* sphere = entity.TryGetComponent<SphereCollider3DComponent>())
                DrawSphereCollider3D(lines, entity, *sphere, color);
            if (const auto* capsule = entity.TryGetComponent<CapsuleCollider3DComponent>())
                DrawCapsuleCollider3D(lines, entity, *capsule, color);
            if (const auto* hull = entity.TryGetComponent<ConvexHullCollider3DComponent>())
                DrawMeshBounds3D(lines, entity, hull->Mesh, color);
            if (const auto* mesh = entity.TryGetComponent<MeshCollider3DComponent>())
                DrawMeshBounds3D(lines, entity, mesh->Mesh, color);
            if (const auto* controller = entity.TryGetComponent<CharacterController3DComponent>())
                DrawCharacterController3D(lines, entity, *controller, selected);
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

    void DrawColliders2D(LineRenderer& lines, Scene& scene, const GizmoView& view,
                         const std::span<const Entity> selected, const ColliderVisibility visibility)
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
            for (const Entity entity : selected)
            {
                if (!entity.IsValid()) continue;

                if (const auto* box = entity.TryGetComponent<BoxCollider2DComponent>(); box != nullptr && hasBudget())
                    DrawBoxCollider(lines, entity, *box, pass);
                if (const auto* circle = entity.TryGetComponent<CircleCollider2DComponent>(); circle != nullptr && hasBudget())
                    DrawCircleCollider(lines, entity, *circle, pass);
                if (const auto* tiles = entity.TryGetComponent<TilemapCollider2DComponent>())
                    DrawTilemapCollider(lines, entity, *tiles, pass);
            }
            return;
        }

        const auto isShown = [selected](const Entity entity)
        {
            return IsSelected(entity, selected) || entity.IsActiveInHierarchy();
        };

        scene.Each<BoxCollider2DComponent>([&](const Entity entity, const BoxCollider2DComponent& collider)
        {
            if (isShown(entity) && hasBudget())
                DrawBoxCollider(lines, entity, collider, pass);
        });

        scene.Each<CircleCollider2DComponent>([&](const Entity entity, const CircleCollider2DComponent& collider)
        {
            if (isShown(entity) && hasBudget())
                DrawCircleCollider(lines, entity, collider, pass);
        });

        scene.Each<TilemapCollider2DComponent>([&](const Entity entity, const TilemapCollider2DComponent& collider)
        {
            if (isShown(entity))
                DrawTilemapCollider(lines, entity, collider, pass);
        });
    }

    void DrawColliders3D(LineRenderer& lines, Scene& scene, const std::span<const Entity> selected,
                         const ColliderVisibility visibility)
    {
        if (visibility == ColliderVisibility::Off) return;

        const auto hasBudget = [&lines] { return lines.GetRemainingLines() > MaxLinesPerCollider + ReservedLines; };

        if (visibility == ColliderVisibility::Selected)
        {
            for (const Entity entity : selected)
            {
                if (entity.IsValid() && hasBudget())
                    DrawEntityColliders3D(lines, entity, selected);
            }
            return;
        }

        scene.Each<TransformComponent>([&](const Entity entity, const TransformComponent&)
        {
            if (!IsSelected(entity, selected) && !entity.IsActiveInHierarchy()) return;

            if ((HasCollider3D(entity) || entity.HasComponent<CharacterController3DComponent>()) && hasBudget())
                DrawEntityColliders3D(lines, entity, selected);
        });
    }

    void DrawSelection(LineRenderer& lines, const Entity entity)
    {
        const TransformComponent transform = entity.GetWorldTransform();
        lines.DrawRect(transform.Position, glm::abs(transform.GetScale2D()), transform.GetRotation2D(),
                       EditorColors::GetVec4(EditorColor::Selection));
    }

    void DrawLight3D(LineRenderer& lines, const Entity entity)
    {
        const auto* light = entity.TryGetComponent<Light3DComponent>();
        if (light == nullptr) return;

        const TransformComponent world = entity.GetWorldTransform();
        const glm::vec3 position = world.Position;
        const glm::vec3 forward = glm::normalize(world.Rotation * glm::vec3(0.0f, 0.0f, -1.0f));
        const glm::vec3 right = glm::normalize(world.Rotation * glm::vec3(1.0f, 0.0f, 0.0f));
        const glm::vec3 up = glm::normalize(world.Rotation * glm::vec3(0.0f, 1.0f, 0.0f));

        const glm::vec4 color(glm::max(glm::clamp(light->Color, 0.0f, 1.0f), glm::vec3(0.25f)), 0.9f);
        const glm::vec4 faint(glm::vec3(color), 0.4f);

        switch (light->Type)
        {
            case Light3DType::Directional:
            {
                constexpr f32 RingRadius = 0.35f;
                constexpr f32 RayLength = 1.5f;

                DrawCircle3D(lines, position, right, up, RingRadius, color);
                lines.DrawLine(position, position + forward * RayLength, color);
                for (const glm::vec3& offset : { right, -right, up, -up })
                {
                    const glm::vec3 start = position + offset * RingRadius;
                    lines.DrawLine(start, start + forward * RayLength, color);
                }
                break;
            }

            case Light3DType::Point:
            {
                constexpr glm::vec3 x{ 1.0f, 0.0f, 0.0f };
                constexpr glm::vec3 y{ 0.0f, 1.0f, 0.0f };
                constexpr glm::vec3 z{ 0.0f, 0.0f, 1.0f };

                DrawCircle3D(lines, position, x, y, light->Range, color);
                DrawCircle3D(lines, position, x, z, light->Range, color);
                DrawCircle3D(lines, position, y, z, light->Range, color);
                break;
            }

            case Light3DType::Spot:
            {
                constexpr f32 MaxSlope = 10.0f;
                const glm::vec3 end = position + forward * light->Range;

                const f32 outerRadius = light->Range * std::min(std::tan(light->OuterAngle * 0.5f), MaxSlope);
                const f32 innerRadius = light->Range * std::min(std::tan(light->InnerAngle * 0.5f), MaxSlope);

                DrawCircle3D(lines, end, right, up, outerRadius, color);
                DrawCircle3D(lines, end, right, up, innerRadius, faint);
                for (const glm::vec3& side : { right, -right, up, -up })
                    lines.DrawLine(position, end + side * outerRadius, color);
                break;
            }
        }
    }

    void DrawAudioSource(LineRenderer& lines, const Entity entity, const bool view3D)
    {
        const auto* source = entity.TryGetComponent<AudioSourceComponent>();
        if (source == nullptr) return;

        const AudioSpatialSettings spatial = source->Spatial.Sanitized();
        if (spatial.SpatialBlend <= 0.0f) return;

        constexpr glm::vec4 Color{ 0.55f, 0.65f, 0.95f, 0.9f };
        constexpr glm::vec4 Faint{ 0.55f, 0.65f, 0.95f, 0.35f };
        constexpr glm::vec3 X{ 1.0f, 0.0f, 0.0f };
        constexpr glm::vec3 Y{ 0.0f, 1.0f, 0.0f };
        constexpr glm::vec3 Z{ 0.0f, 0.0f, 1.0f };

        const Frame3D frame = GetFrame3D(entity);

        const auto drawSphere = [&](const f32 radius, const glm::vec4& color)
        {
            DrawCircle3D(lines, frame.Position, X, Y, radius, color);
            if (!view3D) return;
            DrawCircle3D(lines, frame.Position, X, Z, radius, color);
            DrawCircle3D(lines, frame.Position, Y, Z, radius, color);
        };

        drawSphere(spatial.MinDistance, Color);
        drawSphere(spatial.MaxDistance, Faint);

        if (!view3D || spatial.ConeOuterAngle >= AudioSpatialSettings::MaxAngle) return;

        const glm::vec3 forward = frame.Direction({ 0.0f, 0.0f, -1.0f });
        const glm::vec3 right = frame.Direction(X);
        const glm::vec3 up = frame.Direction(Y);
        const f32 length = spatial.MinDistance;

        const auto drawCone = [&](const f32 degrees, const glm::vec4& color)
        {
            const f32 half = glm::radians(degrees) * 0.5f;
            const glm::vec3 center = frame.Position + forward * (std::cos(half) * length);
            const f32 radius = std::sin(half) * length;

            DrawCircle3D(lines, center, right, up, radius, color);
            for (const glm::vec3& side : { right, -right, up, -up })
                lines.DrawLine(frame.Position, center + side * radius, color);
        };

        drawCone(spatial.ConeInnerAngle, Color);
        drawCone(spatial.ConeOuterAngle, Faint);
    }

    void DrawParticleEmitter(LineRenderer& lines, const Entity entity, const bool view3D)
    {
        const auto* emitter = entity.TryGetComponent<ParticleEmitterComponent>();
        if (emitter == nullptr || !emitter->System.IsSet()) return;

        const Ref<ParticleSystemAsset> system = AssetManager::Load<ParticleSystemAsset>(emitter->System);
        if (!system) return;

        constexpr glm::vec4 Color{ 0.48f, 0.64f, 0.97f, 0.9f };
        constexpr glm::vec3 X{ 1.0f, 0.0f, 0.0f };
        constexpr glm::vec3 Y{ 0.0f, 1.0f, 0.0f };
        constexpr glm::vec3 Z{ 0.0f, 0.0f, 1.0f };
        constexpr f32 Pi = std::numbers::pi_v<f32>;
        constexpr i32 Segments = 48;

        const ParticleEmitterShape& shape = system->GetData().Shape;
        const glm::mat4 world = entity.GetWorldTransform().GetMatrix();

        const auto point = [&](const glm::vec3& local) { return glm::vec3(world * glm::vec4(local, 1.0f)); };
        const auto line = [&](const glm::vec3& from, const glm::vec3& to) { lines.DrawLine(point(from), point(to), Color); };

        const auto arc = [&](const glm::vec3& center, const glm::vec3& axisA, const glm::vec3& axisB,
                             const f32 radius, const f32 from, const f32 to)
        {
            glm::vec3 previous = center + (axisA * std::cos(from) + axisB * std::sin(from)) * radius;
            for (i32 i = 1; i <= Segments; ++i)
            {
                const f32 angle = from + (to - from) * static_cast<f32>(i) / Segments;
                const glm::vec3 next = center + (axisA * std::cos(angle) + axisB * std::sin(angle)) * radius;
                line(previous, next);
                previous = next;
            }
        };

        const f32 radius = shape.Radius;

        switch (shape.Shape)
        {
            case ParticleShape::Point:
            {
                constexpr f32 Size = 0.15f;
                line(-X * Size, X * Size);
                line(-Y * Size, Y * Size);
                if (view3D)
                    line(-Z * Size, Z * Size);
                break;
            }

            case ParticleShape::Sphere:
            {
                arc({}, X, Y, radius, 0.0f, 2.0f * Pi);
                if (!view3D) break;
                arc({}, X, Z, radius, 0.0f, 2.0f * Pi);
                arc({}, Z, Y, radius, 0.0f, 2.0f * Pi);
                break;
            }

            case ParticleShape::Hemisphere:
            {
                arc({}, X, Y, radius, 0.0f, Pi);
                if (!view3D)
                {
                    line(-X * radius, X * radius);
                    break;
                }
                arc({}, Z, Y, radius, 0.0f, Pi);
                arc({}, X, Z, radius, 0.0f, 2.0f * Pi);
                break;
            }

            case ParticleShape::Cone:
            {
                constexpr f32 Length = 1.0f;
                constexpr f32 MaxSlope = 10.0f;
                const f32 top = radius + Length * std::min(std::tan(glm::radians(shape.Angle)), MaxSlope);

                const auto side = [&](const glm::vec3& direction)
                {
                    line(direction * radius, direction * top + Y * Length);
                };

                side(X);
                side(-X);
                if (!view3D)
                {
                    line(-X * radius, X * radius);
                    line(-X * top + Y * Length, X * top + Y * Length);
                    break;
                }

                side(Z);
                side(-Z);
                arc({}, X, Z, radius, 0.0f, 2.0f * Pi);
                arc(Y * Length, X, Z, top, 0.0f, 2.0f * Pi);
                break;
            }

            case ParticleShape::Box:
            {
                const glm::vec3 half = shape.BoxSize * 0.5f;
                std::array<glm::vec3, 8> corners{};
                for (usize i = 0; i < corners.size(); ++i)
                    corners[i] = glm::vec3((i & 1) ? half.x : -half.x, (i & 2) ? half.y : -half.y,
                                           (i & 4) ? half.z : -half.z);

                for (usize i = 0; i < corners.size(); ++i)
                {
                    for (const usize bit : { 1u, 2u, 4u })
                    {
                        if ((i & bit) == 0)
                            line(corners[i], corners[i | bit]);
                    }
                }
                break;
            }

            case ParticleShape::Circle:
            {
                arc({}, X, Y, radius, 0.0f, 2.0f * Pi);
                break;
            }
        }
    }
}
