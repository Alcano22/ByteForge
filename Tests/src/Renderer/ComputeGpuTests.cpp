#include "Renderer/GpuTestContext.h"
#include "Renderer/BuiltInShaders.h"

#include <Engine/Renderer/ComputeKernel.h>
#include <Engine/Renderer/Environment.h>
#include <Engine/Renderer/Renderer.h>
#include <Engine/Renderer/StorageBuffer.h>
#include <Engine/Renderer/StorageTexture.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <glm/gtc/packing.hpp>

#include <array>
#include <cstring>
#include <vector>

using namespace ByteForge;
using Catch::Matchers::WithinAbs;

TEST_CASE("Storage buffers start zeroed and read back what was uploaded", "[renderer][compute][gpu]")
{
    const Tests::GpuTestContext gpu;

    const Ref<StorageBuffer> buffer = StorageBuffer::Create(4 * sizeof(u32));
    CHECK(buffer->ReadData() == std::vector<std::byte>(4 * sizeof(u32), std::byte{ 0 }));

    constexpr std::array<u32, 4> values{ 1, 2, 3, 0xDEADBEEF };
    buffer->SetData(std::span(values));

    const std::vector<std::byte> data = buffer->ReadData();
    std::array<u32, 4> read{};
    std::memcpy(read.data(), data.data(), sizeof(read));
    CHECK(read == values);
}

TEST_CASE("The BRDF LUT kernel matches the CPU reference", "[renderer][compute][gpu]")
{
    const Tests::GpuTestContext gpu;

    constexpr u32 size = 16;
    constexpr u32 samples = 256;

    const Ref<StorageTexture> lut = StorageTexture::Create({
        .Width  = size,
        .Height = size,
        .Format = ImageFormat::RG16F
    });

    const Ref<ComputeKernel> kernel = ComputeKernel::Load(GetBuiltInShaderPath("BrdfLut.hlsl"));
    kernel->Set("u_Lut", lut);

    struct LutParams
    {
        u32 Size;
        u32 SampleCount;
    };
    Renderer::DispatchAndWait(kernel, LutParams{ size, samples }, kernel->GroupsForThreads({ size, size }));

    const std::vector<std::byte> pixels = lut->ReadPixels();
    REQUIRE(pixels.size() == static_cast<usize>(size) * size * 2 * sizeof(u16));

    const std::vector<glm::vec2> expected = ComputeBrdfLut(size, samples);
    for (usize i = 0; i < expected.size(); ++i)
    {
        std::array<u16, 2> halves{};
        std::memcpy(halves.data(), pixels.data() + i * sizeof(halves), sizeof(halves));

        CHECK_THAT(glm::unpackHalf1x16(halves[0]), WithinAbs(expected[i].x, 2e-3));
        CHECK_THAT(glm::unpackHalf1x16(halves[1]), WithinAbs(expected[i].y, 2e-3));
    }
}
