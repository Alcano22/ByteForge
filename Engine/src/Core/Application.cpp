#include "Engine/Core/Application.h"
#include "Engine/Core/Log.h"
#include "Engine/Core/JobSystem.h"
#include "Engine/Event/ApplicationEvent.h"
#include "Engine/Input/Input.h"
#include "Engine/Renderer/Renderer.h"
#include "Engine/Assets/AssetManager.h"
#include "Engine/Audio/AudioEngine.h"
#include "Engine/Scripting/ScriptEngine.h"
#include "Platform/SDL/SdlGamepads.h"

#include <GLFW/glfw3.h>

#include <imgui.h>

#include <algorithm>

namespace ByteForge
{
    namespace
    {
        constexpr f64 MaxTimestep = 0.1;
    }

    Application* Application::s_Instance = nullptr;

    Application::Application(const WindowProps& props)
        : m_Window(MakeScope<Window>(props)),
          m_ScriptEngine(MakeScope<ScriptEngine>()),
          m_AudioEngine(MakeScope<AudioEngine>()),
          m_Gamepads(MakeScope<SdlGamepads>())
    {
        s_Instance = this;

        JobSystem::Init();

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

        JobSystem::Shutdown();

        s_Instance = nullptr;
    }

    void Application::Run()
    {
        m_LastFrameTime = glfwGetTime();

        while (m_IsRunning && !m_Window->ShouldClose())
        {
            m_Window->PollEvents();
            m_Gamepads->Poll([this](Event& e) { OnApplicationEvent(e); });

            AssetManager::Update();

            const f64 time = glfwGetTime();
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

            if (e.Handled)
                m_Window->CancelClose();
            else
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
