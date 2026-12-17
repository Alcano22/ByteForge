#include "Platform/Vulkan/VulkanRenderer.h"
#include "Platform/Vulkan/VulkanFrameData.h"
#include "Platform/Vulkan/VulkanPipeline.h"
#include "Platform/Vulkan/VulkanMaterial.h"
#include "Platform/Vulkan/VulkanRenderTarget.h"
#include "Platform/Vulkan/VulkanDevice.h"
#include "Platform/Vulkan/VulkanSwapchain.h"
#include "Platform/Vulkan/VulkanCommandPool.h"
#include "Platform/Vulkan/VulkanSyncObjects.h"
#include "Platform/Vulkan/VulkanVertexBuffer.h"
#include "Platform/Vulkan/VulkanIndexBuffer.h"
#include "Platform/Vulkan/VulkanStorageBuffer.h"
#include "Platform/Vulkan/VulkanUploader.h"
#include "Platform/Vulkan/VulkanHelpers.h"
#include "Engine/Renderer/Mesh.h"
#include "Engine/Renderer/IndirectArguments.h"

#include <algorithm>
#include <format>
#include <stdexcept>
#include <string>
#include <vector>

namespace ByteForge
{
    namespace
    {
        constexpr VkClearColorValue SwapchainClearColor{ .float32 = { 0.01f, 0.01f, 0.01f, 1.0f } };

        constexpr VkPipelineStageFlags2 DepthStages = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT
                                                    | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;

        constexpr VkPipelineStageFlags2 GraphicsReadStages = VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT
                                                           | VK_PIPELINE_STAGE_2_VERTEX_INPUT_BIT
                                                           | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT
                                                           | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;

        constexpr VkAccessFlags2 GraphicsReadAccess = VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT
                                                    | VK_ACCESS_2_VERTEX_ATTRIBUTE_READ_BIT
                                                    | VK_ACCESS_2_INDEX_READ_BIT
                                                    | VK_ACCESS_2_SHADER_STORAGE_READ_BIT
                                                    | VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;

        void CmdMemoryBarrier(const VkCommandBuffer commandBuffer, const VkMemoryBarrier2& barrier)
        {
            const VkDependencyInfo dependency{
                .sType              = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
                .memoryBarrierCount = 1,
                .pMemoryBarriers    = &barrier
            };
            vkCmdPipelineBarrier2(commandBuffer, &dependency);
        }

        void CmdComputeBarrier(const VkCommandBuffer commandBuffer, const ComputeHazards& hazards)
        {
            VkPipelineStageFlags2 sourceStages = 0;
            if (hazards.AfterComputeWrite || hazards.AfterComputeRead)
                sourceStages |= VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
            if (hazards.AfterGraphicsRead)
                sourceStages |= GraphicsReadStages;

            CmdMemoryBarrier(commandBuffer, {
                .sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2,
                .srcStageMask  = sourceStages,
                .srcAccessMask = hazards.AfterComputeWrite ? VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT : VkAccessFlags2{ 0 },
                .dstStageMask  = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT,
                .dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT
                               | VK_ACCESS_2_SHADER_SAMPLED_READ_BIT | VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT
            });
        }

        const VulkanStorageBuffer& ValidateIndirectArguments(const StorageBuffer& arguments, const u64 offset,
                                                             const u64 size, const char* function)
        {
            if (offset % 4 != 0)
                throw LogicError("{}: the argument offset {} must be a multiple of 4", function, offset);

            if (offset > arguments.GetSize() || size > arguments.GetSize() - offset)
            {
                throw LogicError("{}: {} bytes of arguments at offset {} exceed the buffer's {} bytes",
                                 function, size, offset, arguments.GetSize());
            }

            return static_cast<const VulkanStorageBuffer&>(arguments);
        }

        DrawRange ResolveDrawRange(const DrawRange& range, const u32 available, const bool indexed)
        {
            const char* unit = indexed ? "indices" : "vertices";

            if (range.First > available)
            {
                throw LogicError("Renderer::Submit: the draw range starts at {}, but the mesh has only {} {}",
                                 range.First, available, unit);
            }

            DrawRange resolved = range;
            if (resolved.Count == 0)
                resolved.Count = available - range.First;
            else if (range.Count > available - range.First)
            {
                throw LogicError("Renderer::Submit: the draw range [{}, {}) exceeds the {} {} of the mesh",
                                 range.First, static_cast<u64>(range.First) + range.Count, available, unit);
            }

            return resolved;
        }

