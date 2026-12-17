#include "Editor/EditorIcons.h"
#include "Editor/EditorFonts.h"

#include <Engine/Core/FileSystem.h>
#include <Engine/Core/Log.h>
#include <Engine/Core/StringUtils.h>
#include <Engine/Scene/SceneSerializer.h>
#include <Engine/Assets/Tileset.h>
#include <Engine/Assets/PhysicsMaterial2D.h>
#include <Engine/Assets/PhysicsMaterial3D.h>
#include <Engine/Assets/ParticleSystem.h>
#include <Engine/Assets/RenderPipeline.h>

#include <lunasvg.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <exception>
#include <format>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ByteForge
{
    namespace
    {
        constexpr usize IconCount = static_cast<usize>(EditorIcon::Count);

        constexpr i32 SvgResolution = 256;

        constexpr std::string_view SvgStyleSheet = "svg { color: #ffffff; }";

        constexpr char32_t FirstCodepoint = 0xE800;

        constexpr std::array<std::string_view, IconCount> IconFiles{
            "folder.svg",
            "file_generic.svg", "file_script.svg", "file_data.svg", "file_font.svg", "file_audio.svg",
            "file_scene.svg", "file_physics_material.svg", "file_script_graph.svg", "file_animation_clip.svg",
            "file_animator_controller.svg", "file_input_actions.svg", "file_material.svg", "file_tileset.svg",
            "file_texture.svg", "file_shader.svg", "file_environment_map.svg", "file_prefab.svg", "file_model.svg",
            "file_particle_system.svg", "file_render_pipeline.svg",
            "player_play.svg", "player_pause.svg", "player_step.svg", "player_stop.svg",
            "tool_move.svg", "tool_rotate.svg", "tool_scale.svg",
            "component_transform.svg", "component_sprite.svg", "component_rigidbody_2d.svg",
            "component_box_collider_2d.svg", "component_circle_collider.svg", "component_audio_source.svg",
            "component_audio_listener.svg", "component_camera.svg", "component_light_2d.svg",
            "component_mesh_renderer.svg", "component_light_3d.svg", "component_rigidbody_3d.svg",
            "component_box_collider_3d.svg", "component_sphere_collider.svg", "component_capsule_collider.svg",
            "component_convex_collider.svg", "component_mesh_collider.svg", "component_character_controller.svg",
            "component_tilemap.svg", "component_tilemap_collider.svg", "component_animator.svg",
            "component_canvas.svg", "component_image.svg", "component_button.svg", "component_text.svg",
            "component_particle_emitter.svg"
        };

        constexpr TextureSettings IconSettings{
            .Format       = ImageFormat::RGBA8_SRGB,
            .Filter       = TextureFilter::Linear,
            .Wrap         = TextureWrap::ClampToEdge,
            .GenerateMips = true
        };

        constexpr auto GlyphStrings = []
        {
            std::array<std::array<char, 4>, IconCount> strings{};
            for (usize i = 0; i < IconCount; ++i)
            {
                const char32_t codepoint = FirstCodepoint + static_cast<char32_t>(i);
                strings[i] = {
                    static_cast<char>(0xE0 | (codepoint >> 12)),
                    static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)),
                    static_cast<char>(0x80 | (codepoint & 0x3F)),
                    '\0'
                };
            }
            return strings;
        }();

        std::unique_ptr<lunasvg::Document> ParseSvg(const fs::path& path)
        {
            const Result<std::vector<std::byte>> data = ReadBinaryFile(path);
            if (!data)
                throw Error("Failed to read SVG: {}", data.error());

            std::unique_ptr<lunasvg::Document> document = lunasvg::Document::loadFromData(
                reinterpret_cast<const char*>(data->data()), data->size());
            if (!document)
                throw Error("Failed to parse SVG '{}'", ToUtf8(path));

            document->applyStyleSheet(std::string(SvgStyleSheet));
            return document;
        }

        Ref<Texture2D> RasterizeSvg(const lunasvg::Document& document, const fs::path& path)
        {
            lunasvg::Bitmap bitmap = document.renderToBitmap(SvgResolution, SvgResolution);
            if (bitmap.isNull())
                throw Error("Failed to render SVG '{}'", ToUtf8(path));

            bitmap.convertToRGBA();

            const auto width = static_cast<u32>(bitmap.width());
            const auto height = static_cast<u32>(bitmap.height());
            const usize rowSize = static_cast<usize>(width) * 4;

            std::vector<std::byte> pixels(rowSize * height);
            for (u32 row = 0; row < height; ++row)
            {
                std::memcpy(pixels.data() + row * rowSize,
                            bitmap.data() + static_cast<usize>(row) * static_cast<usize>(bitmap.stride()),
                            rowSize);
            }

            return Texture2D::Create(width, height, pixels, IconSettings);
        }

        Ref<Texture2D> CreatePlaceholder()
        {
            constexpr std::array<std::byte, 4> magenta{ std::byte{ 255 }, std::byte{ 0 },
                                                        std::byte{ 255 }, std::byte{ 255 } };
            return Texture2D::Create(1, 1, magenta, { .Filter = TextureFilter::Nearest, .GenerateMips = false });
        }
    }

    void EditorIcons::Load(const fs::path& directory)
    {
        Ref<Texture2D> placeholder;

        for (usize i = 0; i < IconCount; ++i)
        {
            const fs::path path = directory / IconFiles[i];

            try
            {
                if (path.extension() == ".svg")
                {
                    std::unique_ptr<lunasvg::Document> document = ParseSvg(path);
                    m_Icons[i] = RasterizeSvg(*document, path);
                    m_Font.Add(GetCodepoint(static_cast<EditorIcon>(i)), std::move(document));
                } else
                    m_Icons[i] = Texture2D::Load(path, IconSettings);
            } catch (const std::exception& e)
            {
                APP_ERROR("EditorIcons: {}", e.what());

                if (!placeholder)
                    placeholder = CreatePlaceholder();
                m_Icons[i] = placeholder;
            }
        }
    }

    const Ref<Texture2D>& EditorIcons::Get(const EditorIcon icon) const
    {
        const Ref<Texture2D>& texture = m_Icons.at(static_cast<usize>(icon));
        if (!texture)
            throw LogicError("EditorIcons::Get: icons are not loaded, call Load first");

        return texture;
    }

    EditorIcon EditorIcons::ForFile(const fs::path& path)
    {
        static const std::unordered_map<std::string_view, EditorIcon> icons{
            { ".cs",                      EditorIcon::FileScript             },

            { ".json",                    EditorIcon::FileData               },
            { ".xml",                     EditorIcon::FileData               },
            { ".yaml",                    EditorIcon::FileData               },
            { ".yml",                     EditorIcon::FileData               },
            { ".toml",                    EditorIcon::FileData               },
            { ".csv",                     EditorIcon::FileData               },

            { ".ttf",                     EditorIcon::FileFont               },
            { ".otf",                     EditorIcon::FileFont               },

            { ".wav",                     EditorIcon::FileAudio              },
            { ".ogg",                     EditorIcon::FileAudio              },
            { ".mp3",                     EditorIcon::FileAudio              },
            { ".flac",                    EditorIcon::FileAudio              },

            { SceneExtension,             EditorIcon::FileScene              },

            { ".bfprefab",                EditorIcon::FilePrefab             },

            { PhysicsMaterial2DExtension, EditorIcon::FilePhysicsMaterial    },
            { PhysicsMaterial3DExtension, EditorIcon::FilePhysicsMaterial    },

            { ".bfgraph",                 EditorIcon::FileScriptGraph        },

            { ".bfanim",                  EditorIcon::FileAnimationClip      },

            { ".bfanimator",              EditorIcon::FileAnimatorController },

            { ".bfinput",                 EditorIcon::FileInputActions       },

            { ".bfmat",                   EditorIcon::FileMaterial           },

            { TilesetExtension,           EditorIcon::FileTileset            },

            { ".gltf",                    EditorIcon::FileModel              },
            { ".glb",                     EditorIcon::FileModel              },

            { ".png",                     EditorIcon::FileTexture            },
            { ".jpg",                     EditorIcon::FileTexture            },
            { ".jpeg",                    EditorIcon::FileTexture            },
            { ".bmp",                     EditorIcon::FileTexture            },
            { ".tga",                     EditorIcon::FileTexture            },

            { ".hlsl",                    EditorIcon::FileShader             },

            { ".hdr",                     EditorIcon::FileEnvironmentMap     },

            { ParticleSystemExtension,    EditorIcon::FileParticleSystem     },

            { RenderPipelineExtension,    EditorIcon::FileRenderPipeline     }
        };

        const std::string extension = ToLower(ToUtf8(path.extension()));
        const auto it = icons.find(extension);
        return it != icons.end() ? it->second : EditorIcon::FileGeneric;
    }

    void EditorIcons::AddToFonts(const EditorFonts& fonts)
    {
        std::vector<ImFont*> added;

        for (usize i = 0; i < static_cast<usize>(EditorFont::Count); ++i)
        {
            ImFont* font = fonts.Get(static_cast<EditorFont>(i));
            if (std::ranges::find(added, font) != added.end()) continue;

            m_Font.AddTo(font);
            added.push_back(font);
        }
    }

    const char* EditorIcons::Glyph(const EditorIcon icon)
    {
        return GlyphStrings.at(static_cast<usize>(icon)).data();
    }

    ImWchar EditorIcons::GetCodepoint(const EditorIcon icon)
    {
        return static_cast<ImWchar>(FirstCodepoint + static_cast<char32_t>(icon));
    }
}
