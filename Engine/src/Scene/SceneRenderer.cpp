#include "Engine/Scene/SceneRenderer.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Scene/Components.h"
#include "Engine/Scene/SceneCamera.h"
#include "Engine/Scene/SceneParticles.h"
#include "Engine/Scene/Components/ParticleEmitterComponent.h"
#include "Engine/Math/MathUtils.h"
#include "Engine/Assets/AssetManager.h"
#include "Engine/Assets/AssetRegistry.h"
#include "Engine/Assets/Tileset.h"
#include "Engine/Assets/ParticleSystem.h"
#include "Engine/Math/AABB.h"
#include "Engine/Math/Frustum.h"
#include "Engine/Renderer/Renderer.h"
#include "Engine/Renderer/Renderer2D.h"
#include "Engine/Renderer/MeshRenderer.h"
#include "Engine/Renderer/Light2D.h"
#include "Engine/Renderer/Light3D.h"
#include "Renderer/ParticleRenderer.h"
#include "Renderer/ParticleSimulation.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <compare>
#include <optional>
#include <span>
#include <vector>

namespace ByteForge
{
    namespace
    {
        struct SpriteDrawItem
        {
            entt::entity Handle;
            i32 Layer;
            TransformComponent World;
            f32 Depth = 0.0f;
            bool IsTilemap = false;
            bool IsParticles = false;
        };

        constexpr f32 FlatThreshold     = 0.9999f;

        constexpr std::array<Light3D, 1> DefaultLights3D{{
            { .Type = Light3DType::Directional, .Direction = { -0.4f, -1.0f, -0.3f } }
        }};

        struct WorldRect
        {
            glm::vec2 Min{ 0.0f };
            glm::vec2 Max{ 0.0f };
        };

        WorldRect GetVisibleRect(const Camera& camera, const f32 planeZ)
        {
            constexpr f32 Unbounded = 1e30f;

            WorldRect rect{ glm::vec2(std::numeric_limits<f32>::max()), glm::vec2(std::numeric_limits<f32>::lowest()) };
            for (const glm::vec2 corner : { glm::vec2(-1.0f, -1.0f), glm::vec2(1.0f, -1.0f),
                                            glm::vec2(-1.0f, 1.0f), glm::vec2(1.0f, 1.0f) })
            {
                const std::optional<glm::vec3> hit = IntersectPlaneZ(NdcPointToRay(camera, corner), planeZ,
                                                                     camera.IsPerspective());
                if (!hit)
                    return { glm::vec2(-Unbounded), glm::vec2(Unbounded) };

                rect.Min = glm::min(rect.Min, glm::vec2(*hit));
                rect.Max = glm::max(rect.Max, glm::vec2(*hit));
            }
            return rect;
        }

        struct ResolvedTile
        {
            Ref<Texture2D> Texture;
            glm::vec2 UVMin{ 0.0f };
            glm::vec2 UVMax{ 1.0f };
        };

        std::optional<ResolvedTile> ResolveTile(const TileRef& ref)
        {
            if (!ref.IsSet())
                return std::nullopt;

            const TileData* tile = AssetManager::Load<TilesetAsset>(ref.Tileset)->FindTile(ref.Tile);
            if (tile == nullptr || !AssetRegistry::Contains(tile->Sprite))
                return std::nullopt;

            const Ref<Sprite> sprite = AssetManager::LoadSprite(tile->Sprite);
            return ResolvedTile{ sprite->GetTexture(), sprite->GetUVMin(), sprite->GetUVMax() };
        }

