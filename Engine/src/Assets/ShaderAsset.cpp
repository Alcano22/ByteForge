#include "Engine/Assets/ShaderAsset.h"
#include "Engine/Assets/AssetRegistry.h"
#include "Engine/Assets/Pak.h"
#include "Engine/Core/FileSystem.h"
#include "Engine/Core/StringUtils.h"
#include "Engine/Renderer/ShaderLibrary.h"
#include "Engine/Renderer/ShaderCache.h"
#include "Renderer/BuiltInShaders.h"
#include "Renderer/RenderBackend.h"
#include "Renderer/ShaderSource.h"

#include <magic_enum/magic_enum.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <exception>
#include <format>
#include <functional>
#include <system_error>
#include <utility>

namespace ByteForge
{
    namespace
    {
        constexpr std::string_view LineComment = "//";

        bool IsIdentifierStart(const char c) { return std::isalpha(static_cast<u8>(c)) != 0 || c == '_'; }
        bool IsIdentifierChar(const char c) { return std::isalnum(static_cast<u8>(c)) != 0 || c == '_'; }

        void SkipSpaces(const std::string_view text, usize& i)
        {
            while (i < text.size() && std::isspace(static_cast<u8>(text[i])) != 0)
                ++i;
        }

        std::string_view ReadIdentifier(const std::string_view text, usize& i)
        {
            const usize start = i;
            if (i < text.size() && IsIdentifierStart(text[i]))
            {
                while (i < text.size() && IsIdentifierChar(text[i]))
                    ++i;
            }
            return text.substr(start, i - start);
        }

        std::optional<f32> ReadFloat(const std::string_view text)
        {
            const std::string_view trimmed = Trim(text);
            f32 value = 0.0f;
            const auto [end, error] = std::from_chars(trimmed.data(), trimmed.data() + trimmed.size(), value);
            if (error != std::errc{} || end != trimmed.data() + trimmed.size())
                return std::nullopt;
            return value;
        }

        std::optional<std::string_view> DeclaredName(const std::string_view code)
        {
            static constexpr std::array<std::string_view, 8> qualifiers{
                "static", "const", "uniform", "precise", "row_major", "column_major", "nointerpolation", "linear"
            };

            usize i = 0;
            SkipSpaces(code, i);
            while (code.substr(i).starts_with("[["))
            {
                const usize end = code.find("]]", i);
                if (end == std::string_view::npos) return std::nullopt;
                i = end + 2;
                SkipSpaces(code, i);
            }

            std::string_view type = ReadIdentifier(code, i);
            while (std::ranges::contains(qualifiers, type))
            {
                SkipSpaces(code, i);
                type = ReadIdentifier(code, i);
            }
            if (type.empty()) return std::nullopt;

            SkipSpaces(code, i);
            if (i < code.size() && code[i] == '<')
            {
                const usize end = code.find('>', i);
                if (end == std::string_view::npos) return std::nullopt;
                i = end + 1;
                SkipSpaces(code, i);
            }

            const std::string_view name = ReadIdentifier(code, i);
            if (name.empty()) return std::nullopt;

            SkipSpaces(code, i);
            if (i == code.size() || std::string_view(":;=[,").find(code[i]) == std::string_view::npos)
                return std::nullopt;

            return name;
        }

        std::optional<ShaderDomain> ParseDomain(const std::string_view name)
        {
            for (const ShaderDomain domain : magic_enum::enum_values<ShaderDomain>())
            {
                if (domain != ShaderDomain::None && EqualsIgnoreCase(magic_enum::enum_name(domain), name))
                    return domain;
            }
            return std::nullopt;
        }

        std::optional<BlendMode> ParseBlend(const std::string_view name)
        {
            static constexpr std::array<std::pair<std::string_view, BlendMode>, 5> modes{{
                { "Opaque",        BlendMode::None          },
                { "Alpha",         BlendMode::Alpha         },
                { "Additive",      BlendMode::Additive      },
                { "Multiply",      BlendMode::Multiply      },
                { "Premultiplied", BlendMode::Premultiplied }
            }};

            for (const auto& [modeName, mode] : modes)
            {
                if (EqualsIgnoreCase(modeName, name))
                    return mode;
            }
            return std::nullopt;
        }

