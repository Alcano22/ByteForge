#pragma once

#include "Editor/Previews/AudioClipPreview.h"
#include "Editor/Previews/TexturePreview.h"
#include "Editor/Previews/MeshPreview.h"

#include <Engine/Assets/AssetMetadata.h>

namespace ByteForge
{
    class AssetPreviewArea
    {
    public:
        [[nodiscard]] static bool Supports(const AssetMetadata& metadata);

        void Draw(const AssetMetadata& metadata);
        void OnUpdate();
        void Close();

    private:
        void DrawTexture(const AssetMetadata& metadata);
        void DrawSprite(const AssetMetadata& metadata);
        void DrawFont(const AssetMetadata& metadata);
        void DrawEnvironmentMap(const AssetMetadata& metadata);

    private:
        TexturePreview m_Texture;
        AudioClipPreview m_Audio;
        MeshPreview m_Mesh;
        i32 m_DrawnFrame = -1;
    };
}
