#include "Scripting/ScriptTestHelpers.h"

#include <Engine/Scene/Components.h>
#include <Engine/Scene/Entity.h>
#include <Engine/Scene/Scene.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <glm/glm.hpp>

using namespace ByteForge;
using namespace ByteForge::Tests;
using Catch::Matchers::WithinAbs;

TEST_CASE("Scripts switch the main camera", "[scripting][camera]")
{
    Scene scene;
    const ScriptCallContext context{ .ActiveScene = &scene };
    CHECK_FALSE(CallScriptAs<EntityRef>(context, "Camera.GetPrimary", {}).IsSet());

    const Entity first = scene.CreateEntity("First");
    const Entity second = scene.CreateEntity("Second");
    first.AddComponent<CameraComponent>();
    second.AddComponent<CameraComponent>().Primary = false;

    CallScript(context, "Camera.MakePrimary", { EntityRef{ second.GetUUID() } });
    CHECK(CallScriptAs<EntityRef>(context, "Camera.GetPrimary", {}).Id == second.GetUUID());
    CHECK_FALSE(first.GetComponent<CameraComponent>().Primary);
}

TEST_CASE("Camera values stay in their range", "[scripting][camera]")
{
    Scene scene;
    const ScriptCallContext context{ .ActiveScene = &scene };
    const Entity entity = scene.CreateEntity("Camera");
    const EntityRef ref{ entity.GetUUID() };
    const auto& camera = entity.AddComponent<CameraComponent>();

    CallScript(context, "Camera.SetSize", { ref, -5.0f });
    CHECK(camera.OrthographicSize > 0.0f);

    CallScript(context, "Camera.SetFieldOfView", { ref, 500.0f });
    CHECK(camera.FieldOfView < 180.0f);
}

TEST_CASE("Light angles are in degrees and stay in order", "[scripting][lights]")
{
    Scene scene;
    const ScriptCallContext context{ .ActiveScene = &scene };
    const Entity entity = scene.CreateEntity("Light");
    const EntityRef ref{ entity.GetUUID() };

    CHECK_FALSE(CallScriptAs<bool>(context, "Light2D.Exists", { ref }));
    const auto& light = entity.AddComponent<Light2DComponent>();

    CallScript(context, "Light2D.SetOuterAngle", { ref, 20.0f });
    CHECK_THAT(CallScriptAs<f32>(context, "Light2D.GetOuterAngle", { ref }), WithinAbs(20.0, 0.001));
    CHECK(light.InnerAngle <= light.OuterAngle);

    CallScript(context, "Light2D.SetRadius", { ref, 0.25f });
    CHECK(light.InnerRadius <= light.Radius);

    CallScript(context, "Light2D.SetIntensity", { ref, -1.0f });
    CHECK(light.Intensity == 0.0f);
}
