#include "Engine/Renderer/ShaderCache.h"
#include "Engine/Assets/ShaderAsset.h"
#include "Engine/Core/FileSystem.h"
#include "Engine/Core/Log.h"
#include "Renderer/RenderBackend.h"
#include "Renderer/ShaderSource.h"

#include <algorithm>
#include <cstring>
#include <format>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <vector>

namespace ByteForge
{
    namespace
    {
        constexpr u32 FileMagic     = 0x43534642; // "BFSC"
        constexpr u32 FormatVersion = 2;

        constexpr const char* EntryExtension = ".spvcache";

        std::mutex s_Mutex;
        fs::path s_Directory;

        class Fnv1a
        {
        public:
            void Add(const std::span<const std::byte> bytes)
            {
                for (const std::byte byte : bytes)
                {
                    m_Hash ^= static_cast<u64>(byte);
                    m_Hash *= Prime;
                }
            }

            void Add(const std::string_view text)
            {
                Add(static_cast<u64>(text.size()));
                Add(std::as_bytes(std::span(text.data(), text.size())));
            }

            void Add(const u64 value) { Add(std::as_bytes(std::span(&value, 1))); }

            [[nodiscard]] u64 Get() const { return m_Hash; }

        private:
            static constexpr u64 Offset = 14695981039346656037ull;
            static constexpr u64 Prime  = 1099511628211ull;

            u64 m_Hash = Offset;
        };

        struct Dependency
        {
            std::string Path;
            u64 Hash = 0;
        };

        struct Entry
        {
            std::vector<Dependency> Dependencies;
            ShaderBinaries Binaries;
        };

        class EntryWriter
        {
        public:
            template<typename T> requires std::is_trivially_copyable_v<T>
            void Write(const T& value) { Append(std::as_bytes(std::span(&value, 1))); }

            void WriteString(const std::string_view text)
            {
                Write(static_cast<u32>(text.size()));
                Append(std::as_bytes(std::span(text.data(), text.size())));
            }

            void WriteWords(const std::vector<u32>& words)
            {
                Write(static_cast<u32>(words.size()));
                Append(std::as_bytes(std::span(words)));
            }

            [[nodiscard]] std::span<const std::byte> GetBytes() const { return m_Bytes; }

        private:
            void Append(const std::span<const std::byte> bytes) { m_Bytes.insert(m_Bytes.end(), bytes.begin(), bytes.end()); }

            std::vector<std::byte> m_Bytes;
        };

        class EntryReader
        {
        public:
            explicit EntryReader(const std::span<const std::byte> bytes) : m_Bytes(bytes) {}

            template<typename T> requires std::is_trivially_copyable_v<T>
            [[nodiscard]] bool Read(T& value)
            {
                if (m_Bytes.size() < sizeof(T)) return false;

                std::memcpy(&value, m_Bytes.data(), sizeof(T));
                m_Bytes = m_Bytes.subspan(sizeof(T));
                return true;
            }

            [[nodiscard]] bool ReadString(std::string& text)
            {
                u32 size = 0;
                if (!Read(size) || m_Bytes.size() < size) return false;

                text.assign(reinterpret_cast<const char*>(m_Bytes.data()), size);
                m_Bytes = m_Bytes.subspan(size);
                return true;
            }

            [[nodiscard]] bool ReadWords(std::vector<u32>& words, const std::string_view name)
            {
                u32 count = 0;
                if (!Read(count) || m_Bytes.size() / sizeof(u32) < count) return false;

                if (count == 0)
                {
                    words.clear();
                    return true;
                }

                const usize size = static_cast<usize>(count) * sizeof(u32);
                Result<std::vector<u32>> parsed = ShaderLibrary::ParseSpirv(m_Bytes.first(size), name);
                if (!parsed) return false;

                words = std::move(*parsed);
                m_Bytes = m_Bytes.subspan(size);
                return true;
            }

            [[nodiscard]] bool IsAtEnd() const { return m_Bytes.empty(); }

        private:
            std::span<const std::byte> m_Bytes;
        };

        fs::path GetDirectory()
        {
            const std::scoped_lock lock(s_Mutex);
            return s_Directory;
        }

        u64 MakeKey(const ShaderSource& source)
        {
            Fnv1a hash;
            hash.Add(static_cast<u64>(FormatVersion));
            hash.Add(RenderBackend::Get().GetShaderCompilerIdentity());

            hash.Add(ToGenericUtf8(source.Path));
            hash.Add(static_cast<u64>(source.Kind));
            hash.Add(source.Code);

            hash.Add(static_cast<u64>(source.Defines.size()));
            for (const std::string& define : source.Defines)
                hash.Add(define);

            hash.Add(static_cast<u64>(source.IncludeDirectories.size()));
            for (const fs::path& directory : source.IncludeDirectories)
                hash.Add(ToGenericUtf8(directory));

            return hash.Get();
        }

        std::optional<u64> HashFile(const fs::path& file)
        {
            const Result<std::vector<std::byte>> bytes = ReadBinaryFile(file);
            if (!bytes) return std::nullopt;

            Fnv1a hash;
            hash.Add(*bytes);
            return hash.Get();
        }

        std::vector<Dependency> CollectDependencies(const ShaderSource& source)
        {
            std::vector<Dependency> dependencies;
            if (source.Path.empty()) return dependencies;

            for (const fs::path& include : ResolveShaderIncludes(source.Path, source.Code, source.IncludeDirectories))
            {
                if (const std::optional<u64> hash = HashFile(include))
                    dependencies.push_back({ .Path = ToGenericUtf8(include), .Hash = *hash });
            }
            return dependencies;
        }

