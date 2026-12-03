#include "Engine/Assets/ShaderAsset.h"
#include "Engine/Core/FileSystem.h"
#include "Engine/Core/StringUtils.h"
#include "Renderer/BuiltInShaders.h"

#include <magic_enum/magic_enum.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <exception>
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

        struct ParseState
        {
            ShaderSourceInfo Info;
            bool HasDomain = false;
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
                } else if (key == "tooltip" || key == "name")
                {
                    const std::string_view rest = Trim(text.substr(i));
                    if (rest.empty())
                        return Unexpected("line {}: @{} needs a text", line, key);

                    (key == "tooltip" ? target.Tooltip : target.DisplayName) = std::string(rest);
                    any = true;
                    i = text.size();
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

        constexpr std::string_view SpriteTemplate = R"hlsl(// @domain Sprite

#include "ByteForge/Scene.hlsl"

[[vk::binding(0, 1)]] Texture2D u_Texture;
[[vk::binding(1, 1)]] SamplerState u_TextureSampler;

[[vk::binding(2, 1)]] cbuffer MaterialUBO
{
    // @color @tooltip Multiplied with the sprite's texture and color
    float4 u_Tint;
};

struct VSInput
{
    float3 Position : POSITION;
    float2 UV       : TEXCOORD0;
    float4 Color    : COLOR;
    uint   EntityId : ENTITYID;
};

struct VSOutput
{
    float4 Position               : SV_Position;
    float2 UV                     : TEXCOORD0;
    float4 Color                  : COLOR;
    nointerpolation uint EntityId : ENTITYID;
};

VSOutput VSMain(VSInput input)
{
    VSOutput output;
    output.Position = mul(u_ViewProjection, float4(input.Position, 1.0));
    output.UV       = input.UV;
    output.Color    = input.Color;
    output.EntityId = input.EntityId;
    return output;
}

float4 Shade(VSOutput input)
{
    return u_Texture.Sample(u_TextureSampler, input.UV) * input.Color * u_Tint;
}

#ifdef ENTITY_ID

struct PSOutput
{
    float4 Color    : SV_Target0;
    uint   EntityId : SV_Target1;
};

PSOutput PSMain(VSOutput input)
{
    PSOutput output;
    output.Color = Shade(input);
    if (output.Color.a < 0.01) discard;

    output.EntityId = input.EntityId;
    return output;
}

#else

float4 PSMain(VSOutput input) : SV_Target
{
    return Shade(input);
}

#endif
)hlsl";

        constexpr std::string_view IncludeTemplate = R"hlsl(// Shared shader code. Files without an @domain annotation are not compiled on their own;
// shaders pull them in with #include "relative/path.hlsl".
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

            properties.push_back(std::move(property));
        }

        for (const std::string& texture : layout.Textures)
        {
            if (skipped(texture)) continue;

            const ShaderAnnotations* annotations = annotationsOf(texture);
            if (annotations != nullptr && (annotations->Color || annotations->Range))
                return Unexpected("'{}': textures only take @name and @tooltip", texture);

            ShaderProperty property = makeProperty(texture, annotations);
            property.Type = ShaderPropertyType::Texture;
            properties.push_back(std::move(property));
        }

        return properties;
    }

    std::string_view GetShaderTemplate(const ShaderDomain domain)
    {
        switch (domain)
        {
            case ShaderDomain::Sprite: return SpriteTemplate;
            case ShaderDomain::None:   return IncludeTemplate;
            case ShaderDomain::Mesh:   break;
        }
        throw LogicError("GetShaderTemplate: there is no template for {} shaders yet", magic_enum::enum_name(domain));
    }

    ShaderCompileResult CompileShaderAsset(const fs::path& path, std::string code)
    {
        const std::vector<fs::path> includeDirectories{ GetBuiltInShaderDirectory() };

        ShaderCompileResult result;
        result.Includes = ResolveShaderIncludes(path, code, includeDirectories);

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

        try
        {
            result.Program = Shader::CreateFromSource(path, std::move(code), { .IncludeDirectories = includeDirectories });
        } catch (const std::exception& e)
        {
            result.Error = e.what();
            return result;
        }

        Result<std::vector<ShaderProperty>> properties = BuildShaderProperties(result.Program->GetMaterialLayout(), *info);
        if (!properties)
        {
            result.Program.reset();
            result.Error = properties.error();
            return result;
        }

        result.Properties = std::move(*properties);
        result.State = ShaderAssetState::Compiled;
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
        m_Program = std::move(result.Program);
        m_Properties = std::move(result.Properties);
    }
}
