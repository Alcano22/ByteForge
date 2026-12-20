#include "Scripting/ScriptTestHelpers.h"

#include <Engine/Scene/Components.h>
#include <Engine/Scene/Entity.h>
#include <Engine/Scene/Scene.h>
#include <Engine/UI/GameUI.h>

#include <catch2/catch_test_macros.hpp>

#include <glm/glm.hpp>

using namespace ByteForge;
using namespace ByteForge::Tests;

TEST_CASE("Scripts change buttons and images", "[scripting][ui]")
{
    constexpr glm::vec4 red{ 1.0f, 0.0f, 0.0f, 1.0f };

    Scene scene;
    const ScriptCallContext context{ .ActiveScene = &scene };
    const Entity entity = scene.CreateEntity("Button");
    const EntityRef ref{ entity.GetUUID() };

    CHECK_FALSE(CallScriptAs<bool>(context, "Button.Exists", { ref }));
    CHECK_THROWS_AS(CallScript(context, "Button.SetInteractable", { ref, false }), ScriptError);

    const auto& button = entity.AddComponent<ButtonComponent>();
    const auto& image = entity.AddComponent<ImageComponent>();

    CallScript(context, "Button.SetInteractable", { ref, false });
    CallScript(context, "Button.SetHoveredColor", { ref, red });
    CallScript(context, "Image.SetColor", { ref, red });

    CHECK_FALSE(button.Interactable);
    CHECK(button.HoveredColor == red);
    CHECK(button.NormalColor == ButtonComponent{}.NormalColor);
    CHECK(image.Color == red);
    CHECK(CallScriptAs<glm::vec4>(context, "Button.GetHoveredColor", { ref }) == red);
}

TEST_CASE("A button can only be clicked by code while the scene runs", "[scripting][ui]")
{
    Scene scene;
    const ScriptCallContext context{ .ActiveScene = &scene };
    const Entity entity = scene.CreateEntity("Button");
    entity.AddComponent<ButtonComponent>();

    CHECK_THROWS_AS(CallScript(context, "Button.Click", { EntityRef{ entity.GetUUID() } }), ScriptError);
}

TEST_CASE("Scripts can fill a bar with anchors", "[scripting][ui]")
{
    Scene scene;
    const ScriptCallContext context{ .ActiveScene = &scene };
    const Entity fill = scene.CreateEntity("Fill");
    const EntityRef ref{ fill.GetUUID() };

    CHECK_FALSE(CallScriptAs<bool>(context, "RectTransform.Exists", { ref }));
    CHECK_THROWS_AS(CallScript(context, "RectTransform.SetSize", { ref, glm::vec2(0.0f) }), ScriptError);

    const auto& transform = fill.AddComponent<RectTransformComponent>();
    CallScript(context, "RectTransform.SetAnchorMin", { ref, glm::vec2(0.0f) });
    CallScript(context, "RectTransform.SetAnchorMax", { ref, glm::vec2(0.25f, 1.0f) });
    CallScript(context, "RectTransform.SetPosition", { ref, glm::vec2(0.0f) });
    CallScript(context, "RectTransform.SetSize", { ref, glm::vec2(0.0f) });

    CHECK(CallScriptAs<glm::vec2>(context, "RectTransform.GetAnchorMax", { ref }) == glm::vec2(0.25f, 1.0f));

    const GameUI::Rect bar{ .Min = { 0.0f, 0.0f }, .Max = { 200.0f, 20.0f } };
    const GameUI::Rect filled = GameUI::ComputeRect(transform, bar, 1.0f);
    CHECK(filled.Min == glm::vec2(0.0f));
    CHECK(filled.Max == glm::vec2(50.0f, 20.0f));
}
