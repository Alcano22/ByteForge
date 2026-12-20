#include "Engine/Core/Application.h"
#include "Engine/Core/Log.h"
#include "Engine/Core/JobSystem.h"
#include "Engine/Assets/AssetRegistry.h"
#include "Engine/Event/ApplicationEvent.h"
#include "Engine/Input/Input.h"
#include "Engine/Renderer/Renderer.h"
#include "Engine/Assets/AssetManager.h"
#include "Engine/Audio/AudioEngine.h"
#include "Engine/Scripting/ScriptEngine.h"
#include "Platform/SDL/SdlGamepads.h"

#include <SDL3/SDL_events.h>
#include <imgui.h>

#include <algorithm>
#include <chrono>

namespace ByteForge
{
    namespace
    {
        constexpr f64 MaxTimestep = 0.1;

        f64 GetTime()
        {
            return std::chrono::duration<f64>(std::chrono::steady_clock::now().time_since_epoch()).count();
        }

        constexpr u32 MinimizedWaitMs = 100;

        bool IsPointerInput(const SDL_Event& event)
        {
            return event.type == SDL_EVENT_MOUSE_MOTION || event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
                   event.type == SDL_EVENT_MOUSE_WHEEL;
        }
    }

    Application* Application::s_Instance = nullptr;

    Application::Application(const WindowProps& props)
        : m_AssetRegistry(MakeScope<AssetRegistry>()),
          m_Window(MakeScope<Window>(props)),
          m_ScriptEngine(MakeScope<ScriptEngine>()),
          m_AudioEngine(MakeScope<AudioEngine>()),
          m_Gamepads(MakeScope<SdlGamepads>())
    {
        s_Instance = this;

        m_Jobs = MakeScope<JobSystem>();

        Input::SetGamepadBackend(m_Gamepads.get());

        m_Window->SetEventCallback([this](Event& e) { OnApplicationEvent(e); });

        CORE_DEBUG("Application initialized");
    }

    Application::~Application()
    {
        Input::SetGamepadBackend(nullptr);

        Renderer::WaitIdle();

        AssetManager::Clear();

        if (m_ImGuiLayer)
            m_ImGuiLayer->OnDetach();

        m_Jobs.reset();

        s_Instance = nullptr;
    }

    void Application::Run()
    {
        m_LastFrameTime = GetTime();

        const SdlGamepads::EventCallbackFn onEvent = [this](Event& e) { OnApplicationEvent(e); };

        while (m_IsRunning)
        {
            m_Window->PollEvents([this, &onEvent](const SDL_Event& event)
            {
                const bool locked = m_Window->GetCursorMode() == CursorMode::Locked;
                if (m_ImGuiLayer && !(locked && IsPointerInput(event)))
                    m_ImGuiLayer->ProcessEvent(event);

                m_Gamepads->ProcessEvent(event, onEvent);
            });
            m_Gamepads->Flush(onEvent);

            if (m_Window->IsMinimized())
            {
                m_Window->WaitEvents(MinimizedWaitMs);
                m_LastFrameTime = GetTime();
                continue;
            }

            AssetManager::Update();

            const f64 time = GetTime();
            const Timestep ts = static_cast<f32>(std::min(time - m_LastFrameTime, MaxTimestep));
            m_LastFrameTime = time;

            if (m_ImGuiLayer)
            {
                const ImGuiIO& io = ImGui::GetIO();
                const bool imguiWantsKeys = io.WantCaptureKeyboard && !Input::ViewportCapturesKeyboard();
                Input::SetKeyboardBlocked(imguiWantsKeys);
                Input::SetMouseBlocked(io.WantCaptureMouse && !Input::ViewportCapturesMouse());
                Input::SetGamepadBlocked(imguiWantsKeys);
            }

            Renderer::BeginFrame();

            for (const auto& layer : m_LayerStack)
                layer->OnUpdate(ts);

            if (m_ImGuiLayer)
            {
                m_ImGuiLayer->Begin();
                for (auto& layer : m_LayerStack)
                    layer->OnImGuiRender();
                m_ImGuiLayer->End();
            }

            Renderer::EndFrame();

            if (m_ImGuiLayer)
                m_ImGuiLayer->RenderPlatformWindows();

            Input::EndFrame();
        }
    }

    void Application::PushLayer(Scope<Layer> layer) { m_LayerStack.PushLayer(std::move(layer)); }
    void Application::PushOverlay(Scope<Layer> overlay) { m_LayerStack.PushOverlay(std::move(overlay)); }

    void Application::EnableImGui(const ImGuiOptions& options)
    {
        m_ImGuiLayer = MakeScope<ImGuiLayer>(options);
        m_ImGuiLayer->OnAttach();
    }

    void Application::OnApplicationEvent(Event& event)
    {
        Input::OnEvent(event);

        EventDispatcher dispatcher(event);

        dispatcher.Dispatch<WindowCloseEvent>([this](WindowCloseEvent& e)
        {
            for (auto it = m_LayerStack.rbegin(); it != m_LayerStack.rend(); ++it)
                (*it)->OnEvent(e);

            if (!e.Handled)
                m_IsRunning = false;

            return true;
        });

        if (m_ImGuiLayer && IsCapturedByImGui(event)) return;

        for (auto it = m_LayerStack.rbegin(); it != m_LayerStack.rend(); ++it)
        {
            if (event.Handled) break;

            (*it)->OnEvent(event);
        }
    }

    bool Application::IsCapturedByImGui(const Event& event)
    {
        const ImGuiIO& io = ImGui::GetIO();

        switch (event.GetEventType())
        {
            case EventType::KeyPressed:
            case EventType::KeyTyped:
                return io.WantCaptureKeyboard;

            case EventType::MouseButtonPressed:
            case EventType::MouseMoved:
            case EventType::MouseScrolled:
                return io.WantCaptureMouse;

            default:
                return false;
        }
    }

    ImGuiContext* Application::GetImGuiContext() const
    {
        return m_ImGuiLayer ? ImGui::GetCurrentContext() : nullptr;
    }
}
