#include <Engine/Core/GameWindow.h>
#include <Engine/Event/MouseEvent.h>
#include <Engine/Input/Input.h>

#include <catch2/catch_test_macros.hpp>

#include <glm/glm.hpp>

using namespace ByteForge;

TEST_CASE("Window requests are handed out once", "[core][window]")
{
    GameWindow::Reset();
    CHECK_FALSE(GameWindow::TakeFullscreenRequest().has_value());
    CHECK_FALSE(GameWindow::TakeQuitRequest());

    GameWindow::SetFullscreen(true);
    GameWindow::RequestQuit();

    CHECK(GameWindow::IsFullscreen());
    CHECK(GameWindow::TakeFullscreenRequest() == true);
    CHECK_FALSE(GameWindow::TakeFullscreenRequest().has_value());
    CHECK(GameWindow::TakeQuitRequest());
    CHECK_FALSE(GameWindow::TakeQuitRequest());

    GameWindow::Reset();
    CHECK_FALSE(GameWindow::IsFullscreen());
}

TEST_CASE("A locked cursor moves without changing its position", "[core][window][input]")
{
    const auto move = [](const MouseMovedEvent& event) { Input::OnEvent(event); };

    move(MouseMovedEvent(100.0f, 100.0f));
    Input::EndFrame();

    move(MouseMovedEvent(100.0f, 100.0f, 5.0f, -3.0f));
    move(MouseMovedEvent(100.0f, 100.0f, 2.0f, 1.0f));
    CHECK(Input::GetMouseDelta() == glm::vec2(7.0f, -2.0f));
    CHECK(Input::GetMousePosition() == glm::vec2(100.0f, 100.0f));
    Input::EndFrame();

    move(MouseMovedEvent(400.0f, 300.0f));
    CHECK(Input::GetMouseDelta() == glm::vec2(0.0f));
    CHECK(Input::GetMousePosition() == glm::vec2(400.0f, 300.0f));
    Input::EndFrame();
}
