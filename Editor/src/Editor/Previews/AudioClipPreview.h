#pragma once

#include <Engine/Scene/UUID.h>
#include <Engine/Audio/AudioEngine.h>
#include <Engine/Audio/AudioWaveform.h>

#include <imgui.h>

#include <atomic>
#include <future>
#include <memory>
#include <optional>

namespace ByteForge
{
    class AudioClipPreview
    {
    public:
        AudioClipPreview() = default;
        ~AudioClipPreview();

        AudioClipPreview(const AudioClipPreview&) = delete;
        AudioClipPreview& operator=(const AudioClipPreview&) = delete;

        void Draw(UUID clip);
        void Close();

    private:
        void Open(UUID clip);
        void DrawControls(f32 duration);
        void DrawWaveform(const ImVec2& size, f32 duration, const AudioWaveform* waveform) const;

    private:
        UUID m_Clip{ 0 };
        Scope<Sound> m_Sound;
        bool m_Loop = false;

        Ref<std::atomic<bool>> m_Cancel;
        std::future<Result<AudioWaveform>> m_Loading;
        std::optional<Result<AudioWaveform>> m_Waveform;
    };
}
