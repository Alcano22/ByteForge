#include "Engine/Core/FileSystem.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <format>
#include <fstream>
#include <string>
#include <system_error>

namespace ByteForge
{
    namespace
    {
        constexpr std::string_view ForbiddenFileNameChars = "/\\:*?\"<>|";

        bool IsForbiddenFileNameChar(const char c)
        {
            return static_cast<u8>(c) < 32 || c == 127 || ForbiddenFileNameChars.find(c) != std::string_view::npos;
        }
    }

    Result<std::vector<std::byte> > ReadBinaryFile(const fs::path& file)
    {
        std::ifstream stream(file, std::ios::binary | std::ios::ate);
        if (!stream.is_open())
            return Unexpected("cannot open '{}'", ToGenericUtf8(file));

        const std::streamoff size = stream.tellg();
        if (size < 0)
            return Unexpected("cannot read '{}'", ToGenericUtf8(file));

        std::vector<std::byte> data(static_cast<usize>(size));
        stream.seekg(0);
        if (!stream.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size())))
            return Unexpected("cannot read '{}'", ToGenericUtf8(file));

        return data;
    }

    Result<> WriteFileAtomic(const fs::path& file, const std::span<const std::byte> data)
    {
        fs::path temporary = file;
        temporary += TemporaryFileExtension;

        std::error_code ignored;
        {
            std::ofstream stream(temporary, std::ios::binary | std::ios::trunc);
            if (!stream.is_open())
                return Unexpected("cannot open '{}' for writing", ToGenericUtf8(temporary));

            stream.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
            stream.close();

            if (stream.fail())
            {
                fs::remove(temporary, ignored);
                return Unexpected("cannot write '{}'", ToGenericUtf8(temporary));
            }
        }

        std::error_code error;
        fs::rename(temporary, file, error);
        if (error)
        {
            fs::remove(temporary, ignored);
            return Unexpected("cannot replace '{}': {}", ToGenericUtf8(file), error.message());
        }

        return {};
    }

    Result<> WriteFileAtomic(const fs::path& file, const std::string_view text)
    {
        return WriteFileAtomic(file, std::as_bytes(std::span<const char>(text.data(), text.size())));
    }

    Result<nlohmann::json> ReadJsonFile(const fs::path& file)
    {
        const Result<std::vector<std::byte>> bytes = ReadBinaryFile(file);
        if (!bytes)
            return Unexpected(bytes.error());

        return ParseJson(*bytes, ToGenericUtf8(file));
    }

    Result<> WriteJsonFile(const fs::path& file, const nlohmann::json& data)
    {
        std::string text;
        try
        {
            text = data.dump(4);
        } catch (const nlohmann::json::exception& e)
        {
            return Unexpected("cannot serialize '{}': {}", ToGenericUtf8(file), e.what());
        }

        return WriteFileAtomic(file, text);
    }

    Result<nlohmann::json> ParseJson(const std::span<const std::byte> bytes, const std::string_view source)
    {
        const auto* begin = reinterpret_cast<const char*>(bytes.data());

        nlohmann::json json = nlohmann::json::parse(begin, begin + bytes.size(), nullptr, false);
        if (json.is_discarded())
            return Unexpected("'{}' is not valid JSON", source);

        return json;
    }

    std::optional<fs::file_time_type> GetLastWriteTime(const fs::path& file)
    {
        std::error_code error;
        const fs::file_time_type time = fs::last_write_time(file, error);
        if (error)
            return std::nullopt;

        return time;
    }

    std::string SanitizeFileName(const std::string_view name, const std::string_view fallback)
    {
        std::string result;
        result.reserve(name.size());
        for (const char c : name)
            result.push_back(IsForbiddenFileNameChar(c) ? '_' : c);

        const usize first = result.find_first_not_of(' ');
        if (first == std::string::npos)
            return std::string(fallback);
        result.erase(0, first);

        while (!result.empty() && (result.back() == ' ' || result.back() == '.'))
            result.pop_back();

        return result.empty() ? std::string(fallback) : result;
    }

    const char* ValidateFileName(const std::string_view name)
    {
        if (name.empty())
            return "the name is empty";
        if (name == "." || name == "..")
            return "the name is reserved";
        if (std::ranges::any_of(name, IsForbiddenFileNameChar))
            return "the name must not contain / \\ : * ? \" < > | or control characters";
        if (name.back() == '.' || name.back() == ' ')
            return "the name must not end with a dot or a space";
        return nullptr;
    }

    bool IsInsideDirectory(const fs::path& path, const fs::path& directory)
    {
        const auto [directoryIt, pathIt] = std::mismatch(directory.begin(), directory.end(),
                                                         path.begin(), path.end());
        return directoryIt == directory.end() && pathIt != path.end();
    }

    bool IsSameOrInsideDirectory(const fs::path& path, const fs::path& directory)
    {
        const auto [directoryIt, pathIt] = std::mismatch(directory.begin(), directory.end(),
                                                         path.begin(), path.end());
        return directoryIt == directory.end();
    }
}
