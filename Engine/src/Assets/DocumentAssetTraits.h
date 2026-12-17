#pragma once

#include "Engine/Assets/AnimationClip.h"
#include "Engine/Assets/AnimatorController.h"
#include "Engine/Assets/InputActions.h"
#include "Engine/Assets/MaterialAsset.h"
#include "Engine/Assets/PhysicsMaterial2D.h"
#include "Engine/Assets/PhysicsMaterial3D.h"
#include "Engine/Assets/ParticleSystem.h"
#include "Engine/Assets/RenderPipeline.h"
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
    concept CompleteDocumentAssetTraits = requires(const typename TAsset::DataType& data, const nlohmann::json& json)
    {
        { DocumentAssetTraits<TAsset>::Type            } -> std::convertible_to<AssetType>;
        { DocumentAssetTraits<TAsset>::Name            } -> std::convertible_to<std::string_view>;
        { DocumentAssetTraits<TAsset>::Parse(json)     } -> std::same_as<Result<typename TAsset::DataType>>;
        { DocumentAssetTraits<TAsset>::Serialize(data) } -> std::same_as<nlohmann::json>;
    };

    template<>
    struct DocumentAssetTraits<PhysicsMaterial2DAsset>
    {
        static constexpr AssetType Type = AssetType::PhysicsMaterial2D;
        static constexpr std::string_view Name = "2D physics material";

        [[nodiscard]] static Result<PhysicsMaterial2D> Parse(const nlohmann::json& json) { return ParsePhysicsMaterial2D(json); }
        [[nodiscard]] static nlohmann::json Serialize(const PhysicsMaterial2D& data) { return SerializePhysicsMaterial2D(data); }
    };

    template<>
    struct DocumentAssetTraits<PhysicsMaterial3DAsset>
    {
        static constexpr AssetType Type = AssetType::PhysicsMaterial3D;
        static constexpr std::string_view Name = "3D physics material";

        [[nodiscard]] static Result<PhysicsMaterial3D> Parse(const nlohmann::json& json) { return ParsePhysicsMaterial3D(json); }
        [[nodiscard]] static nlohmann::json Serialize(const PhysicsMaterial3D& data) { return SerializePhysicsMaterial3D(data); }
    };

    template<>
    struct DocumentAssetTraits<AnimationClipAsset>
    {
        static constexpr AssetType Type = AssetType::AnimationClip;
        static constexpr std::string_view Name = "animation clip";

        [[nodiscard]] static Result<AnimationClipData> Parse(const nlohmann::json& json) { return ParseAnimationClip(json); }
        [[nodiscard]] static nlohmann::json Serialize(const AnimationClipData& data) { return SerializeAnimationClip(data); }
    };

    template<>
    struct DocumentAssetTraits<AnimatorControllerAsset>
    {
        static constexpr AssetType Type = AssetType::AnimatorController;
        static constexpr std::string_view Name = "animator controller";

        [[nodiscard]] static Result<AnimatorControllerData> Parse(const nlohmann::json& json) { return ParseAnimatorController(json); }
        [[nodiscard]] static nlohmann::json Serialize(const AnimatorControllerData& data) { return SerializeAnimatorController(data); }
    };

    template<>
    struct DocumentAssetTraits<InputActionsAsset>
    {
        static constexpr AssetType Type = AssetType::InputActions;
        static constexpr std::string_view Name = "input actions asset";

        [[nodiscard]] static Result<InputActionsData> Parse(const nlohmann::json& json) { return ParseInputActions(json); }
        [[nodiscard]] static nlohmann::json Serialize(const InputActionsData& data) { return SerializeInputActions(data); }

        [[nodiscard]] static Result<> Validate(const InputActionsData& data) { return ValidateInputActions(data); }
        [[nodiscard]] static InputActionsData NewDocument() { return MakeDefaultInputActions(); }
    };

    template<>
    struct DocumentAssetTraits<MaterialAsset>
    {
        static constexpr AssetType Type = AssetType::Material;
        static constexpr std::string_view Name = "material";

        [[nodiscard]] static Result<MaterialData> Parse(const nlohmann::json& json) { return ParseMaterial(json); }
        [[nodiscard]] static nlohmann::json Serialize(const MaterialData& data) { return SerializeMaterial(data); }

        [[nodiscard]] static MaterialData ReadSubAsset(const AssetMetadata& metadata);
    };

    template<>
    struct DocumentAssetTraits<TilesetAsset>
    {
        static constexpr AssetType Type = AssetType::Tileset;
        static constexpr std::string_view Name = "tileset";

        [[nodiscard]] static Result<TilesetData> Parse(const nlohmann::json& json) { return ParseTileset(json); }
        [[nodiscard]] static nlohmann::json Serialize(const TilesetData& data) { return SerializeTileset(data); }

        [[nodiscard]] static Result<> Validate(const TilesetData& data) { return ValidateTileset(data); }
    };

    template<>
    struct DocumentAssetTraits<ParticleSystemAsset>
    {
        static constexpr AssetType Type = AssetType::ParticleSystem;
        static constexpr std::string_view Name = "particle system";

        [[nodiscard]] static Result<ParticleSystemData> Parse(const nlohmann::json& json) { return ParseParticleSystem(json); }
        [[nodiscard]] static nlohmann::json Serialize(const ParticleSystemData& data) { return SerializeParticleSystem(data); }
    };

    template<>
    struct DocumentAssetTraits<RenderPipelineAsset>
    {
        static constexpr AssetType Type = AssetType::RenderPipeline;
        static constexpr std::string_view Name = "render pipeline";

        [[nodiscard]] static Result<RenderPipelineData> Parse(const nlohmann::json& json) { return ParseRenderPipeline(json); }
        [[nodiscard]] static nlohmann::json Serialize(const RenderPipelineData& data) { return SerializeRenderPipeline(data); }
    };
}
