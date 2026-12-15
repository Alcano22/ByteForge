#pragma once

#include "Editor/Previews/PreviewScene.h"

#include <Engine/Assets/AssetMetadata.h>
#include <Engine/Scene/UUID.h>
#include <Engine/Renderer/ImageDecoder.h>
#include <Engine/Renderer/RenderTarget.h>
#include <Engine/Renderer/Texture2D.h>
#include <Engine/Renderer/ThumbnailRenderer.h>

#include <cstddef>
#include <deque>
#include <filesystem>
#include <future>
#include <optional>
#include <unordered_map>
#include <vector>

namespace ByteForge
{
    class ThumbnailCache
    {
    public:
        [[nodiscard]] static bool Supports(const AssetType type) { return PreviewScene::Supports(type); }

        [[nodiscard]] Ref<Texture2D> Get(UUID handle);

        void Refresh(UUID handle);

        void Update();

    private:
        struct Entry
        {
            Ref<Texture2D> Texture;
            u64 Stamp = 0;
            std::optional<u64> MaterialRevision;
            f64 CheckedAt = -1.0;
            i32 RequestedFrame = -1;
            bool Ready = false;
            bool Queued = false;
            bool ForceRender = false;
            bool MissingOnDisk = false;
        };

        void Check(UUID handle, Entry& entry);
        void Enqueue(UUID handle, Entry& entry);

        void PollDiskLoads();
        void AdvanceJob();
        void ProcessQueue();

        void StartDiskLoad(UUID handle, Entry& entry);
        void StartJob(UUID handle, Entry& entry);
        void RenderJob();
        void FinishJob();

        static void SaveInBackground(const fs::path& directory, UUID handle, u64 stamp, std::vector<std::byte> pixels);

        [[nodiscard]] static fs::path GetDirectory();
        [[nodiscard]] static fs::path GetFile(const fs::path& directory, UUID handle, u64 stamp);

    public:
        static constexpr u32 Size = 128;

    private:
        struct DiskLoad
        {
            UUID Handle{ 0 };
            u64 Stamp = 0;
            std::future<Result<DecodedImage>> Image;
        };

        struct Job
        {
            UUID Handle{ 0 };
            u64 Stamp = 0;
            Scope<PreviewScene> Preview;
            f64 StartedAt = 0.0;
            Ref<ColorReadback> Readback;
        };

        std::unordered_map<UUID, Entry> m_Entries;
        std::deque<UUID> m_Queue;
        std::vector<DiskLoad> m_DiskLoads;
        std::optional<Job> m_Job;
        Scope<ThumbnailRenderer> m_Renderer;
    };
}
