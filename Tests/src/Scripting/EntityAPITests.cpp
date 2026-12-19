#include "Scripting/ScriptTestHelpers.h"

#include <Engine/Scene/Entity.h>
#include <Engine/Scene/Scene.h>

#include <catch2/catch_test_macros.hpp>

using namespace ByteForge;
using namespace ByteForge::Tests;

TEST_CASE("Scripts can switch entities on and off", "[scripting][active]")
{
    Scene scene;
    const Entity parent = scene.CreateEntity("Parent");
    const Entity child = scene.CreateEntity("Child");
    child.SetParent(parent);

    const ScriptCallContext context{ &scene };
    const EntityRef parentRef{ parent.GetUUID() };
    const EntityRef childRef{ child.GetUUID() };

    CallScript(context, "Entity.SetActive", { parentRef, false });

    CHECK_FALSE(CallScriptAs<bool>(context, "Entity.IsActiveSelf", { parentRef }));
    CHECK(CallScriptAs<bool>(context, "Entity.IsActiveSelf", { childRef }));
    CHECK_FALSE(CallScriptAs<bool>(context, "Entity.IsActiveInHierarchy", { childRef }));

    CallScript(context, "Entity.SetActive", { parentRef, true });
    CHECK(CallScriptAs<bool>(context, "Entity.IsActiveInHierarchy", { childRef }));
}
