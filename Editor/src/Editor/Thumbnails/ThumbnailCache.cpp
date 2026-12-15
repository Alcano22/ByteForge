#include "Editor/Thumbnails/ThumbnailCache.h"
#include "Editor/EditorPaths.h"

#include <Engine/Core/FileSystem.h>
#include <Engine/Core/JobSystem.h>
#include <Engine/Core/Log.h>
#include <Engine/Core/Utf8.h>
#include <Engine/Assets/AssetManager.h>
#include <Engine/Assets/AssetRegistry.h>
#include <Engine/Scene/SceneRenderer.h>
#include <Engine/Renderer/ImageEncoder.h>
#include <Engine/Renderer/PerspectiveCamera.h>

#include <imgui.h>

#include <chrono>
#include <format>
#include <string>
#include <system_error>
#include <type_traits>
#include <utility>

namespace ByteForge
{
    namespace
    {
        constexpr u64 ThumbnailVersion = 2;

        constexpr f64 RecheckInterval = 1.0;
        constexpr f64 MaxTextureWait  = 10.0;
        constexpr usize MaxDiskLoads  = 8;

        class StampHasher
        {
        public:
            template<typename T>
            void Add(const T& value)
            {
                static_assert(std::is_trivially_copyable_v<T>, "only plain values can be hashed by their bytes");
                const auto* bytes = reinterpret_cast<const unsigned char*>(&value);
                for (usize i = 0; i < sizeof(T); ++i)
                {
                    m_Hash ^= bytes[i];
                    m_Hash *= 1099511628211ull;
                }
            }

            [[nodiscard]] u64 Get() const { return m_Hash; }

        private:
            u64 m_Hash = 14695981039346656037ull;
        };

        void AddFile(StampHasher& hasher, const fs::path& file)
        {
            if (const std::optional<fs::file_time_type> time = GetLastWriteTime(file))
                hasher.Add(time->time_since_epoch().count());

            std::error_code error;
            if (const std::uintmax_t size = fs::file_size(file, error); !error)
                hasher.Add(size);
        }

        u64 ComputeStamp(const AssetMetadata& metadata)
        {
            StampHasher hasher;
            hasher.Add(ThumbnailVersion);
            hasher.Add(static_cast<u64>(metadata.Handle));

            const fs::path file = AssetRegistry::Resolve(metadata.Handle);
            fs::path meta = file;
            meta += AssetRegistry::MetaExtension;

            AddFile(hasher, file);
            AddFile(hasher, meta);
            return hasher.Get();
        }

        bool HasThumbnailSize(const DecodedImage& image)
        {
            return image.Width == ThumbnailCache::Size && image.Height == ThumbnailCache::Size &&
                   image.Pixels.size() == static_cast<usize>(ThumbnailCache::Size) * ThumbnailCache::Size * 4;
        }

        Ref<Texture2D> CreateTexture(const std::span<const std::byte> pixels)
        {
            return Texture2D::Create(ThumbnailCache::Size, ThumbnailCache::Size, pixels, {
                .Format       = ImageFormat::RGBA8_SRGB,
                .Filter       = TextureFilter::Linear,
                .Wrap         = TextureWrap::ClampToEdge,
                .GenerateMips = false
            });
        }
    }

    Ref<Texture2D> ThumbnailCache::Get(const UUID handle)
    {
        Entry& entry = m_Entries[handle];
        entry.RequestedFrame = ImGui::GetFrameCount();

        if (const f64 now = ImGui::GetTime(); entry.CheckedAt < 0.0 || now - entry.CheckedAt >= RecheckInterval)
        {
            entry.CheckedAt = now;
            Check(handle, entry);
        }

        if (!entry.Ready)
            Enqueue(handle, entry);

        return entry.Texture;
    }

    void ThumbnailCache::Refresh(const UUID handle)
    {
        Entry& entry = m_Entries[handle];
        entry.ForceRender = true;
        entry.Ready = false;
        Enqueue(handle, entry);
    }

