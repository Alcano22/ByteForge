#include "Engine/Audio/AudioWaveform.h"
#include "Engine/Core/FileSystem.h"
#include "Engine/Core/Utf8.h"

#include <miniaudio.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace ByteForge
{
    namespace
    {
        constexpr ma_uint64 ChunkFrames = 4096;

        bool IsCancelled(const std::atomic<bool>* cancel)
        {
            return cancel != nullptr && cancel->load(std::memory_order_relaxed);
        }

        struct DecoderGuard
        {
            ma_decoder& Decoder;

            ~DecoderGuard() { ma_decoder_uninit(&Decoder); }
        };
    }

    AudioPeakBuilder::AudioPeakBuilder(const u32 channels, const u32 sampleRate,
                                       const u64 expectedFrames, const u32 buckets)
        : m_ExpectedFrames(std::max<u64>(expectedFrames, 1))
    {
        m_Waveform.Channels = channels;
        m_Waveform.SampleRate = sampleRate;
        m_Waveform.Buckets = std::max(buckets, 1u);
        m_Waveform.Peaks.assign(static_cast<usize>(channels) * m_Waveform.Buckets, AudioPeak{});
    }

    void AudioPeakBuilder::Add(const std::span<const f32> interleaved)
    {
        const u32 channels = m_Waveform.Channels;
        if (channels == 0) return;

        const u32 buckets = m_Waveform.Buckets;
        const usize frames = interleaved.size() / channels;

        for (usize i = 0; i < frames; ++i, ++m_Frame)
        {
            const auto bucket = static_cast<usize>(std::min<u64>(m_Frame * buckets / m_ExpectedFrames, buckets - 1));

            for (u32 channel = 0; channel < channels; ++channel)
            {
                const f32 sample = interleaved[i * channels + channel];
                if (!std::isfinite(sample)) continue;

                AudioPeak& peak = m_Waveform.Peaks[static_cast<usize>(channel) * buckets + bucket];
                peak.Min = std::min(peak.Min, sample);
                peak.Max = std::max(peak.Max, sample);
            }
        }
    }

    AudioWaveform AudioPeakBuilder::Finish()
    {
        m_Waveform.Frames = m_Frame;
        return std::move(m_Waveform);
    }

    Result<AudioWaveform> DecodeAudioWaveform(const fs::path& file, const u32 buckets, const std::atomic<bool>* cancel)
    {
        const Result<std::vector<std::byte>> data = ReadBinaryFile(file);
        if (!data)
            return Unexpected("{}", data.error());

        const ma_decoder_config config = ma_decoder_config_init(ma_format_f32, 0, 0);
        ma_decoder decoder;
        if (const ma_result result = ma_decoder_init_memory(data->data(), data->size(), &config, &decoder);
            result != MA_SUCCESS)
            return Unexpected("cannot decode '{}': {}", ToGenericUtf8(file), ma_result_description(result));

        const DecoderGuard guard{ decoder };

        const u32 channels = decoder.outputChannels;
        const u32 sampleRate = decoder.outputSampleRate;
        if (channels == 0 || sampleRate == 0)
            return Unexpected("'{}' has no audio channels", ToGenericUtf8(file));

        std::vector<f32> chunk(ChunkFrames * channels);

        const auto readAll = [&](auto&& consume)
        {
            while (true)
            {
                if (IsCancelled(cancel))
                    return false;

                ma_uint64 read = 0;
                const ma_result result = ma_decoder_read_pcm_frames(&decoder, chunk.data(), ChunkFrames, &read);
                if (read > 0)
                    consume(std::span<const f32>(chunk.data(), static_cast<usize>(read) * channels));

                if (result != MA_SUCCESS || read < ChunkFrames)
                    return true;
            }
        };

        ma_uint64 expected = 0;
        if (ma_decoder_get_length_in_pcm_frames(&decoder, &expected) != MA_SUCCESS || expected == 0)
        {
            expected = 0;
            if (!readAll([&](const std::span<const f32> samples) { expected += samples.size() / channels; }))
                return Unexpected("cancelled");
            ma_decoder_seek_to_pcm_frame(&decoder, 0);
        }

        AudioPeakBuilder builder(channels, sampleRate, expected, buckets);
        if (!readAll([&](const std::span<const f32> samples) { builder.Add(samples); }))
            return Unexpected("cancelled");

        return builder.Finish();
    }
}