        void DrawTilemap(Renderer2D& renderer, const TilemapComponent& tilemap, const TransformComponent& world,
                         const WorldRect& visible, const u32 pickingId)
        {
            if (tilemap.IsEmpty()) return;

            const glm::mat4 worldMatrix = world.GetMatrix();
            const glm::mat4 cellScale = glm::scale(glm::mat4(1.0f), glm::vec3(tilemap.CellSize, 1.0f));

            glm::vec2 localMin(std::numeric_limits<f32>::lowest());
            glm::vec2 localMax(std::numeric_limits<f32>::max());

            if ((world.Rotation * glm::vec3(0.0f, 0.0f, 1.0f)).z > FlatThreshold)
            {
                const f32 angle = world.GetRotation2D();
                const glm::vec2 scale = world.GetScale2D();
                const f32 cosine = std::cos(angle);
                const f32 sine = std::sin(angle);
                const glm::vec2 origin(world.Position);

                const auto toLocal = [&](const glm::vec2 point)
                {
                    const glm::vec2 offset = point - origin;
                    const glm::vec2 unrotated{ cosine * offset.x + sine * offset.y, -sine * offset.x + cosine * offset.y };
                    return glm::vec2(SafeDivide(unrotated.x, scale.x, unrotated.x),
                                     SafeDivide(unrotated.y, scale.y, unrotated.y));
                };

                localMin = glm::vec2(std::numeric_limits<f32>::max());
                localMax = glm::vec2(std::numeric_limits<f32>::lowest());
                for (const glm::vec2 corner : { visible.Min, glm::vec2(visible.Max.x, visible.Min.y),
                                                glm::vec2(visible.Min.x, visible.Max.y), visible.Max })
                {
                    const glm::vec2 local = toLocal(corner);
                    localMin = glm::min(localMin, local);
                    localMax = glm::max(localMax, local);
                }
            }

            const std::span<const TileRef> palette = tilemap.GetPalette();
            std::vector<std::optional<ResolvedTile>> resolved;
            resolved.reserve(palette.size());
            for (const TileRef& ref : palette)
                resolved.push_back(ResolveTile(ref));

            const glm::vec2 chunkExtent = tilemap.CellSize * static_cast<f32>(TilemapChunk::Size);

            for (const auto& [coord, chunk] : tilemap.GetChunks())
            {
                const glm::vec2 chunkMin = glm::vec2(coord) * chunkExtent;
                const glm::vec2 chunkMax = chunkMin + chunkExtent;
                if (chunkMax.x < localMin.x || chunkMin.x > localMax.x ||
                    chunkMax.y < localMin.y || chunkMin.y > localMax.y)
                    continue;

                for (usize i = 0; i < TilemapChunk::CellCount; ++i)
                {
                    const u16 value = chunk.Cells[i];
                    if (value == 0 || !resolved[value - 1]) continue;

                    const ResolvedTile& tile = *resolved[value - 1];
                    const glm::ivec2 cell = coord * TilemapChunk::Size + TilemapComponent::LocalCell(i);
                    const glm::vec2 center = tilemap.GetCellCenter(cell);

                    const glm::mat4 transform = glm::translate(worldMatrix, glm::vec3(center, 0.0f)) * cellScale;
                    renderer.DrawQuad(transform, tile.Texture, tile.UVMin, tile.UVMax,
                                      tilemap.Color, tilemap.Material, pickingId);
                }
            }
        }

        Ref<MaterialAsset> ResolveSubmeshMaterial(const MeshRendererComponent& meshRenderer,
                                                  const std::span<const UUID> modelMaterials, const usize slot)
        {
            UUID handle = meshRenderer.GetMaterial(slot);
            if (!handle.IsSet() && slot < modelMaterials.size())
                handle = modelMaterials[slot];

            return handle.IsSet() ? AssetManager::Load<MaterialAsset>(handle) : nullptr;
        }

        std::vector<Light3D> CollectLights3D(const Scene& scene, Scene::WorldCache& worlds)
        {
            const entt::registry& registry = scene.GetRegistry();

            std::vector<Light3D> lights;
            for (const auto handle : registry.view<const TransformComponent, const Light3DComponent>())
            {
                if (!scene.IsActiveInHierarchy(handle)) continue;

                const auto& light = registry.get<Light3DComponent>(handle);
                const TransformComponent& world = scene.GetCachedRenderTransform(handle, worlds);

                lights.push_back({
                    .Id               = static_cast<u64>(registry.get<UUIDComponent>(handle).ID),
                    .Type             = light.Type,
                    .Position         = world.Position,
                    .Direction        = world.Rotation * glm::vec3(0.0f, 0.0f, -1.0f),
                    .Color            = light.Color,
                    .Intensity        = light.Intensity,
                    .Range            = light.Range,
                    .InnerAngle       = light.InnerAngle,
                    .OuterAngle       = light.OuterAngle,
                    .CastShadows      = light.CastShadows,
                    .ShadowStrength   = light.ShadowStrength,
                    .ShadowDepthBias  = light.ShadowDepthBias,
                    .ShadowNormalBias = light.ShadowNormalBias
                });
            }
            return lights;
        }