    void ThumbnailCache::Update()
    {
        PollDiskLoads();
        AdvanceJob();
        ProcessQueue();
    }

    void ThumbnailCache::Check(const UUID handle, Entry& entry)
    {
        AssetMetadata metadata;
        if (!AssetRegistry::TryGetMetadata(handle, metadata) || !Supports(metadata.Type))
        {
            entry.Texture = nullptr;
            entry.Ready = true;
            return;
        }

        if (const u64 stamp = ComputeStamp(metadata); stamp != entry.Stamp)
        {
            entry.Stamp = stamp;
            entry.Ready = false;
            entry.MissingOnDisk = false;
        }

        if (metadata.Type != AssetType::Material) return;

        if (const std::optional<UUID> model = PreviewScene::FindModel(metadata);
            model && !AssetManager::IsModelLoaded(*model)) return;

        const u64 revision = AssetManager::Load<MaterialAsset>(handle)->GetRevision();
        if (entry.MaterialRevision && *entry.MaterialRevision != revision)
        {
            entry.ForceRender = true;
            entry.Ready = false;
        }
        entry.MaterialRevision = revision;
    }

    void ThumbnailCache::Enqueue(const UUID handle, Entry& entry)
    {
        if (entry.Queued) return;

        entry.Queued = true;
        m_Queue.push_back(handle);
    }

