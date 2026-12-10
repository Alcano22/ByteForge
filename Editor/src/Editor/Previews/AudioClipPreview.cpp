#include "Editor/Previews/AudioClipPreview.h"
#include "Editor/EditorWidgets.h"

#include <Engine/Assets/AssetRegistry.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <format>
#include <string>

namespace ByteForge
{
    namespace
    {
        constexpr u32 WaveformBuckets = 2048;
        constexpr u32 MaxLanes        = 8;

        std::string FormatTime(const f32 seconds)
        {
            const auto tenths = static_cast<i64>(std::isfinite(seconds) ? std::max(seconds, 0.0f) * 10.0f : 0.0f);
            return std::format("{}:{:02}.{}", tenths / 600, (tenths / 10) % 60, tenths % 10);
        }

        std::string ChannelName(const u32 channels)
        {
            switch (channels)
            {
                case 1:  return "Mono";
                case 2:  return "Stereo";
                default: return std::format("{} channels", channels);
            }
        }
    }

    AudioClipPreview::~AudioClipPreview() { Close(); }

    void AudioClipPreview::Draw(const UUID clip)
    {
        if (clip != m_Clip)
            Open(clip);

        if (m_Loading.valid() && m_Loading.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
            m_Waveform = m_Loading.get();

        const AudioWaveform* waveform = m_Waveform && m_Waveform->has_value() ? &m_Waveform->value() : nullptr;
        const f32 duration = waveform != nullptr ? waveform->GetDuration() : m_Sound ? m_Sound->GetLength() : 0.0f;

        DrawControls(duration);

        const ImVec2 available = ImGui::GetContentRegionAvail();
        const ImVec2 size{ available.x, available.y - ImGui::GetTextLineHeightWithSpacing() };
        if (size.x >= 1.0f && size.y >= 1.0f)
            DrawWaveform(size, duration, waveform);

        if (waveform != nullptr)
        {
            ImGui::TextDisabled("%s  |  %u Hz  |  %s", ChannelName(waveform->Channels).c_str(), waveform->SampleRate,
                                FormatTime(duration).c_str());
        }
        else if (m_Waveform)
            EditorUI::ErrorText("No waveform: %s", m_Waveform->error().c_str());
        else
            ImGui::TextDisabled("Reading the samples...");
    }

    void AudioClipPreview::Open(const UUID clip)
    {
        Close();
        m_Clip = clip;

        const fs::path file = AssetRegistry::Resolve(clip);

        if (const AudioEngine& engine = AudioEngine::Get(); engine.IsAvailable())
            m_Sound = engine.CreateSound(file, AudioClipSettings{ .Stream = true }, AudioBus::Editor);

        m_Cancel = std::make_shared<std::atomic<bool>>(false);
        m_Loading = std::async(std::launch::async, [file, cancel = m_Cancel]
        {
            return DecodeAudioWaveform(file, WaveformBuckets, cancel.get());
        });
    }

    void AudioClipPreview::Close()
    {
        if (!m_Clip.IsSet()) return;

        if (m_Cancel)
            m_Cancel->store(true, std::memory_order_relaxed);

        m_Loading = {};
        m_Waveform.reset();
        m_Sound.reset();
        m_Cancel.reset();
        m_Clip = UUID(0);
    }

    void AudioClipPreview::DrawControls(const f32 duration)
    {
        const bool playing = m_Sound && m_Sound->IsPlaying();

        ImGui::BeginDisabled(!m_Sound);
        if (ImGui::Button(playing ? "Pause###play" : "Play###play") && m_Sound)
        {
            if (playing)
                m_Sound->Stop();
            else if (m_Sound->IsAtEnd())
                m_Sound->Play();
            else
                m_Sound->Resume();
        }

        ImGui::SameLine();
        if (ImGui::Button("Stop") && m_Sound)
        {
            m_Sound->Stop();
            m_Sound->Seek(0.0f);
        }

        ImGui::SameLine();
        ImGui::Checkbox("Loop", &m_Loop);
        ImGui::EndDisabled();

        if (m_Sound)
            m_Sound->SetLooping(m_Loop);

        const f32 cursor = m_Sound ? std::min(m_Sound->GetCursor(), duration) : 0.0f;
        const std::string time = std::format("{} / {}", FormatTime(cursor), FormatTime(duration));
        const f32 timeWidth = ImGui::CalcTextSize(time.c_str()).x;

        ImGui::SameLine();
        ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(),
                                      ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - timeWidth));
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(time.c_str());
    }

    void AudioClipPreview::DrawWaveform(const ImVec2& size, const f32 duration, const AudioWaveform* waveform) const
    {
        const ImVec2 min = ImGui::GetCursorScreenPos();
        const ImVec2 max{ min.x + size.x, min.y + size.y };

        ImGui::InvisibleButton("##waveform", size);
        ImGui::SetItemTooltip("Click or drag to jump");

        if (ImGui::IsItemActive() && m_Sound && duration > 0.0f)
        {
            const f32 t = std::clamp((ImGui::GetIO().MousePos.x - min.x) / size.x, 0.0f, 1.0f);
            m_Sound->Seek(t * duration);
        }

        ImDrawList& drawList = *ImGui::GetWindowDrawList();
        drawList.AddRectFilled(min, max, ImGui::GetColorU32(ImGuiCol_FrameBg));

        const f32 progress = m_Sound && duration > 0.0f ? std::clamp(m_Sound->GetCursor() / duration, 0.0f, 1.0f)
                                                        : 0.0f;
        const f32 playheadX = min.x + progress * size.x;

        if (waveform != nullptr && waveform->Channels > 0)
        {
            const u32 lanes = std::min(waveform->Channels, MaxLanes);
            const f32 laneHeight = size.y / static_cast<f32>(lanes);
            const auto columns = static_cast<usize>(size.x);

            const ImU32 played = ImGui::GetColorU32(ImGuiCol_PlotHistogram);
            const ImU32 waiting = ImGui::GetColorU32(ImGuiCol_PlotLines);
            const ImU32 baseline = ImGui::GetColorU32(ImGuiCol_Border);

            for (u32 lane = 0; lane < lanes; ++lane)
            {
                const std::span<const AudioPeak> peaks = waveform->GetChannel(lane);
                const f32 top = min.y + laneHeight * static_cast<f32>(lane);
                const f32 center = top + laneHeight * 0.5f;
                const f32 amplitude = laneHeight * 0.45f;

                drawList.AddLine(ImVec2(min.x, center), ImVec2(max.x, center), baseline);
                if (lane > 0)
                    drawList.AddLine(ImVec2(min.x, top), ImVec2(max.x, top), baseline);

                for (usize x = 0; x < columns; ++x)
                {
                    const usize first = x * peaks.size() / columns;
                    const usize last = std::max(first + 1, (x + 1) * peaks.size() / columns);

                    f32 low = 0.0f;
                    f32 high = 0.0f;
                    for (usize bucket = first; bucket < last && bucket < peaks.size(); ++bucket)
                    {
                        low = std::min(low, peaks[bucket].Min);
                        high = std::max(high, peaks[bucket].Max);
                    }

                    const f32 px = min.x + static_cast<f32>(x) + 0.5f;
                    drawList.AddLine(ImVec2(px, center - std::clamp(high, -1.0f, 1.0f) * amplitude),
                                     ImVec2(px, center - std::clamp(low, -1.0f, 1.0f) * amplitude + 1.0f),
                                     px <= playheadX ? played : waiting);
                }

                if (lanes == 2)
                {
                    drawList.AddText(ImVec2(min.x + 4.0f, top + 2.0f), ImGui::GetColorU32(ImGuiCol_TextDisabled),
                                     lane == 0 ? "L" : "R");
                }
            }
        }

        if (duration > 0.0f)
        {
            drawList.AddLine(ImVec2(playheadX, min.y), ImVec2(playheadX, max.y),
                             ImGui::GetColorU32(ImGuiCol_Text), 1.5f);
        }
    }
}
