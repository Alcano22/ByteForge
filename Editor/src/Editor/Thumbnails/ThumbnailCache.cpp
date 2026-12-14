#include "Editor/Thumbnails/ThumbnailCache.h"
#include "Editor/EditorPaths.h"

#include <Engine/Assets/AssetManager.h>
#include <Engine/Assets/AssetRegistry.h>
#include <Engine/Core/FileSystem.h>
#include <Engine/Core/Log.h>
#include <Engine/Core/Utf8.h>
#include <Engine/Renderer/ImageDecoder.h>
#include <Engine/Renderer/ImageEncoder.h>
#include <Engine/Renderer/PerspectiveCamera.h>

#include <imgui.h>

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

        constexpr f64 RecheckInterval  = 1.0;
        constexpr f64 MaxTextureWait   = 10.0;
        constexpr u32 MaxLoadsPerFrame = 8;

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
        if (m_Job)
        {
            if (m_Job->Rendered)
                FinishJob();
            else if (m_Job->Preview->IsReady() || ImGui::GetTime() - m_Job->StartedAt >= MaxTextureWait)
            {
                RenderJob();
                return;
            }
        }

        const i32 frame = ImGui::GetFrameCount();
        u32 work = 0;

        while (!m_Queue.empty() && work < MaxLoadsPerFrame)
        {
            const UUID handle = m_Queue.front();
            const auto it = m_Entries.find(handle);
            if (it == m_Entries.end())
            {
                m_Queue.pop_front();
                continue;
            }

            Entry& entry = it->second;

            if (entry.Ready || entry.RequestedFrame < frame - 1)
            {
                entry.Queued = false;
                m_Queue.pop_front();
                continue;
            }

            if (!entry.ForceRender && LoadFromDisk(handle, entry))
            {
                entry.Queued = false;
                m_Queue.pop_front();
                ++work;
                continue;
            }

            if (m_Job) break;

            m_Queue.pop_front();
            StartJob(handle, entry);
            ++work;
        }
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
        }

        if (metadata.Type == AssetType::Material)
        {
            const u64 revision = AssetManager::LoadMaterial(handle)->GetRevision();
            if (entry.MaterialRevision && *entry.MaterialRevision != revision)
            {
                entry.ForceRender = true;
                entry.Ready = false;
            }
            entry.MaterialRevision = revision;
        }
    }

    void ThumbnailCache::Enqueue(const UUID handle, Entry& entry)
    {
        if (entry.Queued) return;

        entry.Queued = true;
        m_Queue.push_back(handle);
    }

    bool ThumbnailCache::LoadFromDisk(const UUID handle, Entry& entry) const
    {
        const fs::path file = GetFile(handle, entry.Stamp);

        std::error_code error;
        if (!fs::exists(file, error)) return false;

        const Result<DecodedImage> image = DecodeImage(file);
        if (!image || image->Width != Size || image->Height != Size ||
            image->Pixels.size() != static_cast<usize>(Size) * Size * 4) return false;

        entry.Texture = CreateTexture(image->Pixels);
        entry.Ready = true;
        return true;
    }

    void ThumbnailCache::StartJob(const UUID handle, Entry& entry)
    {
        entry.ForceRender = false;

        AssetMetadata metadata;
        Result<Scope<PreviewScene>> preview = Unexpected("the asset is missing");
        if (AssetRegistry::TryGetMetadata(handle, metadata))
            preview = PreviewScene::Create(metadata);

        if (!preview || (*preview)->IsEmpty())
        {
            entry.Texture = nullptr;
            entry.Ready = true;
            entry.Queued = false;
            return;
        }

        entry.Queued = true;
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
        m_Renderer->Render(
            [&](MeshRenderer& meshes) { scene.PrepareRendering(meshes, camera); },
            [&](MeshRenderer& meshes) { scene.RenderMeshes(meshes, camera, false); });

        m_Job->Rendered = true;
    }

    void ThumbnailCache::FinishJob()
    {
        const Job job = std::move(*m_Job);
        m_Job.reset();

        const std::vector<std::byte> pixels = m_Renderer->ReadPixels();

        const auto it = m_Entries.find(job.Handle);
        if (it == m_Entries.end()) return;

        Entry& entry = it->second;
        entry.Queued = false;

        if (job.Stamp != entry.Stamp || entry.ForceRender) return;

        entry.Texture = CreateTexture(pixels);
        entry.Ready = true;
        Save(job.Handle, job.Stamp, pixels);
    }

    void ThumbnailCache::Save(const UUID handle, const u64 stamp, std::span<const std::byte> pixels)
    {
        const fs::path directory = GetDirectory();

        std::error_code error;
        fs::create_directories(directory, error);

        const std::string prefix = std::format("{:016x}_", static_cast<u64>(handle));
        for (auto it = fs::directory_iterator(directory, error); !error && it != fs::directory_iterator();
             it.increment(error))
        {
            if (ToUtf8(it->path().filename()).starts_with(prefix))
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

        if (const Result<> written = WriteFileAtomic(GetFile(handle, stamp), *png); !written)
            APP_WARN("Cannot save a thumbnail: {}", written.error());
    }

    fs::path ThumbnailCache::GetDirectory()
    {
        return GetStateDirectory() / "Cache" / "Thumbnails";
    }

    fs::path ThumbnailCache::GetFile(const UUID handle, const u64 stamp)
    {
        return GetDirectory() / std::format("{:016x}_{:016x}.png", static_cast<u64>(handle), stamp);
    }
}
