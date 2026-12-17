#pragma once

#include "Engine/Core/Core.h"

#include <cstdint>
#include <string>

namespace ByteForge
{
    enum class AssetType : u8
    {
        None = 0,
        Texture2D,
        Script,
        Scene,
        PhysicsMaterial2D,
        AudioClip,
        ScriptGraph,
        Prefab,
        AnimationClip,
        AnimatorController,
        Font,
        InputActions,
        Material,
        Sprite,
        Tileset,
        Model,
        Mesh,
        Shader,
        EnvironmentMap,
        PhysicsMaterial3D,
        ParticleSystem,
        RenderPipeline
    };

    BYTEFORGE_API const char* AssetTypeToString(AssetType type);
    BYTEFORGE_API AssetType AssetTypeFromString(const std::string& value);
    BYTEFORGE_API AssetType AssetTypeFromExtension(const std::string& extension);
}