        std::span<const Light3D> LightsOrDefault(const Scene& scene, const std::vector<Light3D>& lights)
        {
            const bool hasLights = !scene.GetRegistry().view<const Light3DComponent>().empty();
            return hasLights ? std::span<const Light3D>(lights) : std::span<const Light3D>(DefaultLights3D);
        }

        std::span<const UUID> GetModelMaterials(const MeshRendererComponent& meshRenderer)
        {
            return meshRenderer.Mesh.IsSet() ? AssetManager::GetMeshMaterials(meshRenderer.Mesh)
                                             : std::span<const UUID>{};
        }
    }

    SceneRenderer::SceneRenderer() = default;
    SceneRenderer::~SceneRenderer() = default;

    void SceneRenderer::PrepareRendering(const Scene& scene, MeshRenderer& meshes, const Camera& camera)
    {
        scene.GetParticles().Dispatch();

        const entt::registry& registry = scene.GetRegistry();

        meshes.PrepareEnvironment(scene.GetEnvironment());

        Scene::WorldCache worlds;
        const std::vector<Light3D> lights = CollectLights3D(scene, worlds);

        std::vector<ShadowCaster> casters;
        for (const auto handle : registry.view<const TransformComponent, const MeshRendererComponent>())
        {
            const auto& meshRenderer = registry.get<MeshRendererComponent>(handle);
            if (!meshRenderer.CastShadows || !scene.IsActiveInHierarchy(handle)) continue;

            const Ref<Mesh> mesh = ResolveMesh(meshRenderer, meshes);
            if (!mesh) continue;

            const glm::mat4 model = scene.GetCachedRenderTransform(handle, worlds).GetMatrix();
            const AABB bounds = TransformBounds({ .Min = mesh->GetBoundsMin(), .Max = mesh->GetBoundsMax() }, model);
            const std::span<const UUID> modelMaterials = GetModelMaterials(meshRenderer);

            for (usize slot = 0; slot < mesh->GetSubmeshes().size(); ++slot)
            {
                casters.push_back({
                    .Geometry  = mesh,
                    .Submesh   = slot,
                    .Material  = ResolveSubmeshMaterial(meshRenderer, modelMaterials, slot),
                    .Transform = model,
                    .Bounds    = bounds
                });
            }
        }

        meshes.RenderShadows(camera, LightsOrDefault(scene, lights), casters);
    }

    void SceneRenderer::RenderMeshes(const Scene& scene, MeshRenderer& meshes,
                                     const Camera& camera, const bool drawSkybox)
    {
        const entt::registry& registry = scene.GetRegistry();
        const auto meshView = registry.view<const TransformComponent, const MeshRendererComponent>();

        Scene::WorldCache worlds;
        worlds.reserve(meshView.size_hint());
        const std::vector<Light3D> lights = CollectLights3D(scene, worlds);

        meshes.BeginScene(camera, LightsOrDefault(scene, lights), scene.GetEnvironment());
        if (drawSkybox)
            meshes.DrawSkybox();

        const u64 frame = Renderer::GetFrameNumber();
        BeginMotionFrame(scene, frame);

        const Frustum frustum = Frustum::FromViewProjection(camera.GetViewProjection());

        for (const auto handle : meshView)
        {
            if (!scene.IsActiveInHierarchy(handle)) continue;

            const auto& meshRenderer = meshView.get<const MeshRendererComponent>(handle);

            const Ref<Mesh> mesh = ResolveMesh(meshRenderer, meshes);
            if (!mesh) continue;

            const glm::mat4 model = scene.GetCachedRenderTransform(handle, worlds).GetMatrix();
            const glm::mat4& previous = TrackMeshMotion(handle, model, frame);

            const AABB bounds{ .Min = mesh->GetBoundsMin(), .Max = mesh->GetBoundsMax() };
            if (!frustum.Intersects(TransformBounds(bounds, model))) continue;

            const u32 pickingId = Scene::ToPickingId(handle);
            const std::span<const UUID> modelMaterials = GetModelMaterials(meshRenderer);

            for (usize slot = 0; slot < mesh->GetSubmeshes().size(); ++slot)
            {
                meshes.DrawSubmesh(mesh, slot, model, ResolveSubmeshMaterial(meshRenderer, modelMaterials, slot),
                                   meshRenderer.Color, pickingId, meshRenderer.ReceiveShadows, previous);
            }
        }
        meshes.EndScene();
    }

