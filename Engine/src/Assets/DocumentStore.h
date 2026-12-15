#pragma once

#include "Assets/AssetStore.h"
#include "Assets/DocumentAssetTraits.h"

#include "Engine/Assets/AssetRegistry.h"
#include "Engine/Core/Core.h"
#include "Engine/Core/FileSystem.h"
#include "Engine/Core/Log.h"
#include "Engine/Core/Utf8.h"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <system_error>
#include <unordered_map>
#include <utility>

namespace ByteForge
{
    template<typename TAsset>
    class DocumentStore final : public AssetStore
    {
        static_assert(CompleteDocumentAssetTraits<TAsset>,
                      "DocumentAssetTraits<TAsset> is missing or lacks Type, Name, "
                      "Parse or Serialize, or TAsset has no DataType");

        using Traits = DocumentAssetTraits<TAsset>;
        using Data = typename TAsset::DataType;

    public:
        [[nodiscard]] Ref<TAsset> Load(const UUID handle)
        {
            if (const auto it = m_Assets.find(handle); it != m_Assets.end())
                return it->second;

            Data data{};

            AssetMetadata metadata;
            if (!AssetRegistry::TryGetMetadata(handle, metadata) || metadata.Type != Traits::Type)
                CORE_ERROR("AssetManager: {} is not a known {}", static_cast<u64>(handle), Traits::Name);
            else if (Result<Data> read = Read(handle, metadata))
                data = std::move(*read);
            else
                CORE_ERROR("AssetManager: cannot load '{}': {}", ToGenericUtf8(metadata.Path), read.error());

            auto asset = MakeRef<TAsset>(handle, std::move(data));
            m_Assets.emplace(handle, asset);
            ResolveDependencies(*asset);
            return asset;
        }

        void Set(const UUID handle, Data data)
        {
            const Ref<TAsset> asset = Load(handle);
            asset->SetData(std::move(data));
            ResolveDependencies(*asset);
        }

        bool Save(const UUID handle) const
        {
            const auto it = m_Assets.find(handle);
            AssetMetadata metadata;
            if (it == m_Assets.end() || !AssetRegistry::TryGetMetadata(handle, metadata))
                return false;

            if (const Result<> written = Write(AssetRegistry::GetAssetRoot() / metadata.Path, it->second->GetData());
                !written)
            {
                CORE_ERROR("AssetManager: cannot save '{}': {}", ToGenericUtf8(metadata.Path), written.error());
                return false;
            }

            return true;
        }

        [[nodiscard]] static Result<UUID> Create(const fs::path& relativePath)
        {
            const fs::path path = AssetRegistry::GetAssetRoot() / relativePath;

            std::error_code error;
            if (fs::exists(path, error))
                return Unexpected("'{}' already exists", ToGenericUtf8(relativePath));

            if (const Result<> written = Write(path, NewDocument()); !written)
                return Unexpected(written.error());

            return AssetRegistry::Import(relativePath);
        }

        [[nodiscard]] bool Contains(const UUID handle) const override { return m_Assets.contains(handle); }

        void Reload(const UUID handle, const AssetMetadata& metadata) override
        {
            const auto it = m_Assets.find(handle);
            if (it == m_Assets.end()) return;

            if (Result<Data> read = Read(handle, metadata))
            {
                it->second->SetData(std::move(*read));
                ResolveDependencies(*it->second);
            } else
                CORE_ERROR("AssetManager: cannot reload '{}': {}", ToGenericUtf8(metadata.Path), read.error());
        }

        void Clear() override { m_Assets.clear(); }

    private:
        [[nodiscard]] static Result<Data> Read(const UUID handle, const AssetMetadata& metadata)
        {
            if constexpr (requires { { Traits::ReadSubAsset(metadata) } -> std::convertible_to<Data>; })
            {
                if (metadata.IsSubAsset())
                    return Traits::ReadSubAsset(metadata);
            }

            const Result<nlohmann::json> json = AssetRegistry::ReadJson(handle);
            if (!json)
                return Unexpected(json.error());

            try
            {
                return Traits::Parse(*json);
            } catch (const nlohmann::json::exception& e)
            {
                return Unexpected(e.what());
            }
        }

        [[nodiscard]] static Result<> Write(const fs::path& path, const Data& data)
        {
            if constexpr (requires { { Traits::Validate(data) } -> std::same_as<Result<>>; })
            {
                if (Result<> valid = Traits::Validate(data); !valid)
                    return valid;
            }

            return WriteJsonFile(path, Traits::Serialize(data));
        }

        [[nodiscard]] static Data NewDocument()
        {
            if constexpr (requires { { Traits::NewDocument() } -> std::convertible_to<Data>; })
                return Traits::NewDocument();
            else
                return Data{};
        }

        static void ResolveDependencies(TAsset& asset)
        {
            if constexpr (requires { asset.ResolveDependencies(); })
                asset.ResolveDependencies();
        }

    private:
        std::unordered_map<UUID, Ref<TAsset>> m_Assets;
    };
}
