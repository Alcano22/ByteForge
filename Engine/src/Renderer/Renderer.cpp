#include "Engine/Renderer/Renderer.h"
#include "RenderBackend.h"

#include <glm/glm.hpp>

#include <stdexcept>
#include <span>

namespace ByteForge
{
    void Renderer::BeginFrame() { RenderBackend::Get().BeginFrame(); }
    void Renderer::EndFrame() { RenderBackend::Get().EndFrame(); }

    void Renderer::BeginScene(const Camera& camera, const SceneLighting& lighting)
    {
        const std::span<const SceneLight2D> lights2D = lighting.Lights2D;
        if (lights2D.size() > MaxLights2D)
        {
            throw LogicError("Renderer::BeginScene: at most {} 2D lights per scene, got {}",
                             MaxLights2D, lights2D.size());
        }

        const std::span<const SceneDirectionalLight> directional = lighting.DirectionalLights;
        const std::span<const SceneLight3D> lights3D = lighting.Lights3D;
        if (directional.size() > MaxDirectionalLights || lights3D.size() > MaxLights3D)
        {
            throw LogicError("Renderer::BeginScene: at most {} directional and {} other 3D lights per scene, "
                             "got {} and {}", MaxDirectionalLights, MaxLights3D, directional.size(), lights3D.size());
        }

        const std::span<const SceneShadowTile> tiles = lighting.LocalShadows.Tiles;
        if (tiles.size() > MaxShadowTiles)
        {
            throw LogicError("Renderer::BeginScene: at most {} shadow tiles per scene, got {}",
                             MaxShadowTiles, tiles.size());
        }

        SceneUniforms uniforms;

        const glm::mat4& viewProjection = camera.GetViewProjection();
        glm::mat4 jitter(1.0f);
        jitter[3][0] = lighting.Motion.Jitter.x;
        jitter[3][1] = lighting.Motion.Jitter.y;

        uniforms.ViewProjection           = jitter * viewProjection;
        uniforms.UnjitteredViewProjection = viewProjection;
        uniforms.PreviousViewProjection   = lighting.Motion.PreviousViewProjection.value_or(viewProjection);

        uniforms.CameraPosition = glm::vec4(camera.GetPosition(), 1.0f);
        uniforms.AmbientColor   = glm::vec4(lighting.Ambient, 0.0f);

        uniforms.Light2DCount = glm::uvec4(static_cast<u32>(lights2D.size()), 0u, 0u, 0u);
        for (usize i = 0; i < lights2D.size(); ++i)
        {
            const SceneLight2D& light = lights2D[i];
            uniforms.Lights2D[i] = {
                .PositionRadius = glm::vec4(light.Position, light.Radius, light.InnerRadius),
                .Color          = glm::vec4(light.Color, 0.0f),
                .DirectionCone  = glm::vec4(light.Direction, light.CosOuter, light.CosInner)
            };
        }

        uniforms.Light3DCount = glm::uvec4(static_cast<u32>(directional.size()),
                                           static_cast<u32>(lights3D.size()), 0u, 0u);
        for (usize i = 0; i < directional.size(); ++i)
        {
            uniforms.DirectionalLights[i] = {
                .Direction = glm::vec4(directional[i].Direction, directional[i].CastsShadows ? 1.0f : 0.0f),
                .Color     = glm::vec4(directional[i].Color, 0.0f)
            };
        }

        for (usize i = 0; i < lights3D.size(); ++i)
        {
            const SceneLight3D& light = lights3D[i];
            const bool shadowed = light.ShadowTile >= 0 && static_cast<usize>(light.ShadowTile) < tiles.size();
            uniforms.Lights3D[i] = {
                .PositionRange  = glm::vec4(light.Position, light.Range),
                .ColorInner     = glm::vec4(light.Color, light.CosInner),
                .DirectionOuter = glm::vec4(light.Direction, light.CosOuter),
                .Shadow         = glm::vec4(shadowed ? static_cast<f32>(light.ShadowTile) : -1.0f,
                                            light.ShadowStrength, light.ShadowDepthBias, light.ShadowNormalBias)
            };
        }

        const SceneEnvironment& environment = lighting.Environment;
        for (usize i = 0; i < environment.AmbientSH.size(); ++i)
            uniforms.AmbientSH[i] = glm::vec4(environment.AmbientSH[i], 0.0f);
        uniforms.SkyColor            = glm::vec4(environment.SkyColor, 0.0f);
        uniforms.HorizonColor        = glm::vec4(environment.HorizonColor, 0.0f);
        uniforms.GroundColor         = glm::vec4(environment.GroundColor, 0.0f);
        uniforms.SunDirection        = glm::vec4(environment.SunDirection, environment.SunCosOuter);
        uniforms.SunColor            = glm::vec4(environment.SunColor, environment.SunCosInner);
        uniforms.EnvironmentSpecular = environment.Specular;

        const SceneShadows& shadows = lighting.Shadows;
        uniforms.ShadowMatrices = shadows.Matrices;
        uniforms.ShadowCascades = shadows.Cascades;
        uniforms.ShadowParams   = shadows.Params;
        uniforms.ShadowCamera   = shadows.Camera;
        uniforms.ShadowMap      = shadows.Map;

        for (usize i = 0; i < tiles.size(); ++i)
            uniforms.ShadowTiles[i] = { .ViewProjection = tiles[i].ViewProjection, .Rect = tiles[i].Rect };
        uniforms.LocalShadowAtlas = glm::vec4(lighting.LocalShadows.AtlasTexel, 0.0f, 0.0f, 0.0f);

        const SceneAmbientOcclusion& occlusion = lighting.AmbientOcclusion;
        uniforms.AmbientOcclusion = glm::vec4(occlusion.Enabled ? 1.0f : 0.0f,
                                              occlusion.Enabled && occlusion.SpecularOcclusion ? 1.0f : 0.0f,
                                              occlusion.Enabled && occlusion.Debug ? 1.0f : 0.0f, 0.0f);

        RenderBackend::Get().BeginScene(uniforms);
    }