    void SceneRenderer::RenderSprites(const Scene& scene, Renderer2D& sprites, const Camera& camera)
    {
        const entt::registry& registry = scene.GetRegistry();

        const auto view = registry.view<const TransformComponent, const SpriteRendererComponent>();
        const auto tilemaps = registry.view<const TransformComponent, const TilemapComponent>();
        const auto lightView = registry.view<const TransformComponent, const Light2DComponent>();
        const auto emitters = registry.view<const TransformComponent, const ParticleEmitterComponent>();
        const SceneParticles& particles = scene.GetParticles();

        Scene::WorldCache worlds;
        worlds.reserve(view.size_hint() + tilemaps.size_hint() + lightView.size_hint() + emitters.size_hint());

        std::vector<Light2D> lights;
        for (const auto handle : lightView)
        {
            if (!scene.IsActiveInHierarchy(handle)) continue;

            const auto& light = lightView.get<const Light2DComponent>(handle);
            const TransformComponent& world = scene.GetCachedRenderTransform(handle, worlds);
            const bool spot = light.Type == Light2DType::Spot;
            const f32 angle = world.GetRotation2D();

            lights.push_back({
                .Global      = light.Type == Light2DType::Global,
                .Position    = glm::vec2(world.Position),
                .Direction   = { std::cos(angle), std::sin(angle) },
                .Color       = light.Color,
                .Intensity   = light.Intensity,
                .Radius      = light.Radius,
                .InnerRadius = light.InnerRadius,
                .OuterAngle  = spot ? light.OuterAngle : Light2D::FullCircle,
                .InnerAngle  = spot ? light.InnerAngle : Light2D::FullCircle
            });
        }

        sprites.BeginScene(camera, lights);

        const glm::vec3 eye = camera.GetPosition();
        const glm::vec3 forward = camera.GetForward();
        const auto depthOf = [&eye, &forward](const TransformComponent& world)
        {
            return glm::dot(world.Position - eye, forward);
        };

        std::vector<SpriteDrawItem> queue;
        queue.reserve(view.size_hint() + tilemaps.size_hint());
        for (const auto handle : view)
        {
            if (!scene.IsActiveInHierarchy(handle)) continue;

            const auto& spriteRenderer = view.get<const SpriteRendererComponent>(handle);
            const TransformComponent& world = scene.GetCachedRenderTransform(handle, worlds);
            queue.push_back({ handle, spriteRenderer.SortingLayer, world, depthOf(world) });
        }

        for (const auto handle : tilemaps)
        {
            if (!scene.IsActiveInHierarchy(handle)) continue;

            const auto& tilemap = tilemaps.get<const TilemapComponent>(handle);
            const TransformComponent& world = scene.GetCachedRenderTransform(handle, worlds);
            queue.push_back({ handle, tilemap.SortingLayer, world, depthOf(world), true });
        }

        for (const auto handle : emitters)
        {
            if (particles.GetSimulation(handle) == nullptr || !scene.IsActiveInHierarchy(handle)) continue;

            const auto& emitter = emitters.get<const ParticleEmitterComponent>(handle);
            const TransformComponent& world = scene.GetCachedRenderTransform(handle, worlds);
            queue.push_back({ handle, emitter.SortingLayer, world, depthOf(world), false, true });
        }

        const Renderer2DSpec& spriteSpec = sprites.GetSpec();
        const ParticleRendererSpec particleSpec{
            .ColorFormat    = spriteSpec.ColorFormat,
            .DepthFormat    = spriteSpec.DepthFormat,
            .EntityIdFormat = spriteSpec.EntityIdFormat
        };
        if (!m_ParticleRenderer || m_ParticleRenderer->GetSpec() != particleSpec)
            m_ParticleRenderer = MakeScope<ParticleRenderer>(particleSpec);

        std::ranges::stable_sort(queue, [](const SpriteDrawItem& a, const SpriteDrawItem& b)
        {
            if (a.Layer != b.Layer)
                return a.Layer < b.Layer;

            return std::strong_order(b.Depth, a.Depth) < 0;
        });

        for (const SpriteDrawItem& item : queue)
        {
            const u32 pickingId = Scene::ToPickingId(item.Handle);

            if (item.IsTilemap)
            {
                DrawTilemap(sprites, tilemaps.get<const TilemapComponent>(item.Handle), item.World,
                            GetVisibleRect(camera, item.World.Position.z), pickingId);
                continue;
            }

            if (item.IsParticles)
            {
                const auto& emitter = emitters.get<const ParticleEmitterComponent>(item.Handle);
                const Ref<ParticleSystemAsset> system = AssetManager::Load<ParticleSystemAsset>(emitter.System);
                const ParticleSimulation* simulation = particles.GetSimulation(item.Handle);
                if (!system || simulation == nullptr) continue;

                const ParticleSystemData& data = system->GetData();
                const Ref<Texture2D> texture = AssetManager::GetLoadedTexture2D(data.Texture);

                sprites.Flush();
                m_ParticleRenderer->Draw(item.Handle, *simulation, data, item.World.GetMatrix(),
                                         texture ? texture : sprites.GetWhiteTexture(), pickingId);
                continue;
            }

            const auto& spriteRenderer = view.get<const SpriteRendererComponent>(item.Handle);

            const Ref<Sprite>& sprite = spriteRenderer.Sprite;
            const Ref<Texture2D>& texture = sprite ? sprite->GetTexture() : sprites.GetWhiteTexture();
            const glm::vec2 uvMin = sprite ? sprite->GetUVMin() : glm::vec2(0.0f);
            const glm::vec2 uvMax = sprite ? sprite->GetUVMax() : glm::vec2(1.0f);

            sprites.DrawQuad(spriteRenderer.GetWorldMatrix(item.World), texture, uvMin, uvMax,
                             spriteRenderer.Color, spriteRenderer.Material, pickingId);
        }

        sprites.EndScene();
    }

