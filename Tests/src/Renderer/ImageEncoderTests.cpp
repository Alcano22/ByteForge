#include <Engine/Renderer/ImageDecoder.h>
#include <Engine/Renderer/ImageEncoder.h>

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <vector>

using namespace ByteForge;

TEST_CASE("A PNG keeps its pixels and their alpha through encoding and decoding", "[renderer][image]")
{
    const std::vector<std::byte> pixels{
        std::byte{ 255 }, std::byte{ 0 },   std::byte{ 0 },   std::byte{ 255 },
        std::byte{ 0 },   std::byte{ 255 }, std::byte{ 0 },   std::byte{ 128 },
        std::byte{ 0 },   std::byte{ 0 },   std::byte{ 255 }, std::byte{ 0 },
        std::byte{ 10 },  std::byte{ 20 },  std::byte{ 30 },  std::byte{ 40 }
    };

    const Result<std::vector<std::byte>> png = EncodePng(2, 2, pixels);
    REQUIRE(png);

    const Result<DecodedImage> decoded = DecodeImage(*png, "test.png");
    REQUIRE(decoded);
    CHECK(decoded->Width == 2);
    CHECK(decoded->Height == 2);
    CHECK(decoded->Pixels == pixels);
}

TEST_CASE("Encoding refuses pixel data of the wrong size", "[renderer][image]")
{
    const std::vector<std::byte> tooShort(7);
    CHECK_FALSE(EncodePng(2, 2, tooShort));
    CHECK_FALSE(EncodePng(0, 2, tooShort));
}
