#include <Engine/Renderer/ShadowAtlas.h>

#include <catch2/catch_test_macros.hpp>

#include <vector>

using namespace ByteForge;

namespace
{
    bool Overlap(const ShadowAtlasTile& a, const ShadowAtlasTile& b)
    {
        return a.Offset.x < b.Offset.x + b.Size && b.Offset.x < a.Offset.x + a.Size &&
               a.Offset.y < b.Offset.y + b.Size && b.Offset.y < a.Offset.y + a.Size;
    }
}

TEST_CASE("Shadow atlas tiles stay inside the atlas and never overlap", "[renderer][shadows]")
{
    const std::vector<ShadowAtlasRequest> requests{
        { .Importance = 1.0f,  .Faces = 1, .MaxSize = 512 },
        { .Importance = 0.6f,  .Faces = 6, .MaxSize = 256 },
        { .Importance = 0.2f,  .Faces = 1, .MaxSize = 512 },
        { .Importance = 0.05f, .Faces = 6, .MaxSize = 256 }
    };

    const auto layout = LayoutShadowAtlas(requests, 2048, 128, 48);
    REQUIRE(layout.size() == requests.size());

    CHECK(layout[0].size() == 1);
    CHECK(layout[0][0].Size == 512);
    CHECK(layout[1].size() == 6);
    CHECK(layout[2][0].Size == 128);

    std::vector<ShadowAtlasTile> all;
    for (const auto& tiles : layout)
        all.insert(all.end(), tiles.begin(), tiles.end());

    for (usize i = 0; i < all.size(); ++i)
    {
        CHECK(all[i].Offset.x + all[i].Size <= 2048);
        CHECK(all[i].Offset.y + all[i].Size <= 2048);
        for (usize j = i + 1; j < all.size(); ++j)
            CHECK_FALSE(Overlap(all[i], all[j]));
    }
}

TEST_CASE("A full shadow atlas shrinks and then drops the least important lights", "[renderer][shadows]")
{
    const std::vector<ShadowAtlasRequest> five(5, { .Importance = 1.0f, .Faces = 1, .MaxSize = 512 });
    const auto full = LayoutShadowAtlas(five, 1024, 512, 48);
    for (usize i = 0; i < 4; ++i)
        CHECK(full[i].size() == 1);
    CHECK(full[4].empty());

    const std::vector<ShadowAtlasRequest> shrink(5, { .Importance = 1.0f, .Faces = 1, .MaxSize = 512 });
    const auto shrunk = LayoutShadowAtlas(shrink, 1024, 256, 48);
    CHECK(shrunk[0][0].Size == 512);
    CHECK(shrunk[4].size() == 1);
    CHECK(shrunk[4][0].Size == 256);

    const std::vector<ShadowAtlasRequest> points(3, { .Importance = 1.0f, .Faces = 6, .MaxSize = 128 });
    const auto limited = LayoutShadowAtlas(points, 4096, 128, 12);
    CHECK(limited[0].size() == 6);
    CHECK(limited[1].size() == 6);
    CHECK(limited[2].empty());
}
