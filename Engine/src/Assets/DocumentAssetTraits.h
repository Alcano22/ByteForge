#pragma once

#include "Engine/Assets/AnimationClip.h"
#include "Engine/Assets/AssetMetadata.h"
#include "Engine/Assets/AssetType.h"
#include "Engine/Core/Core.h"

#include <nlohmann/json.hpp>

#include <concepts>
#include <string_view>

namespace ByteForge
{
    template<typename TAsset>
    struct DocumentAssetTraits;

    template<typename TAsset>
    concept DocumentAsset = requires(const typename DocumentAssetTraits<TAsset>::Data& data,
                                     const nlohmann::json& json)
    {
        { DocumentAssetTraits<TAsset>::Type            } -> std::convertible_to<AssetType>;
        { DocumentAssetTraits<TAsset>::Name            } -> std::convertible_to<std::string_view>;
        { DocumentAssetTraits<TAsset>::Parse(json)     } -> std::same_as<Result<typename DocumentAssetTraits<TAsset>::Data>>;
        { DocumentAssetTraits<TAsset>::Serialize(data) } -> std::same_as<nlohmann::json>;
    };

    template<>
    struct DocumentAssetTraits<AnimationClipAsset>
    {
        using Data = AnimationClipData;

        static constexpr AssetType Type = AssetType::AnimationClip;
        static constexpr std::string_view Name = "animation clip";

        [[nodiscard]] static Result<Data> Parse(const nlohmann::json& json) { return ParseAnimationClip(json); }
        [[nodiscard]] static nlohmann::json Serialize(const Data& data) { return SerializeAnimationClip(data); }
    };
}