        VkRenderingAttachmentInfo MakeColorAttachment(const VkImageView view, const VkAttachmentLoadOp loadOp,
                                                      const VkClearColorValue& clearColor)
        {
            return {
                .sType       = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
                .imageView   = view,
                .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                .loadOp      = loadOp,
                .storeOp     = VK_ATTACHMENT_STORE_OP_STORE,
                .clearValue  = { .color = clearColor }
            };
        }

        std::string FormatList(const std::vector<VkFormat>& formats)
        {
            if (formats.empty())
                return "none";

            std::string text;
            for (const VkFormat format : formats)
            {
                if (!text.empty())
                    text += ", ";
                text += VkFormatToString(format);
            }
            return text;
        }
    }

    VulkanRenderer::VulkanRenderer(VulkanDevice& device, VulkanSwapchain& swapchain,
                                   VulkanCommandPool& commandPool, VulkanSyncObjects& syncObjects,
                                   const VulkanFrameData& frameData, const u32 framesInFlight)
        : m_Device(device), m_Swapchain(&swapchain), m_CommandPool(commandPool),
          m_SyncObjects(syncObjects), m_FrameData(frameData), m_FramesInFlight(framesInFlight) {}

    VulkanRenderer::FrameResult VulkanRenderer::BeginFrame()
    {
        const VkFence fence = m_SyncObjects.GetInFlightFence(m_CurrentFrame);
        VK_CHECK(vkWaitForFences(m_Device.GetHandle(), 1, &fence, VK_TRUE, UINT64_MAX));

        const VkResult acquireResult = vkAcquireNextImageKHR(m_Device.GetHandle(),
                                                             m_Swapchain->GetHandle(),
                                                             UINT64_MAX,
                                                             m_SyncObjects.GetImageAvailable(m_CurrentFrame),
                                                             nullptr,
                                                             &m_CurrentImageIndex);

        if (acquireResult == VK_ERROR_OUT_OF_DATE_KHR)
        {
            m_FrameSkipped = true;
            return FrameResult::NeedsRecreation;
        }
        if (acquireResult != VK_SUCCESS && acquireResult != VK_SUBOPTIMAL_KHR)
            throw VulkanException(acquireResult, "vkAcquireNextImageKHR", __FILE__, __LINE__);

        m_FrameSkipped = false;
        m_ActivePass = Pass::None;
        m_SwapchainCleared = false;
        m_SwapchainDepthCleared = false;
        m_ActiveTarget = nullptr;
        m_ActiveColorFormats.clear();
        m_ActiveDepthFormat = VK_FORMAT_UNDEFINED;

        VK_CHECK(vkResetFences(m_Device.GetHandle(), 1, &fence));

        m_CurrentCommandBuffer = m_CommandPool.Get(m_CurrentFrame);
        VK_CHECK(vkResetCommandBuffer(m_CurrentCommandBuffer, 0));

        constexpr VkCommandBufferBeginInfo beginInfo{
            .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO
        };
        VK_CHECK(vkBeginCommandBuffer(m_CurrentCommandBuffer, &beginInfo));

        CmdImageBarrier(m_CurrentCommandBuffer, m_Swapchain->GetImages()[m_CurrentImageIndex],
                        VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                        VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_NONE,
                        VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);

        return FrameResult::Ok;
    }