        struct ParseState
        {
            ShaderSourceInfo Info;
            bool HasDomain = false;
            bool HasBlend = false;
        };

        Result<bool> ReadAnnotations(const std::string_view text, const usize line,
                                     ShaderAnnotations& target, ParseState& state)
        {
            bool any = false;
            usize i = 0;
            SkipSpaces(text, i);

            while (i < text.size())
            {
                if (text[i] != '@')
                    return Unexpected("line {}: expected an annotation starting with '@', found '{}'", line, text.substr(i));

                ++i;
                const usize keyStart = i;
                while (i < text.size() && std::isalpha(static_cast<u8>(text[i])) != 0)
                    ++i;
                const std::string_view key = text.substr(keyStart, i - keyStart);
                SkipSpaces(text, i);

                if (key == "domain")
                {
                    if (state.HasDomain)
                        return Unexpected("line {}: the file already has a @domain", line);

                    const std::string_view name = ReadIdentifier(text, i);
                    const std::optional<ShaderDomain> domain = ParseDomain(name);
                    if (!domain)
                        return Unexpected("line {}: unknown domain '{}', use Sprite or Mesh", line, name);

                    state.Info.Domain = *domain;
                    state.HasDomain = true;
                } else if (key == "blend")
                {
                    if (state.HasBlend)
                        return Unexpected("line {}: the file already has a @blend", line);

                    const std::string_view name = ReadIdentifier(text, i);
                    const std::optional<BlendMode> blend = ParseBlend(name);
                    if (!blend)
                    {
                        return Unexpected("line {}: unknown blend mode '{}', use Opaque, Alpha, Additive or Multiply",
                                          line, name);
                    }

                    state.Info.Blend = *blend;
                    state.HasBlend = true;
                } else if (key == "color")
                {
                    target.Color = true;
                    any = true;
                } else if (key == "range")
                {
                    const usize close = text.find(')', i);
                    if (i >= text.size() || text[i] != '(' || close == std::string_view::npos)
                        return Unexpected("line {}: write @range(min, max)", line);

                    const std::string_view inside = text.substr(i + 1, close - i - 1);
                    const usize comma = inside.find(',');
                    const std::optional<f32> min = comma == std::string_view::npos ? std::nullopt
                                                                                   : ReadFloat(inside.substr(0, comma));
                    const std::optional<f32> max = comma == std::string_view::npos ? std::nullopt
                                                                                   : ReadFloat(inside.substr(comma + 1));
                    if (!min || !max)
                        return Unexpected("line {}: write @range(min, max) with two numbers", line);
                    if (!(*min < *max))
                        return Unexpected("line {}: @range needs min below max", line);

                    target.Range = glm::vec2(*min, *max);
                    any = true;
                    i = close + 1;
                } else if (key == "default")
                {
                    const usize close = text.find(')', i);
                    if (i >= text.size() || text[i] != '(' || close == std::string_view::npos)
                        return Unexpected("line {}: write @default(value, ...)", line);

                    std::vector<f32> values;
                    std::string_view inside = text.substr(i + 1, close - i - 1);
                    while (true)
                    {
                        const usize comma = inside.find(',');
                        const std::optional<f32> value = ReadFloat(inside.substr(0, comma));
                        if (!value)
                            return Unexpected("line {}: @default takes 1 to 4 numbers", line);

                        values.push_back(*value);
                        if (comma == std::string_view::npos) break;
                        inside.remove_prefix(comma + 1);
                    }

                    if (values.size() > 4)
                        return Unexpected("line {}: @default takes 1 to 4 numbers", line);

                    target.Default = std::move(values);
                    any = true;
                    i = close + 1;
                } else if (key == "toggle")
                {
                    target.Toggle = true;
                    any = true;
                } else if (key == "normal")
                {
                    target.NormalMap = true;
                    any = true;
                } else if (key == "tooltip" || key == "name")
                {
                    usize end = i;
                    while (end < text.size() &&
                           !(text[end] == '@' && end > 0 && std::isspace(static_cast<u8>(text[end - 1])) != 0))
                        ++end;

                    const std::string_view value = Trim(text.substr(i, end - i));
                    if (value.empty())
                        return Unexpected("line {}: @{} needs a text", line, key);

                    (key == "tooltip" ? target.Tooltip : target.DisplayName) = std::string(value);
                    any = true;
                    i = end;
                } else if (key == "uvtransform")
                {
                    const usize close = text.find(')', i);
                    if (i >= text.size() || text[i] != '(' || close == std::string_view::npos)
                        return Unexpected("line {}: write @uvtransform(texture)", line);

                    const std::string_view texture = Trim(text.substr(i + 1, close - i - 1));
                    if (texture.empty())
                        return Unexpected("line {}: write @uvtransform(texture)", line);

                    target.UVTransformOf = std::string(texture);
                    any = true;
                    i = close + 1;
                } else
                    return Unexpected("line {}: unknown annotation '@{}'", line, key);

                SkipSpaces(text, i);
            }

            return any;
        }

