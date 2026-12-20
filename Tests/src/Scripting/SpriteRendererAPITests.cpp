#include "Scripting/ScriptTestHelpers.h"
#include "TestUtilities.h"

#include <Engine/Assets/AssetRegistry.h>
#include <Engine/Scene/Components.h>
#include <Engine/Scene/Entity.h>
#include <Engine/Scene/Scene.h>

#include <catch2/catch_test_macros.hpp>

#include <glm/glm.hpp>

using namespace ByteForge;
using namespace ByteForge::Tests;

namespace
{
    struct SpriteAPIFixture
    {
        TemporaryDirectory Directory;
        Scene World;
        Entity Hero = World.CreateEntity("Hero");

        SpriteAPIFixture()
        {
            fs::create_directories(Directory / "assets");
            AssetRegistry::Init(Directory / "assets");
            Hero.AddComponent<SpriteRendererComponent>();
        }

        ~SpriteAPIFixture() { AssetRegistry::Clear(); }

        SpriteAPIFixture(const SpriteAPIFixture&) = delete;
        SpriteAPIFixture& operator=(const SpriteAPIFixture&) = delete;

        [[nodiscard]] ScriptCallContext Context() { return ScriptCallContext{ &World }; }
        [[nodiscard]] EntityRef HeroRef() const { return EntityRef{ Hero.GetUUID() }; }
    };
}

TEST_CASE_METHOD(SpriteAPIFixture, "Scripts change the color and flip of a sprite renderer", "[scripting][sprites]")
{
    constexpr glm::vec4 red{ 1.0f, 0.0f, 0.0f, 0.5f };

    CallScript(Context(), "SpriteRenderer.SetColor", { HeroRef(), red });
    CallScript(Context(), "SpriteRenderer.SetFlipX", { HeroRef(), true });

    const auto& spriteRenderer = Hero.GetComponent<SpriteRendererComponent>();
    CHECK(spriteRenderer.Color == red);
    CHECK(spriteRenderer.FlipX);
    CHECK_FALSE(spriteRenderer.FlipY);

    CHECK(CallScriptAs<glm::vec4>(Context(), "SpriteRenderer.GetColor", { HeroRef() }) == red);
    CHECK(CallScriptAs<bool>(Context(), "SpriteRenderer.GetFlipX", { HeroRef() }));
}

TEST_CASE_METHOD(SpriteAPIFixture, "Scripts can clear a sprite but not set an unknown one", "[scripting][sprites]")
{
    CHECK_THROWS_AS(CallScript(Context(), "SpriteRenderer.SetSprite",
                               { HeroRef(), AssetRef{ AssetType::Sprite, UUID(999) } }), ScriptError);

    CallScript(Context(), "SpriteRenderer.SetSprite", { HeroRef(), AssetRef{ AssetType::Sprite, UUID(0) } });
    CHECK_FALSE(CallScriptAs<AssetRef>(Context(), "SpriteRenderer.GetSprite", { HeroRef() }).IsSet());
}