    void VulkanRenderer::Submit(Material& material, const Mesh& mesh, const std::span<const std::byte> pushConstants,
                                const DrawRange& range)
    {
        auto& vulkanMaterial = static_cast<VulkanMaterial&>(material);
        ValidateDraw(vulkanMaterial, pushConstants, "Renderer::Submit");

        const auto& vertexBuffer = static_cast<const VulkanVertexBuffer&>(*mesh.GetVertexBuffer());
        const VkBuffer vertexBufferHandle = vertexBuffer.GetHandleForDraw();

        VkBuffer indexBufferHandle = nullptr;
        u32 available = mesh.GetVertexCount();
        if (mesh.HasIndexBuffer())
        {
            const auto& indexBuffer = static_cast<const VulkanIndexBuffer&>(*mesh.GetIndexBuffer());
            indexBufferHandle = indexBuffer.GetHandle();
            available = indexBuffer.GetCount();
        }

        const DrawRange resolved = ResolveDrawRange(range, available, mesh.HasIndexBuffer());

        vulkanMaterial.Flush();

        m_StorageUses.clear();
        vulkanMaterial.CollectStorageUses(m_StorageUses);
        for (const StorageUse& use : m_StorageUses)
            RecordGraphicsRead(*use.State, m_FrameData.GetFrameNumber());

        if (m_FrameSkipped || resolved.Count == 0) return;

        BindForDraw(vulkanMaterial, pushConstants, vertexBufferHandle, indexBufferHandle);

        if (indexBufferHandle != nullptr)
            vkCmdDrawIndexed(m_CurrentCommandBuffer, resolved.Count, 1, resolved.First, resolved.VertexOffset, 0);
        else
            vkCmdDraw(m_CurrentCommandBuffer, resolved.Count, 1, resolved.First, 0);
    }

    void VulkanRenderer::SubmitIndirect(Material& material, const Mesh& mesh, const std::span<const std::byte> pushConstants,
                                        const StorageBuffer& arguments, const u64 offset)
    {
        auto& vulkanMaterial = static_cast<VulkanMaterial&>(material);
        ValidateDraw(vulkanMaterial, pushConstants, "Renderer::SubmitIndirect");

        const bool indexed = mesh.HasIndexBuffer();
        const VulkanStorageBuffer& args = ValidateIndirectArguments(
            arguments, offset, indexed ? sizeof(DrawIndexedIndirectArgs) : sizeof(DrawIndirectArgs),
            "Renderer::SubmitIndirect");

        const VkBuffer vertexBufferHandle = static_cast<const VulkanVertexBuffer&>(*mesh.GetVertexBuffer()).GetHandleForDraw();
        const VkBuffer indexBufferHandle = indexed
                                         ? static_cast<const VulkanIndexBuffer&>(*mesh.GetIndexBuffer()).GetHandle()
                                         : nullptr;

        vulkanMaterial.Flush();

        m_StorageUses.clear();
        vulkanMaterial.CollectStorageUses(m_StorageUses);
        m_StorageUses.push_back({ .State = &args.GetAccessState(), .Write = false });
        for (const StorageUse& use : m_StorageUses)
            RecordGraphicsRead(*use.State, m_FrameData.GetFrameNumber());

        if (m_FrameSkipped) return;

        BindForDraw(vulkanMaterial, pushConstants, vertexBufferHandle, indexBufferHandle);

        if (indexed)
            vkCmdDrawIndexedIndirect(m_CurrentCommandBuffer, args.GetHandle(), offset, 1, sizeof(DrawIndexedIndirectArgs));
        else
            vkCmdDrawIndirect(m_CurrentCommandBuffer, args.GetHandle(), offset, 1, sizeof(DrawIndirectArgs));
    }

    void VulkanRenderer::Dispatch(Material& material, const DispatchSize& groups,
                                  const std::span<const std::byte> pushConstants)
    {
        auto& vulkanMaterial = static_cast<VulkanMaterial&>(material);
        ValidateDispatch(vulkanMaterial, pushConstants);

        const bool empty = groups.X == 0 || groups.Y == 0 || groups.Z == 0;
        if (!PrepareDispatch(vulkanMaterial, nullptr, empty)) return;

        BindForDispatch(m_CurrentCommandBuffer, vulkanMaterial, pushConstants);
        vkCmdDispatch(m_CurrentCommandBuffer, groups.X, groups.Y, groups.Z);
    }

    void VulkanRenderer::DispatchIndirect(Material& material, const std::span<const std::byte> pushConstants,
                                          const StorageBuffer& arguments, const u64 offset)
    {
        auto& vulkanMaterial = static_cast<VulkanMaterial&>(material);
        ValidateDispatch(vulkanMaterial, pushConstants);

        const VulkanStorageBuffer& args = ValidateIndirectArguments(arguments, offset, sizeof(DispatchIndirectArgs),
                                                                    "Renderer::DispatchIndirect");

        if (!PrepareDispatch(vulkanMaterial, &args.GetAccessState(), false)) return;

        BindForDispatch(m_CurrentCommandBuffer, vulkanMaterial, pushConstants);
        vkCmdDispatchIndirect(m_CurrentCommandBuffer, args.GetHandle(), offset);
    }

