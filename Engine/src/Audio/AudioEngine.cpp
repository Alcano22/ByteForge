#include "Engine/Audio/AudioEngine.h"
#include "Engine/Assets/AssetRegistry.h"
#include "Engine/Assets/Pak.h"
#include "Engine/Core/Log.h"

#include <miniaudio.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace ByteForge
{
    namespace
    {
        constexpr usize AudioBusCount = 2;

        constexpr usize BusIndex(const AudioBus bus) { return static_cast<usize>(bus); }

        struct OneShot
        {
            ma_sound Sound{};
            AudioBus Bus = AudioBus::Game;
        };

        ma_result InitSound(ma_engine& engine, const fs::path& file, const ma_uint32 flags,
                            ma_sound_group& group, ma_sound& sound)
        {
#ifdef _WIN32
            return ma_sound_init_from_file_w(&engine, file.c_str(), flags, &group, nullptr, &sound);
#else
            return ma_sound_init_from_file(&engine, file.c_str(), flags, &group, nullptr, &sound);
#endif
        }

        struct MemoryFile
        {
            std::vector<std::byte> Data;
            usize Position = 0;
        };

        Result<std::vector<std::byte>> ReadSoundFile(const fs::path& path)
        {
            if (AssetRegistry::IsPacked())
            {
                const fs::path relative = path.lexically_normal().lexically_relative(AssetRegistry::GetAssetRoot());
                if (!relative.empty() && *relative.begin() != "..")
                    return AssetRegistry::ReadFile(relative);
            }

            return ReadBinaryFile(path);
        }

        ma_result OpenMemoryFile(const fs::path& path, const ma_uint32 openMode, ma_vfs_file* outFile)
        {
            if (outFile == nullptr)
                return MA_INVALID_ARGS;

            *outFile = nullptr;
            if ((openMode & MA_OPEN_MODE_WRITE) != 0)
                return MA_ACCESS_DENIED;

            Result<std::vector<std::byte>> data = ReadSoundFile(path);
            if (!data)
            {
                CORE_ERROR("AudioEngine: {}", data.error());
                return MA_DOES_NOT_EXIST;
            }

            *outFile = new MemoryFile{ .Data = std::move(*data) };
            return MA_SUCCESS;
        }

        MemoryFile& AsMemoryFile(const ma_vfs_file file) { return *static_cast<MemoryFile*>(file); }

        ma_result VfsOpen(ma_vfs*, const char* path, const ma_uint32 openMode, ma_vfs_file* outFile)
        {
            return path != nullptr ? OpenMemoryFile(fs::path(path), openMode, outFile) : MA_INVALID_ARGS;
        }

        ma_result VfsOpenW(ma_vfs*, const wchar_t* path, const ma_uint32 openMode, ma_vfs_file* outFile)
        {
            return path != nullptr ? OpenMemoryFile(fs::path(path), openMode, outFile) : MA_INVALID_ARGS;
        }

        ma_result VfsClose(ma_vfs*, const ma_vfs_file file)
        {
            delete static_cast<MemoryFile*>(file);
            return MA_SUCCESS;
        }

        ma_result VfsRead(ma_vfs*, const ma_vfs_file file, void* destination, const size_t size, size_t* bytesRead)
        {
            MemoryFile& memory = AsMemoryFile(file);

            const usize count = std::min(size, memory.Data.size() - memory.Position);
            if (count > 0)
                std::memcpy(destination, memory.Data.data() + memory.Position, count);

            memory.Position += count;
            if (bytesRead != nullptr)
                *bytesRead = count;

            return count == 0 && size > 0 ? MA_AT_END : MA_SUCCESS;
        }

        ma_result VfsWrite(ma_vfs*, ma_vfs_file, const void*, size_t, size_t* bytesWritten)
        {
            if (bytesWritten != nullptr)
                *bytesWritten = 0;
            return MA_ACCESS_DENIED;
        }

        ma_result VfsSeek(ma_vfs*, const ma_vfs_file file, const ma_int64 offset, const ma_seek_origin origin)
        {
            MemoryFile& memory = AsMemoryFile(file);
            const auto size = static_cast<ma_int64>(memory.Data.size());

            ma_int64 base = 0;
            if (origin == ma_seek_origin_current)
                base = static_cast<ma_int64>(memory.Position);
            else if (origin == ma_seek_origin_end)
                base = size;

            const ma_int64 target = base + offset;
            if (target < 0 || target > size)
                return MA_BAD_SEEK;

            memory.Position = static_cast<usize>(target);
            return MA_SUCCESS;
        }

        ma_result VfsTell(ma_vfs*, const ma_vfs_file file, ma_int64* cursor)
        {
            if (cursor == nullptr)
                return MA_INVALID_ARGS;

            *cursor = static_cast<ma_int64>(AsMemoryFile(file).Position);
            return MA_SUCCESS;
        }

        ma_result VfsInfo(ma_vfs*, const ma_vfs_file file, ma_file_info* info)
        {
            if (info == nullptr)
                return MA_INVALID_ARGS;

            info->sizeInBytes = AsMemoryFile(file).Data.size();
            return MA_SUCCESS;
        }

        ma_vfs_callbacks s_AssetVfs{
            .onOpen  = VfsOpen,
            .onOpenW = VfsOpenW,
            .onClose = VfsClose,
            .onRead  = VfsRead,
            .onWrite = VfsWrite,
            .onSeek  = VfsSeek,
            .onTell  = VfsTell,
            .onInfo  = VfsInfo
        };
    }

    struct Sound::Impl
    {
        ma_sound Handle{};
    };

    Sound::Sound(Scope<Impl> impl)
        : m_Impl(std::move(impl)) {}

    Sound::~Sound() { ma_sound_uninit(&m_Impl->Handle); }

    void Sound::Play() const
    {
        ma_sound_seek_to_pcm_frame(&m_Impl->Handle, 0);
        ma_sound_start(&m_Impl->Handle);
    }

    void Sound::Stop() const { ma_sound_stop(&m_Impl->Handle); }

    void Sound::Resume() const { ma_sound_start(&m_Impl->Handle); }

    void Sound::Seek(const f32 seconds) const
    {
        ma_uint32 sampleRate = 0;
        if (ma_sound_get_data_format(&m_Impl->Handle, nullptr, nullptr, &sampleRate, nullptr, 0) != MA_SUCCESS ||
            sampleRate == 0) return;

        const f64 target = std::isfinite(seconds) ? std::max(static_cast<f64>(seconds), 0.0) : 0.0;
        auto frame = static_cast<ma_uint64>(target * sampleRate);

        ma_uint64 length = 0;
        if (ma_sound_get_length_in_pcm_frames(&m_Impl->Handle, &length) == MA_SUCCESS && length > 0)
            frame = std::min(frame, length);

        ma_sound_seek_to_pcm_frame(&m_Impl->Handle, frame);
    }

    bool Sound::IsPlaying() const { return ma_sound_is_playing(&m_Impl->Handle) == MA_TRUE; }

    f32 Sound::GetCursor() const
    {
        float seconds = 0.0f;
        return ma_sound_get_cursor_in_seconds(&m_Impl->Handle, &seconds) == MA_SUCCESS ? seconds : 0.0f;
    }

    f32 Sound::GetLength() const
    {
        float seconds = 0.0f;
        return ma_sound_get_length_in_seconds(&m_Impl->Handle, &seconds) == MA_SUCCESS ? seconds : 0.0f;
    }

    void Sound::SetVolume(const f32 volume) const
    {
        ma_sound_set_volume(&m_Impl->Handle, std::max(volume, 0.0f));
    }

    void Sound::SetPitch(const f32 pitch) const
    {
        ma_sound_set_pitch(&m_Impl->Handle, std::max(pitch, 0.01f));
    }

    void Sound::SetLooping(const bool looping) const
    {
        ma_sound_set_looping(&m_Impl->Handle, looping ? MA_TRUE : MA_FALSE);
    }

    void Sound::SetPan(const f32 pan) const
    {
        ma_sound_set_pan(&m_Impl->Handle, std::isfinite(pan) ? std::clamp(pan, -1.0f, 1.0f) : 0.0f);
    }

    bool Sound::IsAtEnd() const { return ma_sound_at_end(&m_Impl->Handle) == MA_TRUE; }

    struct AudioEngine::Impl
    {
        ma_engine Engine{};
        std::array<ma_sound_group, AudioBusCount> Buses{};
        std::vector<Scope<OneShot>> OneShots;
        std::set<fs::path> CachedFiles;

        template<typename Predicate>
        void ReleaseOneShots(Predicate shouldRelease)
        {
            std::erase_if(OneShots, [&](const Scope<OneShot>& oneShot)
            {
                if (!shouldRelease(*oneShot))
                    return false;

                ma_sound_uninit(&oneShot->Sound);
                return true;
            });
        }

        bool Cache(const fs::path& file)
        {
            if (CachedFiles.contains(file))
                return true;

            ma_resource_manager* manager = ma_engine_get_resource_manager(&Engine);
#ifdef _WIN32
            const ma_result result = ma_resource_manager_register_file_w(
                manager, file.c_str(), MA_RESOURCE_MANAGER_DATA_SOURCE_FLAG_DECODE);
#else
            const ma_result result = ma_resource_manager_register_file(
                manager, file.c_str(), MA_RESOURCE_MANAGER_DATA_SOURCE_FLAG_DECODE);
#endif
            if (result != MA_SUCCESS)
            {
                CORE_ERROR("AudioEngine: cannot load '{}': {}", ToUtf8(file), ma_result_description(result));
                return false;
            }

            CachedFiles.insert(file);
            return true;
        }

        void ClearCache()
        {
            ma_resource_manager* manager = ma_engine_get_resource_manager(&Engine);
            for (const fs::path& file : CachedFiles)
            {
#ifdef _WIN32
                ma_resource_manager_unregister_file_w(manager, file.c_str());
#else
                ma_resource_manager_unregister_file(manager, file.c_str());
#endif
            }
            CachedFiles.clear();
        }
    };

    AudioEngine* AudioEngine::s_Instance = nullptr;

    AudioEngine::AudioEngine()
    {
        if (s_Instance != nullptr)
            throw LogicError("AudioEngine: only one instance may exist");

        auto impl = MakeScope<Impl>();

        ma_engine_config config = ma_engine_config_init();
        config.pResourceManagerVFS = &s_AssetVfs;

        if (const ma_result result = ma_engine_init(&config, &impl->Engine); result != MA_SUCCESS)
        {
            CORE_ERROR("Audio unavailable: {}", ma_result_description(result));
        } else
        {
            usize initialized = 0;
            ma_result groupResult = MA_SUCCESS;

            for (; initialized < AudioBusCount; ++initialized)
            {
                groupResult = ma_sound_group_init(&impl->Engine, 0, nullptr, &impl->Buses[initialized]);
                if (groupResult != MA_SUCCESS) break;
            }

            if (groupResult != MA_SUCCESS)
            {
                for (usize i = 0; i < initialized; ++i)
                    ma_sound_group_uninit(&impl->Buses[i]);
                ma_engine_uninit(&impl->Engine);

                CORE_ERROR("Audio unavailable: cannot create audio buses: {}", ma_result_description(groupResult));
            } else
            {
                m_Impl = std::move(impl);
                CORE_DEBUG("Audio engine initialized ({} Hz, {} channels)",
                           ma_engine_get_sample_rate(&m_Impl->Engine), ma_engine_get_channels(&m_Impl->Engine));
            }
        }

        s_Instance = this;
    }

    AudioEngine::~AudioEngine()
    {
        if (m_Impl)
        {
            m_Impl->ReleaseOneShots([](const OneShot&) { return true; });
            m_Impl->ClearCache();
            for (ma_sound_group& bus : m_Impl->Buses)
                ma_sound_group_uninit(&bus);
            ma_engine_uninit(&m_Impl->Engine);
        }

        s_Instance = nullptr;
    }

    AudioEngine& AudioEngine::Get()
    {
        if (s_Instance == nullptr)
            throw LogicError("AudioEngine: no instance exists, it is created by the Application");

        return *s_Instance;
    }

    f32 AudioEngine::GetMasterVolume() const
    {
        return m_Impl ? ma_engine_get_volume(&m_Impl->Engine) : 0.0f;
    }

    void AudioEngine::SetMasterVolume(const f32 volume) const
    {
        if (m_Impl)
            ma_engine_set_volume(&m_Impl->Engine, std::max(volume, 0.0f));
    }

    void AudioEngine::PlayOneShot(const fs::path& file, const AudioBus bus)
    {
        if (!m_Impl) return;

        m_Impl->ReleaseOneShots([](const OneShot& oneShot) { return ma_sound_at_end(&oneShot.Sound) == MA_TRUE; });

        if (!m_Impl->Cache(file)) return;

        auto oneShot = MakeScope<OneShot>();
        oneShot->Bus = bus;

        constexpr ma_uint32 flags = MA_SOUND_FLAG_DECODE | MA_SOUND_FLAG_NO_SPATIALIZATION;
        if (const ma_result result = InitSound(m_Impl->Engine, file, flags, m_Impl->Buses[BusIndex(bus)], oneShot->Sound);
            result != MA_SUCCESS)
        {
            CORE_ERROR("AudioEngine: cannot play '{}': {}", ToUtf8(file), ma_result_description(result));
            return;
        }

        ma_sound_start(&oneShot->Sound);
        m_Impl->OneShots.push_back(std::move(oneShot));
    }

    void AudioEngine::Preload(const fs::path& file) const
    {
        if (m_Impl)
            m_Impl->Cache(file);
    }

    void AudioEngine::ClearCache() const
    {
        if (m_Impl)
            m_Impl->ClearCache();
    }

    void AudioEngine::StopAll(const AudioBus bus)
    {
        if (!m_Impl) return;

        m_Impl->ReleaseOneShots([bus](const OneShot& oneShot) { return oneShot.Bus == bus; });

        SetPaused(bus, false);
    }

    void AudioEngine::SetPaused(const AudioBus bus, const bool paused) const
    {
        if (!m_Impl) return;

        ma_sound_group& group = m_Impl->Buses[BusIndex(bus)];
        if (paused)
            ma_sound_group_stop(&group);
        else
            ma_sound_group_start(&group);
    }

    void AudioEngine::SetBusVolume(const AudioBus bus, const f32 volume) const
    {
        if (!m_Impl) return;

        ma_sound_group_set_volume(&m_Impl->Buses[BusIndex(bus)],
                                  std::isfinite(volume) ? std::max(volume, 0.0f) : 1.0f);
    }

    Scope<Sound> AudioEngine::CreateSound(const fs::path& file, const AudioClipSettings& settings,
                                          const AudioBus bus) const
    {
        if (!m_Impl)
            return nullptr;

        auto impl = MakeScope<Sound::Impl>();
        const ma_uint32 flags = (settings.Stream ? MA_SOUND_FLAG_STREAM : MA_SOUND_FLAG_DECODE)
                              | MA_SOUND_FLAG_NO_SPATIALIZATION;

        if (const ma_result result = InitSound(m_Impl->Engine, file, flags, m_Impl->Buses[BusIndex(bus)], impl->Handle);
            result != MA_SUCCESS)
        {
            CORE_ERROR("AudioEngine: cannot load '{}': {}", ToUtf8(file), ma_result_description(result));
            return nullptr;
        }

        return Scope<Sound>(new Sound(std::move(impl)));
    }
}
