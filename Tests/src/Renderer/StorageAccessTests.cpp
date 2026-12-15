#include "Renderer/StorageAccess.h"

#include <catch2/catch_test_macros.hpp>

#include <array>

using namespace ByteForge;

TEST_CASE("Reading a storage buffer after a compute write waits for the write once", "[renderer][compute]")
{
    StorageAccessState particles;

    const std::array write{ StorageUse{ .State = &particles, .Write = true } };
    CHECK_FALSE(FindComputeHazards(write).Any());
    CHECK(RecordComputeUses(write, false, 1));

    const std::array read{ StorageUse{ .State = &particles, .Write = false } };
    const ComputeHazards first = FindComputeHazards(read);
    CHECK(first.AfterComputeWrite);
    CHECK_FALSE(RecordComputeUses(read, first.Any(), 1));

    CHECK_FALSE(FindComputeHazards(read).Any());
}

TEST_CASE("Writing a storage buffer waits for its earlier readers", "[renderer][compute]")
{
    StorageAccessState buffer;

    const std::array read{ StorageUse{ .State = &buffer, .Write = false } };
    RecordComputeUses(read, false, 1);
    RecordGraphicsRead(buffer, 1);

    const std::array write{ StorageUse{ .State = &buffer, .Write = true } };
    const ComputeHazards hazards = FindComputeHazards(write);
    CHECK(hazards.AfterComputeRead);
    CHECK(hazards.AfterGraphicsRead);
    CHECK_FALSE(hazards.AfterComputeWrite);

    RecordComputeUses(write, true, 2);
    CHECK(buffer.PendingWrite);
    CHECK_FALSE(buffer.ReadByCompute);
    CHECK_FALSE(buffer.ReadByGraphics);
}

TEST_CASE("Independent storage buffers need no barrier", "[renderer][compute]")
{
    StorageAccessState a;
    StorageAccessState b;

    RecordComputeUses(std::array{ StorageUse{ .State = &a, .Write = true } }, false, 1);
    CHECK_FALSE(FindComputeHazards(std::array{ StorageUse{ .State = &b, .Write = true } }).Any());
}

TEST_CASE("A storage buffer stays in flight while the GPU may still run its frame", "[renderer][compute]")
{
    StorageAccessState buffer;
    CHECK_FALSE(buffer.IsInFlight(10, 2));

    RecordGraphicsRead(buffer, 10);
    CHECK(buffer.IsInFlight(10, 2));
    CHECK(buffer.IsInFlight(12, 2));
    CHECK_FALSE(buffer.IsInFlight(13, 2));
}
