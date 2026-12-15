#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Renderer/ShaderStage.h"

#include <cstdint>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ByteForge
{
    class PakWriter;

    struct ShaderBinaries
    {
        std::vector<u32> Vertex;
        std::vector<u32> Fragment;
        std::vector<u32> Compute;

        [[nodiscard]] bool IsEmpty() const { return Compute.empty() && (Vertex.empty() || Fragment.empty()); }

        [[nodiscard]] std::vector<u32>& Of(const ShaderStage stage)
        {
            return stage == ShaderStage::Vertex ? Vertex : stage == ShaderStage::Fragment ? Fragment : Compute;
        }

        [[nodiscard]] const std::vector<u32>& Of(const ShaderStage stage) const
        {
            return stage == ShaderStage::Vertex ? Vertex : stage == ShaderStage::Fragment ? Fragment : Compute;
        }
    };

    struct ShaderVariant
    {
        std::string File;
        std::vector<std::string> Defines;
        ShaderKind Kind = ShaderKind::Graphics;
    };

    class BYTEFORGE_API ShaderLibrary
    {
    public:
        static constexpr const char* ArchiveName = "engine.bfpak";

        [[nodiscard]] static std::span<const ShaderVariant> GetBuiltInVariants();

        [[nodiscard]] static Result<usize> Precompile(PakWriter& writer);

        [[nodiscard]] static Result<> Mount(const fs::path& archive);
        static void Unmount();
        [[nodiscard]] static bool IsMounted();

        [[nodiscard]] static Result<ShaderBinaries> Find(std::string_view file, std::span<const std::string> defines,
                                                         ShaderKind kind = ShaderKind::Graphics);

        [[nodiscard]] static std::string MakeVariantName(std::span<const std::string> defines);

        [[nodiscard]] static Result<std::vector<u32>> ParseSpirv(std::span<const std::byte> bytes,
                                                                 std::string_view name);

        [[nodiscard]] static Result<std::string> ReadSource(std::string_view file);
    };
}
