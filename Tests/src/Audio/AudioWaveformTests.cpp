#include <Engine/Audio/AudioWaveform.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <vector>

using namespace ByteForge;
using Catch::Matchers::WithinAbs;

TEST_CASE("Audio peaks keep the extremes of each bucket", "[audio][waveform]")
{
    AudioPeakBuilder builder(1, 8, 8, 4);
    const std::vector<f32> samples{ 0.5f, -0.25f, 1.0f, -1.0f, 0.0f, 0.0f, 0.2f, 0.1f };
    builder.Add(samples);
    const AudioWaveform waveform = builder.Finish();

    REQUIRE(waveform.Peaks.size() == 4);
    CHECK(waveform.Peaks[0].Min == -0.25f);
    CHECK(waveform.Peaks[0].Max == 0.5f);
    CHECK(waveform.Peaks[1].Min == -1.0f);
    CHECK(waveform.Peaks[1].Max == 1.0f);
    CHECK(waveform.Peaks[2].Max == 0.0f);
    CHECK(waveform.Peaks[3].Min == 0.0f);
    CHECK(waveform.Peaks[3].Max == 0.2f);
    CHECK(waveform.Frames == 8);
}

TEST_CASE("Each channel of a stereo clip gets its own peaks", "[audio][waveform]")
{
    AudioPeakBuilder builder(2, 44100, 2, 1);
    const std::vector<f32> interleaved{ 1.0f, -1.0f, 0.5f, -0.5f };
    builder.Add(interleaved);
    const AudioWaveform waveform = builder.Finish();

    CHECK(waveform.GetChannel(0)[0].Max == 1.0f);
    CHECK(waveform.GetChannel(0)[0].Min == 0.0f);
    CHECK(waveform.GetChannel(1)[0].Min == -1.0f);
    CHECK(waveform.GetChannel(1)[0].Max == 0.0f);
    CHECK(waveform.GetChannel(2).empty());
}

TEST_CASE("Audio peaks come out the same however the samples are chunked", "[audio][waveform]")
{
    std::vector<f32> samples;
    for (int i = 0; i < 100; ++i)
        samples.push_back(static_cast<f32>((i * 37) % 21 - 10) / 10.0f);

    AudioPeakBuilder whole(1, 100, 100, 7);
    whole.Add(samples);

    AudioPeakBuilder pieces(1, 100, 100, 7);
    pieces.Add(std::span<const f32>(samples).first(33));
    pieces.Add(std::span<const f32>(samples).subspan(33));

    const AudioWaveform a = whole.Finish();
    const AudioWaveform b = pieces.Finish();
    for (usize i = 0; i < a.Peaks.size(); ++i)
    {
        CHECK(a.Peaks[i].Min == b.Peaks[i].Min);
        CHECK(a.Peaks[i].Max == b.Peaks[i].Max);
    }
}

TEST_CASE("Frames past the expected length land in the last bucket", "[audio][waveform]")
{
    AudioPeakBuilder builder(1, 4, 2, 2);
    const std::vector<f32> samples{ 0.1f, 0.2f, 0.9f, -0.8f };
    builder.Add(samples);
    const AudioWaveform waveform = builder.Finish();

    CHECK(waveform.Peaks[1].Max == 0.9f);
    CHECK(waveform.Peaks[1].Min == -0.8f);
    CHECK(waveform.Frames == 4);
    CHECK_THAT(waveform.GetDuration(), WithinAbs(1.0, 1e-6));
}
