#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Renderer/RenderTarget.h"
#include "Engine/Renderer/Texture2D.h"

#include <imgui.h>

struct SDL_Window;
union SDL_Event;

namespace ByteForge
{
    struct ImGuiOptions
    {
        bool DetachableWindows = false;
    };

    class ImGuiRenderer
    {
    public:
        virtual ~ImGuiRenderer() = default;

        virtual void Init(SDL_Window* windowHandle, const ImGuiOptions& options) = 0;
        virtual void Shutdown() = 0;

        virtual void ProcessEvent(const SDL_Event& event) = 0;

        virtual void NewFrame() = 0;
        virtual void RenderDrawData() = 0;

        [[nodiscard]] virtual ImTextureID GetTextureId(const Ref<Texture2D>& texture) = 0;
        [[nodiscard]] virtual ImTextureID GetTextureId(const Ref<RenderTarget>& target) = 0;

        [[nodiscard]] static ImGuiRenderer& Get();

        static Scope<ImGuiRenderer> Create();

    private:
        friend class ImGuiLayer;

        static ImGuiRenderer* s_Active;
    };
}
