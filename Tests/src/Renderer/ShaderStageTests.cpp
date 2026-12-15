#include <Engine/Renderer/ShaderLibrary.h>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string_view>
#include <vector>

using namespace ByteForge;

TEST_CASE("Graphics shaders have a vertex and a fragment stage, compute shaders one compute stage", "[renderer][shader]")
{
    CHECK(std::ranges::equal(StagesOf(ShaderKind::Graphics), std::vector{ ShaderStage::Vertex, ShaderStage::Fragment }));
    CHECK(std::ranges::equal(StagesOf(ShaderKind::Compute), std::vector{ ShaderStage::Compute }));
    CHECK(std::string_view(StageExtension(ShaderStage::Compute)) == "cs");
}

TEST_CASE("Shader binaries are complete once every stage of their kind is present", "[renderer][shader]")
{
    constexpr u32 SpirvMagic = 0x07230203;

    ShaderBinaries graphics;
    graphics.Vertex = { SpirvMagic };
    CHECK(graphics.IsEmpty());
    graphics.Fragment = { SpirvMagic };
    CHECK_FALSE(graphics.IsEmpty());

    ShaderBinaries compute;
    CHECK(compute.IsEmpty());
    compute.Of(ShaderStage::Compute) = { SpirvMagic };
    CHECK_FALSE(compute.IsEmpty());
    CHECK(&compute.Of(ShaderStage::Compute) == &compute.Compute);
}