    void ThumbnailCache::PollDiskLoads()
    {
        std::erase_if(m_DiskLoads, [this](DiskLoad& load)
        {
            if (load.Image.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
                return false;

            const Result<DecodedImage> image = load.Image.get();

            const auto it = m_Entries.find(load.Handle);
            if (it == m_Entries.end()) return true;

            Entry& entry = it->second;
            entry.Queued = false;

            if (entry.Stamp != load.Stamp || entry.ForceRender) return true;

            if (image && HasThumbnailSize(*image))
            {
                entry.Texture = CreateTexture(image->Pixels);
                entry.Ready = true;
            } else
            {
                entry.MissingOnDisk = true;
                Enqueue(load.Handle, entry);
            }
            return true;
        });
    }

    void ThumbnailCache::AdvanceJob()
    {
        if (!m_Job) return;

        if (!m_Job->Readback)
        {
            if (m_Job->Preview->IsReady() || ImGui::GetTime() - m_Job->StartedAt >= MaxTextureWait)
                RenderJob();
            return;
        }

        if (m_Job->Readback->IsReady())
            FinishJob();
    }

    void ThumbnailCache::ProcessQueue()
    {
        const i32 frame = ImGui::GetFrameCount();

        for (usize remaining = m_Queue.size(); remaining > 0; --remaining)
        {
            const UUID handle = m_Queue.front();
            m_Queue.pop_front();

            const auto it = m_Entries.find(handle);
            if (it == m_Entries.end()) continue;

            Entry& entry = it->second;

            if (entry.Ready || entry.RequestedFrame < frame - 1)
            {
                entry.Queued = false;
                continue;
            }

            if (!entry.ForceRender && !entry.MissingOnDisk)
            {
                if (m_DiskLoads.size() < MaxDiskLoads)
                    StartDiskLoad(handle, entry);
                else
                    m_Queue.push_back(handle);
                continue;
            }

            if (m_Job)
                m_Queue.push_back(handle);
            else
                StartJob(handle, entry);
        }
    }

    void ThumbnailCache::StartDiskLoad(const UUID handle, Entry& entry)
    {
        const fs::path file = GetFile(GetDirectory(), handle, entry.Stamp);

        m_DiskLoads.push_back({
            .Handle = handle,
            .Stamp  = entry.Stamp,
            .Image  = JobSystem::Submit([file]() -> Result<DecodedImage>
            {
                std::error_code error;
                if (!fs::exists(file, error))
                    return Unexpected("no thumbnail on disk");

                return DecodeImage(file);
            })
        });
    }

    void ThumbnailCache::StartJob(const UUID handle, Entry& entry)
    {
        AssetMetadata metadata;
        const bool known = AssetRegistry::TryGetMetadata(handle, metadata);

        if (known)
        {
            if (const std::optional<UUID> model = PreviewScene::FindModel(metadata);
                model && !AssetManager::IsModelLoaded(*model))
            {
                AssetManager::PrefetchModel(*model);
                m_Queue.push_back(handle);
                return;
            }
        }

        entry.ForceRender = false;

        Result<Scope<PreviewScene>> preview = Unexpected("the asset is missing");
        if (known)
            preview = PreviewScene::Create(metadata);

        if (!preview || (*preview)->IsEmpty())
        {
            entry.Texture = nullptr;
            entry.Ready = true;
            entry.Queued = false;
            return;
        }

        m_Job = Job{
            .Handle    = handle,
            .Stamp     = entry.Stamp,
            .Preview   = std::move(*preview),
            .StartedAt = ImGui::GetTime()
        };

        if (m_Job->Preview->IsReady())
            RenderJob();
    }

    void ThumbnailCache::RenderJob()
    {
        if (!m_Renderer)
            m_Renderer = MakeScope<ThumbnailRenderer>(Size);

        PerspectiveCamera camera(PreviewScene::FieldOfView, 1.0f, 0.1f, 100.0f);
        m_Job->Preview->PlaceCamera(camera, PreviewScene::DefaultYaw, PreviewScene::DefaultPitch, 1.0f, 1.0f);

        Scene& scene = m_Job->Preview->GetScene();

        SceneRenderer sceneRenderer;
        m_Job->Readback = m_Renderer->Render(
            [&](MeshRenderer& meshes) { sceneRenderer.PrepareRendering(scene, meshes, camera); },
            [&](MeshRenderer& meshes) { sceneRenderer.RenderMeshes(scene, meshes, camera, false); });
    }

    void ThumbnailCache::FinishJob()
    {
        const Job job = std::move(*m_Job);
        m_Job.reset();

        std::vector<std::byte> pixels = job.Readback->GetPixels();

        const auto it = m_Entries.find(job.Handle);
        if (it == m_Entries.end()) return;

        Entry& entry = it->second;
        entry.Queued = false;

        if (job.Stamp != entry.Stamp || entry.ForceRender) return;

        entry.Texture = CreateTexture(pixels);
        entry.Ready = true;

        SaveInBackground(GetDirectory(), job.Handle, job.Stamp, std::move(pixels));
    }

    void ThumbnailCache::SaveInBackground(const fs::path& directory, const UUID handle, const u64 stamp,
                                          std::vector<std::byte> pixels)
    {
        JobSystem::Submit([directory, handle, stamp, pixels = std::move(pixels)]
        {
            const fs::path file = GetFile(directory, handle, stamp);

            std::error_code error;
            fs::create_directories(directory, error);

            const std::string prefix = std::format("{:016x}_", static_cast<u64>(handle));
            for (auto it = fs::directory_iterator(directory, error); !error && it != fs::directory_iterator();
                 it.increment(error))
            {
                if (it->path() != file && ToUtf8(it->path().filename()).starts_with(prefix))
                {
                    std::error_code ignored;
                    fs::remove(it->path(), ignored);
                }
            }

            const Result<std::vector<std::byte>> png = EncodePng(Size, Size, pixels);
            if (!png)
            {
                APP_WARN("Cannot encode a thumbnail: {}", png.error());
                return;
            }

            if (const Result<> written = WriteFileAtomic(file, *png); !written)
                APP_WARN("Cannot save a thumbnail: {}", written.error());
        });
    }

    fs::path ThumbnailCache::GetDirectory()
    {
        return GetStateDirectory() / "Cache" / "Thumbnails";
    }

    fs::path ThumbnailCache::GetFile(const fs::path& directory, const UUID handle, const u64 stamp)
    {
        return directory / std::format("{:016x}_{:016x}.png", static_cast<u64>(handle), stamp);
    }
}