        std::optional<fs::path> FindInclude(const fs::path& directory, const std::string& target,
                                            const std::span<const fs::path> includeDirectories)
        {
            const auto existing = [&](const fs::path& candidate) -> std::optional<fs::path>
            {
                std::error_code error;
                if (!fs::is_regular_file(candidate, error)) return std::nullopt;

                fs::path canonical = fs::weakly_canonical(candidate, error);
                return error ? candidate.lexically_normal() : std::move(canonical);
            };

            if (auto found = existing(directory / target))
                return found;

            for (const fs::path& includeDirectory : includeDirectories)
            {
                if (auto found = existing(includeDirectory / target))
                    return found;
            }
            return std::nullopt;
        }

        void CollectIncludes(const fs::path& file, const std::string_view code,
                             const std::span<const fs::path> includeDirectories, std::vector<fs::path>& out)
        {
            for (const std::string& target : ScanShaderIncludes(code))
            {
                const std::optional<fs::path> found = FindInclude(file.parent_path(), target, includeDirectories);
                if (!found || std::ranges::contains(out, *found)) continue;

                out.push_back(*found);

                const Result<std::vector<std::byte>> bytes = ReadBinaryFile(*found);
                if (!bytes) continue;

                CollectIncludes(*found, std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()),
                                includeDirectories, out);
            }
        }

        fs::path NormalizePath(const fs::path& path)
        {
            std::error_code error;
            fs::path canonical = fs::weakly_canonical(path, error);
            return error ? path.lexically_normal() : canonical;
        }

        u32 ComponentCount(const ShaderProperty& property)
        {
            switch (property.Type)
            {
                case ShaderPropertyType::Float:
                case ShaderPropertyType::Int:     return 1;
                case ShaderPropertyType::Vector2: return 2;
                case ShaderPropertyType::Vector3: return 3;
                case ShaderPropertyType::Vector4: return 4;
                case ShaderPropertyType::Color:   return property.HasAlpha ? 4 : 3;
                case ShaderPropertyType::Texture: return 0;
            }
            return 0;
        }

        ShaderCompileResult BuildShaderAsset(const std::string_view code, ShaderVariantFactory variants)
        {
            ShaderCompileResult result;

            const Result<ShaderSourceInfo> info = ParseShaderSource(code);
            if (!info)
            {
                result.Error = info.error();
                return result;
            }

            result.Domain = info->Domain;
            if (info->Domain == ShaderDomain::None)
            {
                result.State = ShaderAssetState::Include;
                return result;
            }

            if (info->Domain == ShaderDomain::Mesh && info->Blend && *info->Blend != BlendMode::None)
            {
                result.Error = "Mesh shaders are opaque for now, remove @blend or write @blend Opaque";
                return result;
            }
            result.Blend = info->Blend.value_or(GetDefaultBlend(info->Domain));

            Result<Ref<Shader>> program = variants({});
            if (!program)
            {
                result.Error = program.error();
                return result;
            }

            Result<std::vector<ShaderProperty>> properties = BuildShaderProperties((*program)->GetMaterialLayout(), *info);
            if (!properties)
            {
                result.Error = properties.error();
                return result;
            }

            result.Program = std::move(*program);
            result.Properties = std::move(*properties);
            result.Variants = std::move(variants);
            result.State = ShaderAssetState::Compiled;
            return result;
        }

