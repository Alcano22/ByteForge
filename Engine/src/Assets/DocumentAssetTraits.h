#pragma once

#include "Engine/Assets/AnimationClip.h"
#include "Engine/Assets/AnimatorController.h"
#include "Engine/Assets/InputActions.h"
#include "Engine/Assets/MaterialAsset.h"
#include "Engine/Assets/PhysicsMaterial2D.h"
#include "Engine/Assets/PhysicsMaterial3D.h"
#include "Engine/Assets/Tileset.h"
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

    template<>
    struct DocumentAssetTraits<PhysicsMaterial2DAsset>
    {
        using Data = PhysicsMaterial2D;

        static constexpr AssetType Type = AssetType::PhysicsMaterial2D;
        static constexpr std::string_view Name = "2D physics material";

        [[nodiscard]] static Result<Data> Parse(const nlohmann::json& json) { return ParsePhysicsMaterial2D(json); }
        [[nodiscard]] static nlohmann::json Serialize(const Data& data) { return SerializePhysicsMaterial2D(data); }
    };

    template<>
    struct DocumentAssetTraits<PhysicsMaterial3DAsset>
    {
        using Data = PhysicsMaterial3D;

        static constexpr AssetType Type = AssetType::PhysicsMaterial3D;
        static constexpr std::string_view Name = "3D physics material";

        [[nodiscard]] static Result<Data> Parse(const nlohmann::json& json) { return ParsePhysicsMaterial3D(json); }
        [[nodiscard]] static nlohmann::json Serialize(const Data& data) { return SerializePhysicsMaterial3D(data); }
    };

    template<>
    struct DocumentAssetTraits<AnimatorControllerAsset>
    {
        using Data = AnimatorControllerData;

        static constexpr AssetType Type = AssetType::AnimatorController;
        static constexpr std::string_view Name = "animator controller";

        [[nodiscard]] static Result<Data> Parse(const nlohmann::json& json) { return ParseAnimatorController(json); }
        [[nodiscard]] static nlohmann::json Serialize(const Data& data) { return SerializeAnimatorController(data); }
    };

    template<>
    struct DocumentAssetTraits<InputActionsAsset>
    {
        using Data = InputActionsData;

        static constexpr AssetType Type = AssetType::InputActions;
        static constexpr std::string_view Name = "input actions asset";

        [[nodiscard]] static Result<Data> Parse(const nlohmann::json& json) { return ParseInputActions(json); }
        [[nodiscard]] static nlohmann::json Serialize(const Data& data) { return SerializeInputActions(data); }

        [[nodiscard]] static Result<> Validate(const Data& data) { return ValidateInputActions(data); }
        [[nodiscard]] static Data NewDocument() { return MakeDefaultInputActions(); }
    };

    template<>
    struct DocumentAssetTraits<MaterialAsset>
    {
        using Data = MaterialData;

        static constexpr AssetType Type = AssetType::Material;
        static constexpr std::string_view Name = "material";

        [[nodiscard]] static Result<Data> Parse(const nlohmann::json& json) { return ParseMaterial(json); }
        [[nodiscard]] static nlohmann::json Serialize(const Data& data) { return SerializeMaterial(data); }

        [[nodiscard]] static Data ReadSubAsset(const AssetMetadata& metadata);
    };

    template<>
    struct DocumentAssetTraits<TilesetAsset>
    {
        using Data = TilesetData;

        static constexpr AssetType Type = AssetType::Tileset;
        static constexpr std::string_view Name = "tileset";

        [[nodiscard]] static Result<Data> Parse(const nlohmann::json& json) { return ParseTileset(json); }
        [[nodiscard]] static nlohmann::json Serialize(const Data& data) { return SerializeTileset(data); }

        [[nodiscard]] static Result<> Validate(const Data& data) { return ValidateTileset(data); }
    };
}
