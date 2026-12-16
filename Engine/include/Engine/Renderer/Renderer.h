#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Renderer/Mesh.h"
#include "Engine/Renderer/Material.h"
#include "Engine/Renderer/Camera.h"
#include "Engine/Renderer/RenderTarget.h"
#include "Engine/Renderer/DrawRange.h"
#include "Engine/Renderer/SceneLighting.h"
#include "Engine/Renderer/ViewportRect.h"
#include "Engine/Renderer/DispatchSize.h"
#include "Engine/Renderer/ComputeKernel.h"
#include "Engine/Renderer/IndirectArguments.h"
#include "Engine/Renderer/StorageBuffer.h"

#include <cstddef>
#include <span>
#include <type_traits>

namespace ByteForge
{
    class BYTEFORGE_API Renderer
    {
    public:
        static void BeginFrame();

        static void BeginScene(const Camera& camera, const SceneLighting& lighting = {});

        static void Submit(const Ref<Material>& material, const Ref<Mesh>& mesh, const DrawRange& range = {})
        {
            SubmitRaw(material, mesh, {}, range);
        }

        template<typename T>
        static void Submit(const Ref<Material>& material, const Ref<Mesh>& mesh,
                           const T& pushConstants, const DrawRange& range = {})
        {
            static_assert(std::is_trivially_copyable_v<T>, "Push constant data must be trivially copyable");
            SubmitRaw(material, mesh, std::as_bytes(std::span(&pushConstants, 1)), range);
        }

        static void SubmitRaw(const Ref<Material>& material, const Ref<Mesh>& mesh,
                              std::span<const std::byte> pushConstants, const DrawRange& range = {});

        static void SubmitIndirect(const Ref<Material>& material, const Ref<Mesh>& mesh,
                                   const Ref<StorageBuffer>& arguments, const u64 offset = 0)
        {
            SubmitIndirectRaw(material, mesh, {}, arguments, offset);
        }

        template<typename T>
        static void SubmitIndirect(const Ref<Material>& material, const Ref<Mesh>& mesh, const T& pushConstants,
                                   const Ref<StorageBuffer>& arguments, const u64 offset = 0)
        {
            static_assert(std::is_trivially_copyable_v<T>, "Push constant data must be trivially copyable");
            SubmitIndirectRaw(material, mesh, std::as_bytes(std::span(&pushConstants, 1)), arguments, offset);
        }

        static void SubmitIndirectRaw(const Ref<Material>& material, const Ref<Mesh>& mesh,
                                      std::span<const std::byte> pushConstants,
                                      const Ref<StorageBuffer>& arguments, u64 offset);

        static void Dispatch(const Ref<ComputeKernel>& kernel, const DispatchSize& groups)
        {
            DispatchRaw(kernel, groups, {});
        }

        template<typename T>
        static void Dispatch(const Ref<ComputeKernel>& kernel, const T& pushConstants, const DispatchSize& groups)
        {
            static_assert(std::is_trivially_copyable_v<T>, "Push constant data must be trivially copyable");
            DispatchRaw(kernel, groups, std::as_bytes(std::span(&pushConstants, 1)));
        }

        static void DispatchRaw(const Ref<ComputeKernel>& kernel, const DispatchSize& groups,
                                std::span<const std::byte> pushConstants);

        static void DispatchIndirect(const Ref<ComputeKernel>& kernel, const Ref<StorageBuffer>& arguments,
                                     const u64 offset = 0)
        {
            DispatchIndirectRaw(kernel, {}, arguments, offset);
        }

        template<typename T>
        static void DispatchIndirect(const Ref<ComputeKernel>& kernel, const T& pushConstants,
                                     const Ref<StorageBuffer>& arguments, const u64 offset = 0)
        {
            static_assert(std::is_trivially_copyable_v<T>, "Push constant data must be trivially copyable");
            DispatchIndirectRaw(kernel, std::as_bytes(std::span(&pushConstants, 1)), arguments, offset);
        }

        static void DispatchIndirectRaw(const Ref<ComputeKernel>& kernel, std::span<const std::byte> pushConstants,
                                        const Ref<StorageBuffer>& arguments, u64 offset);

        static void DispatchAndWait(const Ref<ComputeKernel>& kernel, const DispatchSize& groups)
        {
            DispatchAndWaitRaw(kernel, groups, {});
        }

        template<typename T>
        static void DispatchAndWait(const Ref<ComputeKernel>& kernel,
                                    const T& pushConstants, const DispatchSize& groups)
        {
            static_assert(std::is_trivially_copyable_v<T>, "Push constant data must be trivially copyable");
            DispatchAndWaitRaw(kernel, groups, std::as_bytes(std::span(&pushConstants, 1)));
        }

        static void DispatchAndWaitRaw(const Ref<ComputeKernel>& kernel, const DispatchSize& groups,
                                       std::span<const std::byte> pushConstants);

        static void EndFrame();

        static void BeginRenderTarget(const Ref<RenderTarget>& target,
                                      RenderTargetLoad load = RenderTargetLoad::Clear);
        static void EndRenderTarget();

        static void SetViewport(const ViewportRect& rect);
        static void ResetViewport();

        static void SetTargetViewport(const ViewportRect& rect);

        static void OnFramebufferResized();

        static void WaitIdle();

        [[nodiscard]] static u64 GetFrameNumber();
        [[nodiscard]] static bool IsFrameSkipped();

        [[nodiscard]] static bool IsSrgb(ImageFormat format);
        [[nodiscard]] static bool StoresLinearColor(ImageFormat format);
    };
}
