#include "Scripting/ScriptTestHelpers.h"

#include <Engine/Scene/Components.h>
#include <Engine/Scene/Entity.h>
#include <Engine/Scene/Scene.h>

#include <catch2/catch_test_macros.hpp>

using namespace ByteForge;
using namespace ByteForge::Tests;

TEST_CASE("Scripts set up a mesh renderer", "[scripting][meshes]")
{
    Scene scene;
    const ScriptCallContext context{ .ActiveScene = &scene };
    const Entity entity = scene.CreateEntity("Mesh");
    const EntityRef ref{ entity.GetUUID() };

    CHECK_FALSE(CallScriptAs<bool>(context, "MeshRenderer.Exists", { ref }));
    auto& meshRenderer = entity.AddComponent<MeshRendererComponent>();
    meshRenderer.Mesh = UUID(42);

    CallScript(context, "MeshRenderer.SetShape", { ref, static_cast<i32>(PrimitiveShape::Sphere) });
    CHECK(meshRenderer.Shape == PrimitiveShape::Sphere);
    CHECK_FALSE(meshRenderer.Mesh.IsSet());

    CallScript(context, "MeshRenderer.SetCastShadows", { ref, false });
    CHECK_FALSE(meshRenderer.CastShadows);
    CHECK(meshRenderer.ReceiveShadows);

    const AssetRef none{ AssetType::Material, UUID(0) };
    CHECK_NOTHROW(CallScript(context, "MeshRenderer.SetMaterial", { ref, 0, none }));
    CHECK_THROWS_AS(CallScript(context, "MeshRenderer.SetMaterial", { ref, -1, none }), ScriptError);
    CHECK_THROWS_AS(CallScript(context, "MeshRenderer.SetMesh", { ref, AssetRef{ AssetType::Mesh, UUID(999) } }),
                    ScriptError);
}