    bool VulkanRenderer::PrepareDispatch(VulkanMaterial& material, StorageAccessState* arguments, const bool empty)
    {
        if (m_ActivePass == Pass::Target || m_ActivePass == Pass::ImGui)
        {
            throw LogicError("Renderer::Dispatch: compute work cannot run inside a render pass, "
                             "dispatch before BeginRenderTarget or after EndRenderTarget");
        }

        material.Flush();

        if (m_FrameSkipped || empty) return false;

        EndRendering();

        m_StorageUses.clear();
        material.CollectStorageUses(m_StorageUses);
        if (arguments != nullptr)
            m_StorageUses.push_back({ .State = arguments, .Write = false });

        const ComputeHazards hazards = FindComputeHazards(m_StorageUses);
        if (hazards.Any())
            CmdComputeBarrier(m_CurrentCommandBuffer, hazards);

        if (RecordComputeUses(m_StorageUses, hazards.Any(), m_FrameData.GetFrameNumber()))
            m_ComputeWritesPending = true;

        return true;
    }

    void VulkanRenderer::DispatchAndWait(Material& material, const DispatchSize& groups,
                                         const std::span<const std::byte> pushConstants, VulkanUploader& uploader)
    {
        auto& vulkanMaterial = static_cast<VulkanMaterial&>(material);
        ValidateDispatch(vulkanMaterial, pushConstants);

        vulkanMaterial.Flush();

        if (groups.X == 0 || groups.Y == 0 || groups.Z == 0) return;

        uploader.SubmitAndWait([&](const VkCommandBuffer commandBuffer)
        {
            CmdMemoryBarrier(commandBuffer, {
                .sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2,
                .srcStageMask  = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                .srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT,
                .dstStageMask  = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                .dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT
                               | VK_ACCESS_2_SHADER_SAMPLED_READ_BIT
            });

            RecordDispatch(commandBuffer, vulkanMaterial, groups, pushConstants);

            CmdMemoryBarrier(commandBuffer, {
                .sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2,
                .srcStageMask  = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                .srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
                .dstStageMask  = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                .dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT
            });
        });

        m_StorageUses.clear();
        vulkanMaterial.CollectStorageUses(m_StorageUses);
        for (const StorageUse& use : m_StorageUses)
            *use.State = {};
    }

    void VulkanRenderer::ValidateDispatch(const VulkanMaterial& material,
                                          const std::span<const std::byte> pushConstants)
    {
        const VulkanPipeline& pipeline = material.GetVulkanPipeline();

        if (pipeline.GetKind() != ShaderKind::Compute)
            throw LogicError("Renderer::Dispatch: the material uses a graphics pipeline, draw it with Renderer::Submit");

        if (pushConstants.size() != pipeline.GetPushConstantSize())
        {
            throw LogicError("Renderer::Dispatch: got {} bytes of push constant data, but the shader expects {}",
                             pushConstants.size(), pipeline.GetPushConstantSize());
        }
    }

    void VulkanRenderer::ValidateDraw(const VulkanMaterial& material, const std::span<const std::byte> pushConstants,
                                      const char* function)
    {
        const VulkanPipeline& pipeline = material.GetVulkanPipeline();

        if (pipeline.GetKind() != ShaderKind::Graphics)
            throw LogicError("{}: the material uses a compute pipeline, run it with Renderer::Dispatch", function);

        if (pushConstants.size() != pipeline.GetPushConstantSize())
        {
            throw LogicError("{}: got {} bytes of push constant data, but the shader expects {}",
                             function, pushConstants.size(), pipeline.GetPushConstantSize());
        }
    }

    void VulkanRenderer::BindForDispatch(const VkCommandBuffer commandBuffer, const VulkanMaterial& material,
                                         const std::span<const std::byte> pushConstants) const
    {
        const VulkanPipeline& pipeline = material.GetVulkanPipeline();
        const VkPipelineLayout pipelineLayout = pipeline.GetLayoutHandle();
        const VkDescriptorSet frameSet = m_FrameData.GetSet(m_CurrentFrame);
        const u32 dynamicOffset = m_FrameData.GetDynamicOffset();

        vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline.GetHandle());

        vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE,
                                pipelineLayout, 0, 1, &frameSet, 1, &dynamicOffset);

        if (const VkDescriptorSet materialSet = material.GetDescriptorSet(m_CurrentFrame); materialSet != nullptr)
        {
            vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE,
                                    pipelineLayout, 1, 1, &materialSet, 0, nullptr);
        }

        if (!pushConstants.empty())
        {
            vkCmdPushConstants(commandBuffer, pipelineLayout, pipeline.GetPushConstantStages(),
                               0, static_cast<u32>(pushConstants.size()), pushConstants.data());
        }
    }

    void VulkanRenderer::RecordDispatch(const VkCommandBuffer commandBuffer, const VulkanMaterial& material,
                                        const DispatchSize& groups, const std::span<const std::byte> pushConstants) const
    {
        BindForDispatch(commandBuffer, material, pushConstants);
        vkCmdDispatch(commandBuffer, groups.X, groups.Y, groups.Z);
    }

    VulkanRenderer::FrameResult VulkanRenderer::EndFrame()
    {
        if (m_FrameSkipped)
            return FrameResult::Ok;

        if (m_ActivePass == Pass::Target)
            throw LogicError("Renderer::EndFrame: EndRenderTarget was not called");

        EndRendering();
        EnsureSwapchainCleared();

        CmdImageBarrier(m_CurrentCommandBuffer, m_Swapchain->GetImages()[m_CurrentImageIndex],
                        VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                        VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                        VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE);

        VK_CHECK(vkEndCommandBuffer(m_CurrentCommandBuffer));

        const VkSemaphoreSubmitInfo waitInfo{
            .sType     = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
            .semaphore = m_SyncObjects.GetImageAvailable(m_CurrentFrame),
            .stageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT
        };

        const VkCommandBufferSubmitInfo commandBufferInfo{
            .sType         = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO,
            .commandBuffer = m_CurrentCommandBuffer
        };

        const VkSemaphoreSubmitInfo signalInfo{
            .sType     = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
            .semaphore = m_SyncObjects.GetRenderFinished(m_CurrentImageIndex),
            .stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT
        };

        const VkSubmitInfo2 submitInfo{
            .sType                    = VK_STRUCTURE_TYPE_SUBMIT_INFO_2,
            .waitSemaphoreInfoCount   = 1,
            .pWaitSemaphoreInfos      = &waitInfo,
            .commandBufferInfoCount   = 1,
            .pCommandBufferInfos      = &commandBufferInfo,
            .signalSemaphoreInfoCount = 1,
            .pSignalSemaphoreInfos    = &signalInfo
        };

        VK_CHECK(vkQueueSubmit2(m_Device.GetGraphicsQueue(), 1, &submitInfo,
                                m_SyncObjects.GetInFlightFence(m_CurrentFrame)));

        const VkSwapchainKHR swapchains[] = { m_Swapchain->GetHandle() };
        const VkPresentInfoKHR presentInfo{
            .sType              = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
            .waitSemaphoreCount = 1,
            .pWaitSemaphores    = &signalInfo.semaphore,
            .swapchainCount     = 1,
            .pSwapchains        = swapchains,
            .pImageIndices      = &m_CurrentImageIndex,
        };

        const VkResult presentResult = vkQueuePresentKHR(m_Device.GetPresentQueue(), &presentInfo);
        m_CurrentFrame = (m_CurrentFrame + 1) % m_FramesInFlight;

        if (presentResult == VK_ERROR_OUT_OF_DATE_KHR || presentResult == VK_SUBOPTIMAL_KHR)
            return FrameResult::NeedsRecreation;
        if (presentResult != VK_SUCCESS)
            throw VulkanException(presentResult, "vkQueuePresentKHR", __FILE__, __LINE__);

        return FrameResult::Ok;
    }

    void VulkanRenderer::BeginRenderTarget(const RenderTarget& renderTarget, const RenderTargetLoad load)
    {
        if (m_FrameSkipped) return;

        if (m_ActivePass == Pass::Target)
            throw LogicError("Renderer::BeginRenderTarget: render targets cannot be nested, call EndRenderTarget first");

        const auto& target = static_cast<const VulkanRenderTarget&>(renderTarget);
        const bool keep = load == RenderTargetLoad::Keep;
        const VkAttachmentLoadOp loadOp = keep ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_CLEAR;

        EndRendering();

        target.CmdTransitionForRendering(m_CurrentCommandBuffer, keep);

        const std::vector<VkRenderingAttachmentInfo> colorAttachments = target.GetColorAttachmentInfos(loadOp);
        BeginRendering(target.GetExtent(), colorAttachments, target.GetDepthView(),
                       loadOp, VK_ATTACHMENT_STORE_OP_STORE);

        m_ActivePass = Pass::Target;
        m_ActiveTarget = &target;
        m_ActiveColorFormats = target.GetColorFormats();
        m_ActiveDepthFormat = target.GetDepthFormat();
    }

    void VulkanRenderer::EndRenderTarget()
    {
        if (m_FrameSkipped) return;

        if (m_ActivePass != Pass::Target)
            throw LogicError("Renderer::EndRenderTarget: no render target is active");

        EndRendering();

        m_ActiveTarget->CmdTransitionAfterRendering(m_CurrentCommandBuffer);
        m_ActiveTarget = nullptr;
    }

    void VulkanRenderer::BeginImGuiRendering()
    {
        if (m_FrameSkipped) return;

        if (m_ActivePass == Pass::Target)
            throw LogicError("Renderer: EndRenderTarget must be called before ImGui is rendered");

        EndRendering();

        EnsureSwapchainCleared();
        BarrierSwapchainWrites();

        const VkRenderingAttachmentInfo attachment = MakeColorAttachment(
            m_Swapchain->GetImGuiImageViews()[m_CurrentImageIndex], VK_ATTACHMENT_LOAD_OP_LOAD, SwapchainClearColor);
        BeginRendering(m_Swapchain->GetExtent(), std::span(&attachment, 1));

        m_ActivePass = Pass::ImGui;
        m_ActiveColorFormats = { m_Swapchain->GetImGuiImageFormat() };
        m_ActiveDepthFormat = VK_FORMAT_UNDEFINED;
    }

    void VulkanRenderer::EndImGuiRendering()
    {
        if (!m_FrameSkipped)
            EndRendering();
    }

    void VulkanRenderer::SetSwapchainViewport(const std::optional<ViewportRect>& rect)
    {
        m_SwapchainViewport = rect;

        if (!m_FrameSkipped && m_ActivePass == Pass::Swapchain)
            ApplySwapchainViewport();
    }

    void VulkanRenderer::SetTargetViewport(const ViewportRect& rect)
    {
        if (m_FrameSkipped) return;

        if (m_ActivePass != Pass::Target)
            throw LogicError("Renderer::SetTargetViewport: call it between BeginRenderTarget and EndRenderTarget");

        const VkExtent2D extent = m_ActiveTarget->GetExtent();
        const i32 x = std::clamp(rect.X, 0, static_cast<i32>(extent.width));
        const i32 y = std::clamp(rect.Y, 0, static_cast<i32>(extent.height));
        const u32 width = std::min(rect.Width, extent.width - static_cast<u32>(x));
        const u32 height = std::min(rect.Height, extent.height - static_cast<u32>(y));
        if (width == 0 || height == 0)
            throw LogicError("Renderer::SetTargetViewport: the rectangle lies outside the render target");

        const VkViewport viewport{
            .x        = static_cast<f32>(x),
            .y        = static_cast<f32>(y),
            .width    = static_cast<f32>(width),
            .height   = static_cast<f32>(height),
            .minDepth = 0.0f,
            .maxDepth = 1.0f
        };
        vkCmdSetViewport(m_CurrentCommandBuffer, 0, 1, &viewport);

        const VkRect2D scissor{ .offset = { x, y }, .extent = { width, height } };
        vkCmdSetScissor(m_CurrentCommandBuffer, 0, 1, &scissor);
    }

    void VulkanRenderer::BindForDraw(const VulkanMaterial& material, const std::span<const std::byte> pushConstants,
                                     const VkBuffer vertexBuffer, const VkBuffer indexBuffer)
    {
        const VulkanPipeline& pipeline = material.GetVulkanPipeline();
        const VkFormat depthFormat = pipeline.GetDepthFormat();
        const bool wantsDepth = depthFormat != VK_FORMAT_UNDEFINED;

        if (m_ActivePass == Pass::None)
            BeginSwapchainPass(wantsDepth);
        else if (m_ActivePass == Pass::Swapchain && depthFormat != m_ActiveDepthFormat)
        {
            EndRendering();
            BeginSwapchainPass(wantsDepth);
        }

        if (pipeline.GetColorFormats() != m_ActiveColorFormats || depthFormat != m_ActiveDepthFormat)
        {
            throw LogicError("Renderer::Submit: the pipeline renders into [{}] / {} (color / depth), but the active pass "
                             "has [{}] / {}; set PipelineSpec::ColorAttachments and DepthFormat to match the render target",
                             FormatList(pipeline.GetColorFormats()), VkFormatToString(depthFormat),
                             FormatList(m_ActiveColorFormats), VkFormatToString(m_ActiveDepthFormat));
        }

        const VkPipelineLayout pipelineLayout = pipeline.GetLayoutHandle();
        const VkDescriptorSet frameSet = m_FrameData.GetSet(m_CurrentFrame);
        const u32 dynamicOffset = m_FrameData.GetDynamicOffset();

        vkCmdBindPipeline(m_CurrentCommandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline.GetHandle());

        vkCmdBindDescriptorSets(m_CurrentCommandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                pipelineLayout, 0, 1, &frameSet, 1, &dynamicOffset);

        if (const VkDescriptorSet materialSet = material.GetDescriptorSet(m_CurrentFrame);
            materialSet != nullptr)
        {
            vkCmdBindDescriptorSets(m_CurrentCommandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                    pipelineLayout, 1, 1, &materialSet, 0, nullptr);
        }

        if (!pushConstants.empty())
        {
            vkCmdPushConstants(m_CurrentCommandBuffer, pipelineLayout, pipeline.GetPushConstantStages(),
                               0, static_cast<u32>(pushConstants.size()), pushConstants.data());
        }

        const VkBuffer vertexBuffers[] = { vertexBuffer };
        constexpr VkDeviceSize offsets[] = { 0 };
        vkCmdBindVertexBuffers(m_CurrentCommandBuffer, 0, 1, vertexBuffers, offsets);

        if (indexBuffer != nullptr)
            vkCmdBindIndexBuffer(m_CurrentCommandBuffer, indexBuffer, 0, VK_INDEX_TYPE_UINT32);
    }

    void VulkanRenderer::BeginSwapchainPass(const bool withDepth)
    {
        const bool resuming = m_SwapchainCleared;
        if (resuming)
            BarrierSwapchainWrites();

        const VkRenderingAttachmentInfo attachment = MakeColorAttachment(
            m_Swapchain->GetImageViews()[m_CurrentImageIndex],
            resuming ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_CLEAR, SwapchainClearColor);

        VkImageView depthView = nullptr;
        VkAttachmentLoadOp depthLoadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;

        if (withDepth)
        {
            PrepareSwapchainDepth();
            depthView = m_Swapchain->GetDepthView();
            depthLoadOp = m_SwapchainDepthCleared ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_CLEAR;
            m_SwapchainDepthCleared = true;
        }

        BeginRendering(m_Swapchain->GetExtent(), std::span(&attachment, 1), depthView,
                       depthLoadOp, VK_ATTACHMENT_STORE_OP_STORE);

        ApplySwapchainViewport();

        m_SwapchainCleared = true;
        m_ActivePass = Pass::Swapchain;
        m_ActiveColorFormats = { m_Swapchain->GetImageFormat() };
        m_ActiveDepthFormat = withDepth ? VulkanSwapchain::DepthFormat : VK_FORMAT_UNDEFINED;
    }

    void VulkanRenderer::EnsureSwapchainCleared()
    {
        if (m_SwapchainCleared) return;

        BeginSwapchainPass(false);
        EndRendering();
    }

    void VulkanRenderer::BarrierSwapchainWrites() const
    {
        CmdImageBarrier(m_CurrentCommandBuffer, m_Swapchain->GetImages()[m_CurrentImageIndex],
                        VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                        VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                        VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                        VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    }

    void VulkanRenderer::PrepareSwapchainDepth() const
    {
        const VkImageLayout oldLayout = m_SwapchainDepthCleared ? VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL
                                                                : VK_IMAGE_LAYOUT_UNDEFINED;

        CmdImageBarrier(m_CurrentCommandBuffer, m_Swapchain->GetDepthImage(),
                        oldLayout, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                        DepthStages, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                        DepthStages, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT
                                   | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                        VK_IMAGE_ASPECT_DEPTH_BIT);
    }

    void VulkanRenderer::ApplySwapchainViewport() const
    {
        const VkExtent2D extent = m_Swapchain->GetExtent();

        VkRect2D area{ .offset = { 0, 0 }, .extent = extent };

        if (m_SwapchainViewport)
        {
            const ViewportRect& rect = *m_SwapchainViewport;

            const i32 x = std::clamp(rect.X, 0, static_cast<i32>(extent.width));
            const i32 y = std::clamp(rect.Y, 0, static_cast<i32>(extent.height));
            const u32 width = std::min(rect.Width, extent.width - static_cast<u32>(x));
            const u32 height = std::min(rect.Height, extent.height - static_cast<u32>(y));

            if (width > 0 && height > 0)
                area = { .offset = { x, y }, .extent = { width, height } };
        }

        const VkViewport viewport{
            .x        = static_cast<f32>(area.offset.x),
            .y        = static_cast<f32>(area.offset.y),
            .width    = static_cast<f32>(area.extent.width),
            .height   = static_cast<f32>(area.extent.height),
            .minDepth = 0.0f,
            .maxDepth = 1.0f
        };
        vkCmdSetViewport(m_CurrentCommandBuffer, 0, 1, &viewport);
        vkCmdSetScissor(m_CurrentCommandBuffer, 0, 1, &area);
    }

    void VulkanRenderer::BeginRendering(const VkExtent2D extent,
                                        const std::span<const VkRenderingAttachmentInfo> colorAttachments,
                                        const VkImageView depthView, const VkAttachmentLoadOp depthLoadOp,
                                        const VkAttachmentStoreOp depthStoreOp)
    {
        FlushComputeWrites();

        const VkRenderingAttachmentInfo depthAttachment{
            .sType       = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
            .imageView   = depthView,
            .imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
            .loadOp      = depthLoadOp,
            .storeOp     = depthStoreOp,
            .clearValue  = { .depthStencil = { .depth = 1.0f, .stencil = 0 } }
        };

        const VkRenderingInfo renderingInfo{
            .sType                = VK_STRUCTURE_TYPE_RENDERING_INFO,
            .renderArea           = { .offset = { 0, 0 }, .extent = extent },
            .layerCount           = 1,
            .colorAttachmentCount = static_cast<u32>(colorAttachments.size()),
            .pColorAttachments    = colorAttachments.data(),
            .pDepthAttachment     = depthView != nullptr ? &depthAttachment : nullptr
        };

        vkCmdBeginRendering(m_CurrentCommandBuffer, &renderingInfo);

        const VkViewport viewport{
            .x        = 0.0f,
            .y        = 0.0f,
            .width    = static_cast<f32>(extent.width),
            .height   = static_cast<f32>(extent.height),
            .minDepth = 0.0f,
            .maxDepth = 1.0f,
        };
        vkCmdSetViewport(m_CurrentCommandBuffer, 0, 1, &viewport);

        const VkRect2D scissor{ .offset = { 0, 0 }, .extent = extent };
        vkCmdSetScissor(m_CurrentCommandBuffer, 0, 1, &scissor);
    }

    void VulkanRenderer::EndRendering()
    {
        if (m_ActivePass == Pass::None) return;

        vkCmdEndRendering(m_CurrentCommandBuffer);

        m_ActivePass = Pass::None;
        m_ActiveColorFormats.clear();
        m_ActiveDepthFormat = VK_FORMAT_UNDEFINED;
    }

    void VulkanRenderer::FlushComputeWrites()
    {
        if (!m_ComputeWritesPending) return;

        CmdMemoryBarrier(m_CurrentCommandBuffer, {
            .sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2,
            .srcStageMask  = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
            .srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
            .dstStageMask  = GraphicsReadStages,
            .dstAccessMask = GraphicsReadAccess
        });

        m_ComputeWritesPending = false;
    }
}
