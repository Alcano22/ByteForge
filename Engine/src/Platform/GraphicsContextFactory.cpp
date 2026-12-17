#include "Engine/Renderer/GraphicsContext.h"

#include "Platform/Vulkan/VulkanContext.h"

namespace ByteForge
{
    Scope<GraphicsContext> GraphicsContext::Create(SDL_Window* windowHandle)
    {
        return MakeScope<VulkanContext>(windowHandle);
    }
}
