#pragma once

#include "Engine/Core/Core.h"

#include <atomic>
#include <filesystem>
#include <span>
#include <vector>

namespace ByteForge
{
    struct AudioPeak
    {
        f32 Min = 0.0f;
        f32 Max = 0.0f;
    };

    struct AudioWaveform
    {
        u32 Channels = 0;
        u32 SampleRate = 0;
        u64 Frames = 0;
        u32 Buckets = 0;
        std::vector<AudioPeak> Peaks;

        [[nodiscard]] f32 GetDuration() const
        {
            return SampleRate > 0 ? static_cast<f32>(static_cast<f64>(Frames) / SampleRate) : 0.0f;
        }

        [[nodiscard]] std::span<const AudioPeak> GetChannel(const u32 channel) const
        {
            if (channel >= Channels)
                return {};
            return std::span<const AudioPeak>(Peaks).subspan(static_cast<usize>(channel) * Buckets, Buckets);
        }
    };

    class BYTEFORGE_API AudioPeakBuilder
    {
    public:
        AudioPeakBuilder(u32 channels, u32 sampleRate, u64 expectedFrames, u32 buckets);

        void Add(std::span<const f32> interleaved);

        [[nodiscard]] AudioWaveform Finish();

    private:
        AudioWaveform m_Waveform;
        u64 m_ExpectedFrames = 1;
        u64 m_Frame = 0;
    };

    [[nodiscard]] BYTEFORGE_API Result<AudioWaveform> DecodeAudioWaveform(const fs::path& file, u32 buckets,
                                                                          const std::atomic<bool>* cancel = nullptr);
}
