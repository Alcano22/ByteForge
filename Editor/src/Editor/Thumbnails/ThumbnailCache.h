#pragma once

#include "Editor/Previews/PreviewScene.h"

#include <Engine/Assets/AssetMetadata.h>
#include <Engine/Renderer/Texture2D.h>
#include <Engine/Renderer/ThumbnailRenderer.h>
#include <Engine/Scene/UUID.h>

#include <cstddef>
#include <deque>
#include <filesystem>
#include <optional>
#include <span>
#include <unordered_map>

namespace ByteForge
{
    class ThumbnailCache
    {
    public:
        [[nodiscard]] static bool Supports(AssetType type) { return PreviewScene::Supports(type); }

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
        };

        void Check(UUID handle, Entry& entry);
        void Enqueue(UUID handle, Entry& entry);
        [[nodiscard]] bool LoadFromDisk(UUID handle, Entry& entry) const;
        void StartJob(UUID handle, Entry& entry);
        void RenderJob();
        void FinishJob();
        static void Save(UUID handle, u64 stamp, std::span<const std::byte> pixels);

        [[nodiscard]] static fs::path GetDirectory();
        [[nodiscard]] static fs::path GetFile(UUID handle, u64 stamp);

    public:
        static constexpr u32 Size = 128;

    private:
        struct Job
        {
            UUID Handle{ 0 };
            u64 Stamp = 0;
            Scope<PreviewScene> Preview;
            f64 StartedAt = 0.0;
            bool Rendered = false;
        };

        std::unordered_map<UUID, Entry> m_Entries;
        std::deque<UUID> m_Queue;
        std::optional<Job> m_Job;
        Scope<ThumbnailRenderer> m_Renderer;
    };
}