        bool AreCurrent(const std::span<const Dependency> dependencies)
        {
            return std::ranges::all_of(dependencies, [](const Dependency& dependency)
            {
                return HashFile(PathFromUtf8(dependency.Path)) == dependency.Hash;
            });
        }

        std::optional<Entry> ReadEntry(const fs::path& file, const u64 key)
        {
            const Result<std::vector<std::byte>> bytes = ReadBinaryFile(file);
            if (!bytes) return std::nullopt;

            EntryReader reader(*bytes);

            u32 magic = 0;
            u32 version = 0;
            u64 storedKey = 0;
            u32 dependencyCount = 0;
            if (!reader.Read(magic) || magic != FileMagic || !reader.Read(version) || version != FormatVersion ||
                !reader.Read(storedKey) || storedKey != key || !reader.Read(dependencyCount))
                return std::nullopt;

            Entry entry;
            entry.Dependencies.resize(dependencyCount);
            for (Dependency& dependency : entry.Dependencies)
            {
                if (!reader.ReadString(dependency.Path) || !reader.Read(dependency.Hash))
                    return std::nullopt;
            }

            const std::string name = ToGenericUtf8(file.filename());
            if (!reader.ReadWords(entry.Binaries.Vertex, name) || !reader.ReadWords(entry.Binaries.Fragment, name) ||
                !reader.ReadWords(entry.Binaries.Compute, name) || !reader.IsAtEnd() || entry.Binaries.IsEmpty())
                return std::nullopt;

            return entry;
        }

        void WriteEntry(const fs::path& file, const u64 key, const std::span<const Dependency> dependencies,
                        const ShaderBinaries& binaries)
        {
            EntryWriter writer;
            writer.Write(FileMagic);
            writer.Write(FormatVersion);
            writer.Write(key);
            writer.Write(static_cast<u32>(dependencies.size()));
            for (const Dependency& dependency : dependencies)
            {
                writer.WriteString(dependency.Path);
                writer.Write(dependency.Hash);
            }
            writer.WriteWords(binaries.Vertex);
            writer.WriteWords(binaries.Fragment);
            writer.WriteWords(binaries.Compute);

            if (const Result<> written = WriteFileAtomic(file, writer.GetBytes()); !written)
                CORE_WARN("ShaderCache: {}", written.error());
        }

        void Touch(const fs::path& file)
        {
            std::error_code error;
            fs::last_write_time(file, fs::file_time_type::clock::now(), error);
        }

        void Trim(const fs::path& directory, const u64 maxBytes)
        {
            struct CachedFile
            {
                fs::path Path;
                fs::file_time_type LastUse;
                u64 Size = 0;
            };

            std::vector<CachedFile> files;
            u64 total = 0;

            std::error_code error;
            for (fs::directory_iterator it(directory, error), end; !error && it != end; it.increment(error))
            {
                if (it->path().extension() != EntryExtension) continue;

                std::error_code fileError;
                const u64 size = it->file_size(fileError);
                const fs::file_time_type lastUse = it->last_write_time(fileError);
                if (fileError) continue;

                files.push_back({ .Path = it->path(), .LastUse = lastUse, .Size = size });
                total += size;
            }

            if (total <= maxBytes) return;

            std::ranges::sort(files, {}, &CachedFile::LastUse);

            usize removed = 0;
            for (const CachedFile& file : files)
            {
                if (total <= maxBytes) break;

                std::error_code removeError;
                if (fs::remove(file.Path, removeError))
                {
                    total -= file.Size;
                    ++removed;
                }
            }

            CORE_DEBUG("ShaderCache: removed {} least recently used entries, {} KiB left", removed, total / 1024);
        }
    }

    void ShaderCache::Enable(const fs::path& directory, const u64 maxBytes)
    {
        std::error_code error;
        fs::create_directories(directory, error);
        if (error)
        {
            CORE_WARN("ShaderCache: cannot create '{}', shaders compile on every start: {}",
                      ToGenericUtf8(directory), error.message());
            return;
        }

        Trim(directory, maxBytes);

        const std::scoped_lock lock(s_Mutex);
        s_Directory = directory;
        CORE_DEBUG("ShaderCache: using '{}'", ToGenericUtf8(directory));
    }

    void ShaderCache::Disable()
    {
        const std::scoped_lock lock(s_Mutex);
        s_Directory.clear();
    }

    bool ShaderCache::IsEnabled() { return !GetDirectory().empty(); }

    ShaderBinaries ShaderCache::GetOrCompile(const ShaderSource& source)
    {
        const fs::path directory = GetDirectory();
        if (directory.empty() || source.Code.empty())
            return RenderBackend::Get().CompileShader(source);

        const u64 key = MakeKey(source);
        const fs::path file = directory / std::format("{:016x}{}", key, EntryExtension);

        if (std::optional<Entry> entry = ReadEntry(file, key); entry && AreCurrent(entry->Dependencies))
        {
            Touch(file);
            return std::move(entry->Binaries);
        }

        const std::vector<Dependency> dependencies = CollectDependencies(source);
        ShaderBinaries binaries = RenderBackend::Get().CompileShader(source);

        WriteEntry(file, key, dependencies, binaries);
        CORE_TRACE("ShaderCache: compiled '{}' and stored it", ToGenericUtf8(source.Path.filename()));
        return binaries;
    }
}