    void Renderer::SubmitRaw(const Ref<Material>& material, const Ref<Mesh>& mesh,
                             const std::span<const std::byte> pushConstants, const DrawRange& range)
    {
        if (!material || !mesh)
            throw LogicError("Renderer::Submit: material and mesh must not be null");

        RenderBackend::Get().Submit(*material, *mesh, pushConstants, range);
    }

    void Renderer::SubmitIndirectRaw(const Ref<Material>& material, const Ref<Mesh>& mesh,
                                     const std::span<const std::byte> pushConstants,
                                     const Ref<StorageBuffer>& arguments, const u64 offset)
    {
        if (!material || !mesh || !arguments)
            throw LogicError("Renderer::SubmitIndirect: material, mesh and arguments must not be null");

        RenderBackend::Get().SubmitIndirect(*material, *mesh, pushConstants, *arguments, offset);
    }

    void Renderer::DispatchRaw(const Ref<ComputeKernel>& kernel, const DispatchSize& groups,
                               const std::span<const std::byte> pushConstants)
    {
        if (!kernel)
            throw LogicError("Renderer::Dispatch: the compute kernel must not be null");

        RenderBackend::Get().Dispatch(*kernel->m_Bindings, groups, pushConstants);
    }

    void Renderer::DispatchIndirectRaw(const Ref<ComputeKernel>& kernel, const std::span<const std::byte> pushConstants,
                                       const Ref<StorageBuffer>& arguments, const u64 offset)
    {
        if (!kernel || !arguments)
            throw LogicError("Renderer::DispatchIndirect: the compute kernel and arguments must not be null");

        RenderBackend::Get().DispatchIndirect(*kernel->m_Bindings, pushConstants, *arguments, offset);
    }

    void Renderer::DispatchAndWaitRaw(const Ref<ComputeKernel>& kernel, const DispatchSize& groups,
                                      const std::span<const std::byte> pushConstants)
    {
        if (!kernel)
            throw LogicError("Renderer::DispatchAndWait: the compute kernel must not be null");

        RenderBackend::Get().DispatchAndWait(*kernel->m_Bindings, groups, pushConstants);
    }

    void Renderer::BeginRenderTarget(const Ref<RenderTarget>& target, const RenderTargetLoad load)
    {
        if (!target)
            throw LogicError("Renderer::BeginRenderTarget: the render target must not be null");

        RenderBackend::Get().BeginRenderTarget(*target, load);
    }

    void Renderer::EndRenderTarget() { RenderBackend::Get().EndRenderTarget(); }

    void Renderer::SetViewport(const ViewportRect& rect) { RenderBackend::Get().SetViewport(rect); }
    void Renderer::ResetViewport() { RenderBackend::Get().SetViewport(std::nullopt); }

    void Renderer::SetTargetViewport(const ViewportRect& rect) { RenderBackend::Get().SetTargetViewport(rect); }

    void Renderer::OnFramebufferResized() { RenderBackend::Get().OnFramebufferResized(); }
    void Renderer::WaitIdle() { RenderBackend::Get().WaitIdle(); }

    u64 Renderer::GetFrameNumber() { return RenderBackend::Get().GetFrameNumber(); }
    bool Renderer::IsFrameSkipped() { return RenderBackend::Get().IsFrameSkipped(); }

    bool Renderer::IsSrgb(const ImageFormat format)
    {
        if (format == ImageFormat::Swapchain)
            return RenderBackend::Get().IsSwapchainSrgb();

        return format == ImageFormat::RGBA8_SRGB;
    }

    bool Renderer::StoresLinearColor(const ImageFormat format)
    {
        return format == ImageFormat::RGBA16F || IsSrgb(format);
    }
}
