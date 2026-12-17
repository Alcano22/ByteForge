#include "Platform/Vulkan/VulkanContext.h"
#include "Platform/Vulkan/VulkanInstance.h"
#include "Platform/Vulkan/VulkanDevice.h"
#include "Platform/Vulkan/VulkanAllocator.h"
#include "Platform/Vulkan/VulkanUploader.h"
#include "Platform/Vulkan/VulkanDescriptorAllocator.h"
#include "Platform/Vulkan/VulkanSwapchain.h"
#include "Platform/Vulkan/VulkanCommandPool.h"
#include "Platform/Vulkan/VulkanSyncObjects.h"
#include "Platform/Vulkan/VulkanFrameData.h"
#include "Platform/Vulkan/VulkanRenderer.h"
#include "Platform/Vulkan/VulkanDeletionQueue.h"
#include "Platform/Vulkan/VulkanSamplerCache.h"
#include "Platform/Vulkan/VulkanHelpers.h"
#include "Engine/Core/Log.h"
#include "Engine/Core/Error.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>

#include <utility>

namespace ByteForge
{
    VulkanContext* VulkanContext::s_Instance = nullptr;

    VulkanContext::VulkanContext(SDL_Window* windowHandle, const bool vsync)
        : m_WindowHandle(windowHandle), m_VSync(vsync) {}

    VulkanContext::~VulkanContext()
    {
        if (m_Device)
            m_Device->WaitIdle();

        if (m_DeletionQueue)
            m_DeletionQueue->Flush();

        s_Instance = nullptr;
        SetActive(nullptr);

        m_Renderer.reset();
        m_FrameData.reset();
        m_SyncObjects.reset();
        m_CommandPool.reset();
        m_Swapchain.reset();
        m_DescriptorAllocator.reset();
        m_Uploader.reset();
        m_Allocator.reset();
        m_SamplerCache.reset();
        m_Device.reset();

        if (m_Surface != nullptr && m_Instance)
            vkDestroySurfaceKHR(m_Instance->GetHandle(), m_Surface, nullptr);

        m_Instance.reset();
    }

    void VulkanContext::Init()
    {
        s_Instance = this;
        SetActive(this);

        m_DeletionQueue = MakeScope<VulkanDeletionQueue>(MaxFramesInFlight);

        CORE_DEBUG("Initializing Vulkan context");

        m_Instance = MakeScope<VulkanInstance>();
        CreateSurface();
        m_Device = MakeScope<VulkanDevice>(m_Instance->GetHandle(), m_Surface);
        m_SamplerCache = MakeScope<VulkanSamplerCache>(*m_Device);
        m_Allocator = MakeScope<VulkanAllocator>(m_Instance->GetHandle(), *m_Device);
        m_Uploader = MakeScope<VulkanUploader>(*m_Device, *m_Allocator);
        m_DescriptorAllocator = MakeScope<VulkanDescriptorAllocator>(*m_Device);
        m_Swapchain = MakeScope<VulkanSwapchain>(*m_Device, *m_Allocator, m_Surface, m_WindowHandle, m_VSync);
        m_CommandPool = MakeScope<VulkanCommandPool>(*m_Device, MaxFramesInFlight);
        m_SyncObjects = MakeScope<VulkanSyncObjects>(*m_Device, MaxFramesInFlight,
                                                     static_cast<u32>(m_Swapchain->GetImages().size()));

        m_FrameData = MakeScope<VulkanFrameData>(*m_Device);

        m_Renderer = MakeScope<VulkanRenderer>(*m_Device, *m_Swapchain, *m_CommandPool,
                                               *m_SyncObjects, *m_FrameData, MaxFramesInFlight);
    }

    void VulkanContext::BeginFrame()
    {
        m_InFrame = true;

        if (m_FramebufferResized)
        {
            m_FramebufferResized = false;

            if (!SwapchainMatchesWindow())
                RecreateSwapchain();
        }

        if (m_Renderer->BeginFrame() == VulkanRenderer::FrameResult::NeedsRecreation && RecreateSwapchain())
            m_Renderer->BeginFrame();

        m_FrameData->BeginFrame();
        m_DeletionQueue->Collect();
    }

    void VulkanContext::EndFrame()
    {
        m_InFrame = false;

        const bool willSubmit = !m_Renderer->IsFrameSkipped();
        const auto result = m_Renderer->EndFrame();

        if (willSubmit)
            m_DeletionQueue->OnFrameSubmitted();

        if (result == VulkanRenderer::FrameResult::NeedsRecreation)
            RecreateSwapchain();
    }

    void VulkanContext::SetViewport(const std::optional<ViewportRect>& rect)
    {
        m_Renderer->SetSwapchainViewport(rect);
    }

    void VulkanContext::SetTargetViewport(const ViewportRect& rect)
    {
        m_Renderer->SetTargetViewport(rect);
    }

    void VulkanContext::CreateSurface()
    {
        if (!SDL_Vulkan_CreateSurface(m_WindowHandle, m_Instance->GetHandle(), nullptr, &m_Surface))
            throw Error("Failed to create the Vulkan surface: {}", SDL_GetError());

        CORE_DEBUG("Vulkan surface created");
    }

    bool VulkanContext::RecreateSwapchain()
    {
        i32 width = 0, height = 0;
        SDL_GetWindowSizeInPixels(m_WindowHandle, &width, &height);

        if (width == 0 || height == 0)
        {
            m_FramebufferResized = true;
            return false;
        }

        m_Device->WaitIdle();

        m_Swapchain = MakeScope<VulkanSwapchain>(*m_Device, *m_Allocator, m_Surface,
                                                 m_WindowHandle, m_VSync, m_Swapchain->GetHandle());

        m_SyncObjects->RecreateRenderFinished(static_cast<u32>(m_Swapchain->GetImages().size()));
        m_Renderer->UpdateSwapchain(*m_Swapchain);

        m_FramebufferResized = false;

        CORE_TRACE("Swapchain recreated ({}x{})", m_Swapchain->GetExtent().width, m_Swapchain->GetExtent().height);
        return true;
    }

    bool VulkanContext::SwapchainMatchesWindow() const
    {
        i32 width = 0, height = 0;
        SDL_GetWindowSizeInPixels(m_WindowHandle, &width, &height);

        const VkExtent2D extent = m_Swapchain->GetExtent();
        return static_cast<u32>(width) == extent.width && static_cast<u32>(height) == extent.height;
    }

    u32 VulkanContext::GetCurrentFrameIndex() const { return m_Renderer->GetCurrentFrameIndex(); }
}
