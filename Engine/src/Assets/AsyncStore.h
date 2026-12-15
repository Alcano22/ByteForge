#pragma once

#include "Assets/AssetStore.h"

#include "Engine/Assets/TextureAsset.h"
#include "Engine/Core/Core.h"
#include "Engine/Core/Error.h"
#include "Engine/Core/JobSystem.h"
#include "Engine/Core/Log.h"

#include <chrono>
#include <exception>
#include <functional>
#include <future>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace ByteForge
{
    template<typename TDecoded>
    using AsyncJob = std::move_only_function<Result<TDecoded>()>;

    template<typename TAsset>
    struct AsyncAssetTraits;

    template<typename TAsset>
    class AsyncStore final : public AssetStore
    {
        using Traits = AsyncAssetTraits<TAsset>;
        using Decoded = typename Traits::Decoded;

    public:
        [[nodiscard]] Ref<TAsset> Load(const UUID handle)
        {
            if (const auto it = m_Assets.find(handle); it != m_Assets.end())
                return it->second;

            Ref<TAsset> asset = Traits::CreatePlaceholder(handle);
            m_Assets.emplace(handle, asset);
            Request(handle, *asset);
            return asset;
        }

        [[nodiscard]] bool Contains(const UUID handle) const override { return m_Assets.contains(handle); }

        void Reload(const UUID handle, const AssetMetadata&) override
        {
            if (const auto it = m_Assets.find(handle); it != m_Assets.end())
                Request(handle, *it->second);
        }

        void Update() override
        {
            for (auto it = m_Pending.begin(); it != m_Pending.end();)
            {
                if (it->second.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
                {
                    ++it;
                    continue;
                }

                const UUID handle = it->first;
                Result<Decoded> decoded = it->second.get();
                it = m_Pending.erase(it);

                Complete(handle, *m_Assets.at(handle), std::move(decoded));
            }
        }

        void Clear() override
        {
            m_Pending.clear();
            m_Assets.clear();
        }

    private:
        void Request(const UUID handle, TAsset& asset)
        {
            Result<AsyncJob<Decoded>> job = Traits::PrepareJob(handle);
            if (!job)
            {
                CORE_ERROR("AssetManager: {}", job.error());
                asset.m_State = AssetLoadState::Failed;
                return;
            }

            m_Pending.insert_or_assign(handle, JobSystem::Submit(std::move(*job)));
        }

        static void Complete(const UUID handle, TAsset& asset, Result<Decoded> decoded)
        {
            try
            {
                if (!decoded)
                    throw Error(decoded.error());

                Traits::Finish(asset, std::move(*decoded));
                asset.m_State = AssetLoadState::Loaded;
            } catch (const std::exception& e)
            {
                CORE_ERROR("AssetManager: failed to load {} {}: {}", Traits::Name, static_cast<u64>(handle), e.what());

                if (asset.m_State != AssetLoadState::Loaded)
                    asset.m_State = AssetLoadState::Failed;
            }

            if constexpr (requires { Traits::OnSettled(asset); })
                Traits::OnSettled(asset);
        }

    private:
        std::unordered_map<UUID, Ref<TAsset>> m_Assets;
        std::unordered_map<UUID, std::future<Result<Decoded>>> m_Pending;
    };
}