        constexpr std::string_view SpriteTemplate = R"hlsl(// @domain Sprite

#include "ByteForge/Sprite.hlsl"

[[vk::binding(0, 1)]] Texture2D u_Texture;
[[vk::binding(1, 1)]] SamplerState u_TextureSampler;

[[vk::binding(2, 1)]] cbuffer MaterialUBO
{
    // @color @default(1, 1, 1, 1) @tooltip Multiplied with the sprite's texture and color
    float4 u_Tint;
};

SpriteVertexOutput VSMain(SpriteVertexInput input)
{
    return SpriteVertex(input);
}

float4 Shade(SpriteVertexOutput input)
{
    return u_Texture.Sample(u_TextureSampler, input.UV) * input.Color * u_Tint;
}

BYTEFORGE_SPRITE_FRAGMENT(Shade)
)hlsl";

        constexpr std::string_view IncludeTemplate = R"hlsl(// Shared shader code. Files without an @domain annotation are not compiled on their own;
// shaders pull them in with #include "relative/path.hlsl".
)hlsl";

        constexpr std::string_view MeshTemplate = R"hlsl(// @domain Mesh

#include "ByteForge/Mesh.hlsl"

[[vk::binding(0, 1)]] Texture2D u_BaseColorMap;
[[vk::binding(1, 1)]] SamplerState u_BaseColorMapSampler;

[[vk::binding(2, 1)]] cbuffer MaterialUBO
{
    // @color @default(1, 1, 1, 1)
    float4 u_BaseColor;
    // @range(0, 1) @default(0.5)
    float u_Roughness;
};

MeshVertexOutput VSMain(MeshVertexInput input)
{
    return MeshVertex(input);
}

// Fill in a Surface and BYTEFORGE_SURFACE lights it. For full control write a function that returns
// the final color and use BYTEFORGE_MESH_FRAGMENT instead.
Surface MySurface(MeshVertexOutput input)
{
    Surface surface = DefaultSurface(input);
    surface.BaseColor *= (u_BaseColorMap.Sample(u_BaseColorMapSampler, input.TexCoord) * u_BaseColor).rgb;
    surface.Roughness = u_Roughness;
    return surface;
}

