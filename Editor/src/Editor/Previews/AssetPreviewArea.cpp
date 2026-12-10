#include "Editor/Previews/AssetPreviewArea.h"
#include "Editor/EditorWidgets.h"

#include <Engine/Assets/AssetManager.h>

#include <imgui.h>

namespace ByteForge
{
    namespace
    {
        bool ShowLoadState(const AssetLoadState state)
        {
            switch (state)
            {
                case AssetLoadState::Loading:
                    ImGui::TextDisabled("Loading...");
                    return false;
                case AssetLoadState::Failed:
                    EditorUI::ErrorText("This asset could not be loaded, see the console");
                    return false;
                case AssetLoadState::Loaded:
                    return false;
            }
            return false;
        }
    }

    bool AssetPreviewArea::Supports(const AssetMetadata& metadata)
    {
        switch (metadata.Type)
        {
            case AssetType::Texture2D:
            case AssetType::Sprite:
            case AssetType::Font:
            case AssetType::EnvironmentMap:
            case AssetType::AudioClip:
            case AssetType::Model:
            case AssetType::Mesh:
            case AssetType::Material:
            case AssetType::Prefab:
                return true;
            default:
                return false;
        }
    }

    void AssetPreviewArea::Draw(const AssetMetadata& metadata)
    {
        m_DrawnFrame = ImGui::GetFrameCount();

        if (metadata.Type != AssetType::AudioClip)
            m_Audio.Close();

        switch (metadata.Type)
        {
            case AssetType::Texture2D:      DrawTexture(metadata);                break;
            case AssetType::Sprite:         DrawSprite(metadata);                 break;
            case AssetType::Font:           DrawFont(metadata);                   break;
            case AssetType::EnvironmentMap: DrawEnvironmentMap(metadata);         break;
            case AssetType::AudioClip:      m_Audio.Draw(metadata.Handle);        break;
            case AssetType::Model:          m_Mesh.DrawModel(metadata.Handle);    break;
            case AssetType::Mesh:           m_Mesh.DrawMesh(metadata.Handle);     break;
            case AssetType::Material:       m_Mesh.DrawMaterial(metadata.Handle); break;
            case AssetType::Prefab:         m_Mesh.DrawPrefab(metadata.Handle);   break;
            default:
        }
    }

    void AssetPreviewArea::OnUpdate()
    {
        if (m_DrawnFrame != ImGui::GetFrameCount())
            m_Audio.Close();

        m_Texture.OnUpdate();
        m_Mesh.OnUpdate();
    }

    void AssetPreviewArea::Close() { m_Audio.Close(); }

    void AssetPreviewArea::DrawTexture(const AssetMetadata& metadata)
    {
        const Ref<TextureAsset> asset = AssetManager::LoadTexture2D(metadata.Handle);
        if (!ShowLoadState(asset->GetState())) return;

        const auto* settings = metadata.GetSettings<TextureAssetSettings>();
        const bool normalMap = settings != nullptr && settings->Type == TextureType::NormalMap;

        m_Texture.Draw(metadata.Handle, {
            .Texture = asset->GetTexture(),
            .RawData = normalMap,
            .Format  = normalMap ? "Normal map, linear" : "sRGB color"
        });
    }

    void AssetPreviewArea::DrawSprite(const AssetMetadata& metadata)
    {
        const Ref<Sprite> sprite = AssetManager::LoadSprite(metadata.Handle);
        if (!ShowLoadState(sprite->GetTextureAsset()->GetState())) return;

        m_Texture.Draw(metadata.Handle, {
            .Texture = sprite->GetTexture(),
            .UVMin   = sprite->GetUVMin(),
            .UVMax   = sprite->GetUVMax(),
            .Format  = "sRGB color"
        });
    }

    void AssetPreviewArea::DrawFont(const AssetMetadata& metadata)
    {
        const Ref<FontAsset> asset = AssetManager::LoadFont(metadata.Handle);
        if (!ShowLoadState(asset->GetState())) return;

        m_Texture.Draw(metadata.Handle, {
            .Texture = asset->GetFont()->GetAtlas(),
            .RawData = true,
            .Format  = "MSDF atlas, linear"
        });
    }

    void AssetPreviewArea::DrawEnvironmentMap(const AssetMetadata& metadata)
    {
        const Ref<EnvironmentMapAsset> map = AssetManager::LoadEnvironmentMap(metadata.Handle);
        if (!ShowLoadState(map->GetState())) return;

        m_Texture.Draw(metadata.Handle, {
            .Texture       = map->GetTexture(),
            .Format        = "HDR, values above 1 show as white",
            .BytesPerPixel = 8
        });
    }
}