    Ref<Mesh> SceneRenderer::ResolveMesh(const MeshRendererComponent& component, MeshRenderer& meshes)
    {
        return component.Mesh.IsSet() ? AssetManager::LoadMesh(component.Mesh) : meshes.GetPrimitive(component.Shape);
    }

    void SceneRenderer::BeginMotionFrame(const Scene& scene, const u64 frame)
    {
        if (&scene != m_MotionScene)
        {
            m_MeshMotion.clear();
            m_MotionScene = &scene;
        }

        if (frame == m_MeshMotionFrame) return;

        std::erase_if(m_MeshMotion, [frame](const auto& entry) { return entry.second.Frame + 1 < frame; });
        m_MeshMotionFrame = frame;
    }

    const glm::mat4& SceneRenderer::TrackMeshMotion(const entt::entity handle,
                                                    const glm::mat4& current, const u64 frame)
    {
        const auto [it, added] = m_MeshMotion.try_emplace(handle, MeshMotion{
            .Current  = current,
            .Previous = current,
            .Frame    = frame
        });

        MeshMotion& motion = it->second;
        if (!added && motion.Frame != frame)
        {
            motion.Previous = motion.Current;
            motion.Current = current;
            motion.Frame = frame;
        }

        return motion.Previous;
    }
}
