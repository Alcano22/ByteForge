#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Renderer/Shader.h"
#include "Engine/Renderer/ShaderStage.h"
#include "Engine/Scene/UUID.h"

#include <glm/glm.hpp>

#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ByteForge
{
    class PakWriter;

    inline constexpr const char* ShaderExtension = ".hlsl";

    enum class ShaderDomain : u8
    {
        None,
        Sprite,
        Mesh
    };

    struct ShaderAnnotations
    {
        bool Color = false;
        std::optional<glm::vec2> Range;
        std::string DisplayName;
        std::string Tooltip;

        bool operator==(const ShaderAnnotations&) const = default;
    };

    struct ShaderSourceInfo
    {
        ShaderDomain Domain = ShaderDomain::None;

        std::map<std::string, ShaderAnnotations, std::less<>> Annotations;
    };

    [[nodiscard]] BYTEFORGE_API Result<ShaderSourceInfo> ParseShaderSource(std::string_view code);

    [[nodiscard]] BYTEFORGE_API std::vector<std::string> ScanShaderIncludes(std::string_view code);

    [[nodiscard]] BYTEFORGE_API std::vector<fs::path> ResolveShaderIncludes(const fs::path& file, std::string_view code,
                                                                            std::span<const fs::path> includeDirectories);

    enum class ShaderPropertyType : u8
    {
        Float,
        Vector2,
        Vector3,
        Vector4,
        Color,
        Int,
        Texture
    };

    struct ShaderProperty
    {
        std::string Name;
        std::string DisplayName;
        ShaderPropertyType Type = ShaderPropertyType::Float;

        u32 Offset = 0;
        u32 Size = 0;

        bool HasAlpha = false;
        std::optional<glm::vec2> Range;
        std::string Tooltip;
    };

    [[nodiscard]] BYTEFORGE_API std::span<const std::string_view> GetReservedShaderNames(ShaderDomain domain);

    [[nodiscard]] BYTEFORGE_API std::string MakeShaderDisplayName(std::string_view name);

    [[nodiscard]] BYTEFORGE_API Result<std::vector<ShaderProperty>> BuildShaderProperties(
        const ShaderMaterialLayout& layout, const ShaderSourceInfo& info);

    [[nodiscard]] BYTEFORGE_API std::string_view GetShaderTemplate(ShaderDomain domain);

    enum class ShaderAssetState : u8
    {
        Include,
        Compiled,
        Failed
    };

    struct ShaderCompileResult
    {
        ShaderAssetState State = ShaderAssetState::Failed;
        ShaderDomain Domain = ShaderDomain::None;
        std::string Error;

        Ref<Shader> Program;
        std::vector<ShaderProperty> Properties;
        std::vector<fs::path> Includes;
    };

    [[nodiscard]] BYTEFORGE_API ShaderCompileResult CompileShaderAsset(const fs::path& path, std::string code);

    [[nodiscard]] BYTEFORGE_API std::span<const std::vector<std::string>> GetPlayerShaderVariants(ShaderDomain domain);

    [[nodiscard]] BYTEFORGE_API std::string GetShaderAssetEntry(UUID handle, std::span<const std::string> defines,
                                                                ShaderStage stage);

    [[nodiscard]] BYTEFORGE_API Result<usize> PrecompileShaderAsset(PakWriter& writer, UUID handle,
                                                                    const fs::path& source);

    [[nodiscard]] BYTEFORGE_API ShaderCompileResult LoadPrecompiledShaderAsset(UUID handle, const fs::path& path,
                                                                              std::string_view code);

    class BYTEFORGE_API ShaderAsset
    {
    public:
        explicit ShaderAsset(const UUID handle) : m_Handle(handle) {}

        [[nodiscard]] UUID GetHandle() const { return m_Handle; }
        [[nodiscard]] ShaderAssetState GetState() const { return m_State; }
        [[nodiscard]] ShaderDomain GetDomain() const { return m_Domain; }
        [[nodiscard]] const std::string& GetError() const { return m_Error; }

        [[nodiscard]] const Ref<Shader>& GetProgram() const { return m_Program; }
        [[nodiscard]] const std::vector<ShaderProperty>& GetProperties() const { return m_Properties; }

        [[nodiscard]] const std::vector<fs::path>& GetIncludes() const { return m_Includes; }
        [[nodiscard]] u64 GetRevision() const { return m_Revision; }

        void ApplyCompileResult(ShaderCompileResult result);

    private:
        UUID m_Handle;
        ShaderAssetState m_State = ShaderAssetState::Failed;
        ShaderDomain m_Domain = ShaderDomain::None;
        std::string m_Error;

        Ref<Shader> m_Program;
        std::vector<ShaderProperty> m_Properties;
        std::vector<fs::path> m_Includes;
        u64 m_Revision = 0;
    };
}
