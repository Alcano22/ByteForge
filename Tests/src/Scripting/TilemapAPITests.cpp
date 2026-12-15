#include "Scripting/ScriptTestHelpers.h"
#include "TestUtilities.h"

#include <Engine/Assets/AssetManager.h>
#include <Engine/Assets/AssetRegistry.h>
#include <Engine/Assets/Tileset.h>
#include <Engine/Scene/Components.h>
#include <Engine/Scene/Entity.h>
#include <Engine/Scene/Scene.h>

#include <catch2/catch_test_macros.hpp>

#include <glm/gtc/constants.hpp>

#include <string_view>
#include <vector>

using namespace ByteForge;
using namespace ByteForge::Tests;

namespace
{
    class TilemapAPIFixture
    {
    public:
        TilemapAPIFixture()
        {
            fs::create_directories(m_Directory / "assets");
            AssetRegistry::Init(m_Directory / "assets");

            const Result<UUID> tileset = AssetManager::Create<TilesetAsset>("Ground.bftileset");
            RequireSuccess(tileset);
            m_Tileset = *tileset;

            TilesetData data;
            AddTile(data, UUID(501));
            AddTile(data, UUID(502));
            AssetManager::Set<TilesetAsset>(m_Tileset, data);

            m_Entity = m_Scene.CreateEntity("Map");
            m_Entity.AddComponent<TilemapComponent>();
        }

        ~TilemapAPIFixture()
        {
            AssetManager::Clear();
            AssetRegistry::Clear();
        }

        TilemapAPIFixture(const TilemapAPIFixture&) = delete;
        TilemapAPIFixture& operator=(const TilemapAPIFixture&) = delete;

    protected:
        std::optional<ScriptValue> Call(const std::string_view id, const std::vector<ScriptValue>& arguments)
        {
            return CallScript(Context(), id, arguments);
        }

        template<typename T>
        T CallAs(const std::string_view id, const std::vector<ScriptValue>& arguments)
        {
            return CallScriptAs<T>(Context(), id, arguments);
        }

        [[nodiscard]] ScriptCallContext Context() { return ScriptCallContext{ .ActiveScene = &m_Scene }; }
        [[nodiscard]] EntityRef Map() const { return EntityRef{ .Id = m_Entity.GetUUID() }; }
        [[nodiscard]] AssetRef Tileset() const { return AssetRef{ AssetType::Tileset, m_Tileset }; }
        [[nodiscard]] TilemapComponent& Tilemap() const { return m_Entity.GetComponent<TilemapComponent>(); }

        TemporaryDirectory m_Directory;
        Scene m_Scene;
        Entity m_Entity;
        UUID m_Tileset{ 0 };
    };
}

TEST_CASE_METHOD(TilemapAPIFixture, "Scripts set and read tiles", "[scripting][tilemap]")
{
    Call("Tilemap.SetTile", { Map(), -3, 4, Tileset(), 2 });

    CHECK(CallAs<bool>("Tilemap.HasTile", { Map(), -3, 4 }));
    CHECK(CallAs<i32>("Tilemap.GetTile", { Map(), -3, 4 }) == 2);
    CHECK(CallAs<AssetRef>("Tilemap.GetTileset", { Map(), -3, 4 }).Handle == m_Tileset);
    CHECK(CallAs<i32>("Tilemap.GetTile", { Map(), 0, 0 }) == 0);
    CHECK(CallAs<i32>("Tilemap.GetTileCount", { Map() }) == 1);
}

TEST_CASE_METHOD(TilemapAPIFixture, "Unknown tiles and tilesets are script errors", "[scripting][tilemap]")
{
    CHECK_THROWS_AS(Call("Tilemap.SetTile", { Map(), 0, 0, Tileset(), 7 }), ScriptError);
    CHECK_THROWS_AS(Call("Tilemap.SetTile", { Map(), 0, 0, AssetRef{ AssetType::Tileset, UUID(999) }, 1 }), ScriptError);
    CHECK(Tilemap().IsEmpty());
}

TEST_CASE_METHOD(TilemapAPIFixture, "Scripts fill and erase rectangles", "[scripting][tilemap]")
{
    Call("Tilemap.FillRect", { Map(), 3, 2, -1, 0, Tileset(), 1 });
    CHECK(Tilemap().GetTileCount() == 15);

    Call("Tilemap.EraseRect", { Map(), 0, 0, 1, 2 });
    CHECK(Tilemap().GetTileCount() == 9);

    Call("Tilemap.Clear", { Map() });
    CHECK(Tilemap().IsEmpty());
}

TEST_CASE_METHOD(TilemapAPIFixture, "Scripts flood fill connected tiles", "[scripting][tilemap]")
{
    Call("Tilemap.FillRect", { Map(), 0, 0, 4, 0, Tileset(), 1 });

    CHECK(CallAs<bool>("Tilemap.FloodFill", { Map(), 2, 0, Tileset(), 2 }));
    CHECK(Tilemap().GetTile({ 4, 0 }) == TileRef{ m_Tileset, 2 });
    CHECK_FALSE(CallAs<bool>("Tilemap.FloodFill", { Map(), 2, 0, Tileset(), 2 }));
}

TEST_CASE_METHOD(TilemapAPIFixture, "World points map to cells through the entity's transform", "[scripting][tilemap]")
{
    auto& transform = m_Entity.GetComponent<TransformComponent>();
    transform.Position = { 10.0f, 0.0f, 0.0f };
    transform.SetRotation2D(glm::half_pi<f32>());
    transform.Scale = { 2.0f, 2.0f, 1.0f };

    CHECK(CallAs<glm::vec2>("Tilemap.WorldToCell", { Map(), glm::vec2(9.0f, 3.0f) }) == glm::vec2(1.0f, 0.0f));

    const glm::vec2 center = CallAs<glm::vec2>("Tilemap.CellToWorld", { Map(), 1, 0 });
    CHECK(glm::all(glm::lessThan(glm::abs(center - glm::vec2(9.0f, 3.0f)), glm::vec2(1e-4f))));
}

TEST_CASE_METHOD(TilemapAPIFixture, "Scripts list the tiles of a tileset", "[scripting][tilemap]")
{
    CHECK(CallAs<i32>("Tileset.GetTileCount", { Tileset() }) == 2);
    CHECK(CallAs<i32>("Tileset.GetTileId", { Tileset(), 1 }) == 2);
    CHECK_THROWS_AS(Call("Tileset.GetTileId", { Tileset(), 2 }), ScriptError);
}

TEST_CASE_METHOD(TilemapAPIFixture, "Tilemap functions need a tilemap", "[scripting][tilemap]")
{
    const Entity plain = m_Scene.CreateEntity("Plain");
    const EntityRef ref{ .Id = plain.GetUUID() };

    CHECK_FALSE(CallAs<bool>("Tilemap.Exists", { ref }));
    CHECK_THROWS_AS(Call("Tilemap.GetTileCount", { ref }), ScriptError);
}