BYTEFORGE_SURFACE(MySurface)
)hlsl";
    }

    Result<ShaderSourceInfo> ParseShaderSource(const std::string_view code)
    {
        ParseState state;
        ShaderAnnotations pending;
        bool hasPending = false;
        usize pendingLine = 0;

        usize lineNumber = 0;
        usize start = 0;
        while (start <= code.size())
        {
            const usize end = code.find('\n', start);
            std::string_view line = code.substr(start, end == std::string_view::npos ? std::string_view::npos : end - start);
            if (line.ends_with('\r'))
                line.remove_suffix(1);
            ++lineNumber;

            const usize commentAt = line.find(LineComment);
            const std::string_view codePart = Trim(line.substr(0, commentAt));
            const std::string_view comment = commentAt == std::string_view::npos
                                           ? std::string_view{} : Trim(line.substr(commentAt + LineComment.size()));
            const bool annotated = comment.starts_with('@');

            if (codePart.empty())
            {
                if (annotated)
                {
                    const Result<bool> read = ReadAnnotations(comment, lineNumber, pending, state);
                    if (!read)
                        return Unexpected(read.error());

                    if (*read && !hasPending)
                    {
                        hasPending = true;
                        pendingLine = lineNumber;
                    }
                } else if (commentAt == std::string_view::npos && hasPending)
                    return Unexpected("line {}: annotation is not followed by a declaration", pendingLine);
            } else
            {
                ShaderAnnotations annotations = hasPending ? std::move(pending) : ShaderAnnotations{};
                bool any = hasPending;

                if (annotated)
                {
                    const Result<bool> read = ReadAnnotations(comment, lineNumber, annotations, state);
                    if (!read)
                        return Unexpected(read.error());
                    any = any || *read;
                }

                if (any)
                {
                    const std::optional<std::string_view> name = DeclaredName(codePart);
                    if (!name)
                    {
                        return Unexpected("line {}: annotations must stand directly above or behind a declaration",
                                          hasPending ? pendingLine : lineNumber);
                    }
                    state.Info.Annotations.insert_or_assign(std::string(*name), std::move(annotations));
                }

                pending = {};
                hasPending = false;
            }

            if (end == std::string_view::npos) break;
            start = end + 1;
        }

        if (hasPending)
            return Unexpected("line {}: annotation is not followed by a declaration", pendingLine);

        return std::move(state.Info);
    }

    std::vector<std::string> ScanShaderIncludes(const std::string_view code)
    {
        std::vector<std::string> includes;

        usize start = 0;
        while (start < code.size())
        {
            const usize end = code.find('\n', start);
            std::string_view line = Trim(code.substr(start, end == std::string_view::npos ? std::string_view::npos
                                                                                          : end - start));
            start = end == std::string_view::npos ? code.size() : end + 1;

            if (!line.starts_with('#')) continue;
            line = Trim(line.substr(1));
            if (!line.starts_with("include")) continue;
            line = Trim(line.substr(7));

            if (line.empty() || (line.front() != '"' && line.front() != '<')) continue;
            const char closing = line.front() == '"' ? '"' : '>';
            const usize close = line.find(closing, 1);
            if (close == std::string_view::npos) continue;

            includes.emplace_back(line.substr(1, close - 1));
        }

        return includes;
    }

    std::vector<fs::path> ResolveShaderIncludes(const fs::path& file, const std::string_view code,
                                                const std::span<const fs::path> includeDirectories)
    {
        std::vector<fs::path> includes;
        CollectIncludes(file, code, includeDirectories, includes);
        return includes;
    }

    std::span<const std::string_view> GetReservedShaderNames(const ShaderDomain domain)
    {
        static constexpr std::array<std::string_view, 1> sprite{ "u_Texture" };

        switch (domain)
        {
            case ShaderDomain::Sprite: return sprite;
            case ShaderDomain::Mesh:
            case ShaderDomain::None:   break;
        }
        return {};
    }

    std::string MakeShaderDisplayName(std::string_view name)
    {
        if (name.starts_with("u_"))
            name.remove_prefix(2);

        return NicifyString(name);
    }

    Result<std::vector<ShaderProperty> > BuildShaderProperties(const ShaderMaterialLayout& layout,
                                                               const ShaderSourceInfo& info)
    {
        if (layout.UniformBlockCount > 1)
        {
            return Unexpected("a shader may declare one cbuffer in set {} (the material block), found {}",
                              Shader::MaterialSet, layout.UniformBlockCount);
        }

        const std::span<const std::string_view> reserved = GetReservedShaderNames(info.Domain);
        const auto skipped = [&](const std::string_view name)
        {
            return std::ranges::contains(reserved, name) || name.starts_with('_') || name.starts_with("u__");
        };
        const auto annotationsOf = [&](const std::string& name) -> const ShaderAnnotations*
        {
            const auto it = info.Annotations.find(name);
            return it != info.Annotations.end() ? &it->second : nullptr;
        };
        const auto makeProperty = [](const std::string& name, const ShaderAnnotations* annotations)
        {
            ShaderProperty property;
            property.Name = name;
            property.DisplayName = annotations != nullptr && !annotations->DisplayName.empty()
                                 ? annotations->DisplayName : MakeShaderDisplayName(name);
            if (annotations != nullptr)
                property.Tooltip = annotations->Tooltip;
            return property;
        };

        std::vector<ShaderProperty> properties;

        for (const ShaderMaterialValue& value : layout.Values)
        {
            if (skipped(value.Name)) continue;

            const ShaderAnnotations* annotations = annotationsOf(value.Name);
            ShaderProperty property = makeProperty(value.Name, annotations);
            property.Offset = value.Offset;
            property.Size = value.Size;

            switch (value.Type)
            {
                case ShaderDataType::Float:  property.Type = ShaderPropertyType::Float;   break;
                case ShaderDataType::Float2: property.Type = ShaderPropertyType::Vector2; break;
                case ShaderDataType::Float3: property.Type = ShaderPropertyType::Vector3; break;
                case ShaderDataType::Float4: property.Type = ShaderPropertyType::Vector4; break;
                case ShaderDataType::Int:    property.Type = ShaderPropertyType::Int;     break;
                default:
                    return Unexpected("material value '{}' has a type the inspector cannot edit; use float, "
                                      "float2, float3, float4 or int, or start the name with _ to hide it",
                                      value.Name);
            }

            if (annotations != nullptr && annotations->Color)
            {
                if (value.Type != ShaderDataType::Float3 && value.Type != ShaderDataType::Float4)
                    return Unexpected("'{}': @color needs a float3 or float4", value.Name);

                property.Type = ShaderPropertyType::Color;
                property.HasAlpha = value.Type == ShaderDataType::Float4;
            }

            if (annotations != nullptr && annotations->Range)
            {
                if (value.Type != ShaderDataType::Float && value.Type != ShaderDataType::Int)
                    return Unexpected("'{}': @range needs a float or int", value.Name);

                property.Range = annotations->Range;
            }

            if (annotations != nullptr && annotations->Toggle)
            {
                if (value.Type != ShaderDataType::Int)
                    return Unexpected("'{}': @toggle needs an int", value.Name);

                property.IsToggle = true;
            }

            if (annotations != nullptr && annotations->NormalMap)
                return Unexpected("'{}': @normal is for textures", value.Name);

            if (annotations != nullptr && !annotations->UVTransformOf.empty())
            {
                if (value.Type != ShaderDataType::Float4)
                    return Unexpected("'{}': @uvtransform needs a float4, tiling in xy and offset in zw", value.Name);

                if (annotations->Color || annotations->Range || annotations->Toggle)
                    return Unexpected("'{}': @uvtransform does not combine with @color, @range or @toggle", value.Name);

                if (!std::ranges::contains(layout.Textures, annotations->UVTransformOf))
                {
                    return Unexpected("'{}': @uvtransform names '{}', which is no texture of this shader",
                                      value.Name, annotations->UVTransformOf);
                }

                property.TransformsTexture = annotations->UVTransformOf;
            }

            if (annotations != nullptr && !annotations->Default.empty())
            {
                const u32 components = ComponentCount(property);
                if (annotations->Default.size() != components)
                {
                    return Unexpected("'{}': @default needs {} number(s) for a {}", value.Name, components,
                                      magic_enum::enum_name(property.Type));
                }

                for (u32 i = 0; i < components; ++i)
                    property.Default[static_cast<glm::length_t>(i)] = annotations->Default[i];

                if (property.Type == ShaderPropertyType::Int && std::trunc(property.Default.x) != property.Default.x)
                    return Unexpected("'{}': an int @default must be a whole number", value.Name);
            } else if (property.Type == ShaderPropertyType::Color)
                property.Default = glm::vec4(1.0f);
            else if (!property.TransformsTexture.empty())
                property.Default = glm::vec4(1.0f, 1.0f, 0.0f, 0.0f);
            else if (property.Range)
                property.Default.x = property.Range->x;

            properties.push_back(std::move(property));
        }

        for (const std::string& texture : layout.Textures)
        {
            if (skipped(texture)) continue;

            const ShaderAnnotations* annotations = annotationsOf(texture);
            if (annotations != nullptr && (annotations->Color || annotations->Range || annotations->Toggle ||
                                           !annotations->Default.empty() || !annotations->UVTransformOf.empty()))
                return Unexpected("'{}': textures only take @name, @tooltip and @normal", texture);

            ShaderProperty property = makeProperty(texture, annotations);
            property.Type = ShaderPropertyType::Texture;
            property.IsNormalMap = annotations != nullptr && annotations->NormalMap;
            properties.push_back(std::move(property));
        }

        return properties;
    }

    std::string_view GetShaderTemplate(const ShaderDomain domain)
    {
        switch (domain)
        {
            case ShaderDomain::Sprite: return SpriteTemplate;
            case ShaderDomain::Mesh:   return MeshTemplate;
            case ShaderDomain::None:   return IncludeTemplate;
        }
        return IncludeTemplate;
    }

    BlendMode GetDefaultBlend(const ShaderDomain domain)
    {
        return domain == ShaderDomain::Mesh ? BlendMode::None : BlendMode::Alpha;
    }

    ShaderCompileResult CompileShaderAsset(const fs::path& path, std::string code)
    {
        std::vector<fs::path> includeDirectories{ GetBuiltInShaderDirectory() };
        std::vector<fs::path> includes = ResolveShaderIncludes(path, code, includeDirectories);

        ShaderVariantFactory variants = [path, code, includeDirectories](const std::span<const std::string> defines)
            -> Result<Ref<Shader>>
        {
            try
            {
                return Shader::CreateFromSource(path, code, {
                    .Defines            = std::vector<std::string>(defines.begin(), defines.end()),
                    .IncludeDirectories = includeDirectories
                });
            } catch (const std::exception& e)
            {
                return Unexpected(e.what());
            }
        };

        ShaderCompileResult result = BuildShaderAsset(code, std::move(variants));
        result.Includes = std::move(includes);
        return result;
    }

    std::span<const std::vector<std::string>> GetPlayerShaderVariants(const ShaderDomain domain)
    {
        static const std::array<std::vector<std::string>, 1> defaults{ std::vector<std::string>{} };

        switch (domain)
        {
            case ShaderDomain::Sprite:
            case ShaderDomain::Mesh:   return defaults;
            case ShaderDomain::None:   break;
        }
        return {};
    }

    std::string GetShaderAssetEntry(const UUID handle, const std::span<const std::string> defines,
                                    const ShaderStage stage)
    {
        return std::format(".shaders/{:016x}/{}.{}.spv", static_cast<u64>(handle),
                           ShaderLibrary::MakeVariantName(defines), stage == ShaderStage::Vertex ? "vs" : "ps");
    }

    Result<usize> PrecompileShaderAsset(PakWriter& writer, const UUID handle, const fs::path& source)
    {
        const Result<std::vector<std::byte>> bytes = ReadBinaryFile(source);
        if (!bytes)
            return Unexpected(bytes.error());

        const std::string code(reinterpret_cast<const char*>(bytes->data()), bytes->size());

        const Result<ShaderSourceInfo> info = ParseShaderSource(code);
        if (!info)
            return Unexpected(info.error());

        usize stages = 0;
        for (const std::vector<std::string>& defines : GetPlayerShaderVariants(info->Domain))
        {
            ShaderBinaries binaries;
            try
            {
                binaries = ShaderCache::GetOrCompile(ShaderSource{
                    .Path               = source,
                    .Code               = code,
                    .Defines            = defines,
                    .IncludeDirectories = { GetBuiltInShaderDirectory() }
                });
            } catch (const std::exception& e)
            {
                return Unexpected(e.what());
            }

            for (const ShaderStage stage : { ShaderStage::Vertex, ShaderStage::Fragment })
            {
                const std::vector<u32>& words = stage == ShaderStage::Vertex ? binaries.Vertex : binaries.Fragment;
                if (const auto added = writer.Add(GetShaderAssetEntry(handle, defines, stage),
                                                  std::as_bytes(std::span(words))); !added)
                    return Unexpected(added.error());
                ++stages;
            }
        }

        return stages;
    }

    ShaderCompileResult LoadPrecompiledShaderAsset(const UUID handle, const fs::path& path, const std::string_view code)
    {
        ShaderVariantFactory variants = [handle, path](const std::span<const std::string> defines) -> Result<Ref<Shader>>
        {
            ShaderBinaries binaries;
            for (const ShaderStage stage : { ShaderStage::Vertex, ShaderStage::Fragment })
            {
                const std::string entry = GetShaderAssetEntry(handle, defines, stage);

                const Result<std::vector<std::byte>> bytes = AssetRegistry::ReadFile(entry);
                if (!bytes)
                    return Unexpected("variant '{}' was not precompiled ({})",
                                      ShaderLibrary::MakeVariantName(defines), bytes.error());

                Result<std::vector<u32>> words = ShaderLibrary::ParseSpirv(*bytes, entry);
                if (!words)
                    return Unexpected(words.error());

                (stage == ShaderStage::Vertex ? binaries.Vertex : binaries.Fragment) = std::move(*words);
            }

            try
            {
                return Shader::CreatePrecompiled(path, std::move(binaries));
            } catch (const std::exception& e)
            {
                return Unexpected(e.what());
            }
        };

        return BuildShaderAsset(code, std::move(variants));
    }

    std::span<const BuiltInShader> GetBuiltInShaders()
    {
        static constexpr std::array<BuiltInShader, 4> shaders{{
            { SpriteUnlitShaderId,  ShaderDomain::Sprite, "SpriteUnlit.hlsl",  "Sprite Unlit",
              "Draws the sprite as it is, lights have no effect on it" },
            { SpriteLitShaderId,    ShaderDomain::Sprite, "SpriteLit.hlsl",    "Sprite Lit",
              "Lit by the scene's ambient color and its 2D lights" },
            { MeshStandardShaderId, ShaderDomain::Mesh,   "MeshStandard.hlsl", "Mesh Standard",
              "Physically based: base color, metallic, roughness, occlusion and emission, lit by the 3D lights" },
            { MeshUnlitShaderId,    ShaderDomain::Mesh,   "MeshUnlit.hlsl",    "Mesh Unlit",
              "A color and a texture, lights have no effect on it" }
        }};
        return shaders;
    }

    const BuiltInShader* FindBuiltInShader(const UUID handle)
    {
        for (const BuiltInShader& shader : GetBuiltInShaders())
        {
            if (shader.Handle == handle)
                return &shader;
        }
        return nullptr;
    }

    ShaderCompileResult CompileBuiltInShaderAsset(const BuiltInShader& shader)
    {
        const fs::path path = GetBuiltInShaderPath(shader.File);

        const Result<std::string> code = ShaderLibrary::ReadSource(shader.File);
        if (!code)
        {
            ShaderCompileResult failed;
            failed.Error = code.error();
            return failed;
        }

        ShaderVariantFactory variants = [path](const std::span<const std::string> defines) -> Result<Ref<Shader>>
        {
            try
            {
                return Shader::Load(path, std::vector<std::string>(defines.begin(), defines.end()));
            } catch (const std::exception& e)
            {
                return Unexpected(e.what());
            }
        };

        ShaderCompileResult result = BuildShaderAsset(*code, std::move(variants));

        if (!ShaderLibrary::IsMounted())
        {
            const std::vector<fs::path> includeDirectories{ GetBuiltInShaderDirectory() };
            result.Includes = ResolveShaderIncludes(path, *code, includeDirectories);
            result.Includes.push_back(NormalizePath(path));
        }

        return result;
    }

    void ShaderAsset::ApplyCompileResult(ShaderCompileResult result)
    {
        m_State = result.State;
        m_Error = std::move(result.Error);
        m_Includes = std::move(result.Includes);
        ++m_Revision;

        if (result.State == ShaderAssetState::Failed) return;

        m_Domain = result.Domain;
        m_Blend = result.Blend;
        m_Program = std::move(result.Program);
        m_Properties = std::move(result.Properties);
        m_Variants = std::move(result.Variants);
        m_VariantCache.clear();
    }

    Result<Ref<Shader> > ShaderAsset::GetVariant(const std::span<const std::string> defines)
    {
        if (!m_Program)
            return Unexpected(m_Error.empty() ? std::string("the shader has no working version") : m_Error);

        if (defines.empty())
            return m_Program;

        std::string name = ShaderLibrary::MakeVariantName(defines);
        if (const auto it = m_VariantCache.find(name); it != m_VariantCache.end())
            return it->second;

        Result<Ref<Shader>> variant = Unexpected("this shader cannot build variants");
        if (m_Variants)
            variant = m_Variants(defines);

        m_VariantCache.emplace(std::move(name), variant);
        return variant;
    }
}
