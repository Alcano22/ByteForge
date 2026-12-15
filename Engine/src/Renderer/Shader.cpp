#include "Engine/Renderer/Shader.h"
#include "Engine/Renderer/ShaderLibrary.h"
#include "Engine/Renderer/ShaderCache.h"
#include "Renderer/RenderBackend.h"
#include "Renderer/ShaderSource.h"
#include "Engine/Core/FileSystem.h"

#include <format>
#include <fstream>
#include <iterator>
#include <mutex>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace ByteForge
{
    namespace
    {
        std::mutex s_CacheMutex;
        std::unordered_map<std::string, std::weak_ptr<Shader>> s_Cache;

        std::string MakeCacheKey(const fs::path& path, const std::vector<std::string>& defines, const ShaderKind kind)
        {
            std::string key = std::format("{}|{}", ToUtf8(path), StageExtension(StagesOf(kind).front()));
            for (const std::string& define : defines)
            {
                key += '\n';
                key += define;
            }

            if (!ShaderLibrary::IsMounted())
            {
                if (const std::optional<fs::file_time_type> time = GetLastWriteTime(path))
                    key += std::format("\n@{}", time->time_since_epoch().count());
            }
            return key;
        }

        Ref<Shader> LoadUncached(const fs::path& path, std::vector<std::string> defines, const ShaderKind kind)
        {
            if (ShaderLibrary::IsMounted())
            {
                ShaderSource source{ .Path = path, .Defines = std::move(defines), .Kind = kind };

                Result<ShaderBinaries> binaries = ShaderLibrary::Find(ToUtf8(path.filename()), source.Defines, kind);
                if (!binaries)
                    throw Error("Shader::Load: {}", binaries.error());

                source.Precompiled = std::move(*binaries);
                return RenderBackend::Get().CreateShader(source);
            }

            std::ifstream file(path, std::ios::binary);
            if (!file.is_open())
                throw Error("Shader::Load: cannot open '{}'", ToUtf8(path));

            ShaderSource source{
                .Path    = path,
                .Code    = std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()),
                .Defines = std::move(defines),
                .Kind    = kind
            };

            if (file.bad())
                throw Error("Shader::Load: cannot read '{}'", ToUtf8(path));

            source.Precompiled = ShaderCache::GetOrCompile(source);
            return RenderBackend::Get().CreateShader(source);
        }

        Ref<Shader> LoadCached(const fs::path& path, std::vector<std::string> defines, const ShaderKind kind)
        {
            const std::string key = MakeCacheKey(path, defines, kind);

            {
                const std::scoped_lock lock(s_CacheMutex);
                if (const auto it = s_Cache.find(key); it != s_Cache.end())
                {
                    if (Ref<Shader> cached = it->second.lock())
                        return cached;
                }
            }

            Ref<Shader> shader = LoadUncached(path, std::move(defines), kind);

            const std::scoped_lock lock(s_CacheMutex);
            std::erase_if(s_Cache, [](const auto& entry) { return entry.second.expired(); });
            s_Cache.insert_or_assign(key, shader);
            return shader;
        }
    }

    Ref<Shader> Shader::Create(const std::string& vertexSrc, const std::string& fragmentSrc)
    {
        return RenderBackend::Get().CreateShader(vertexSrc, fragmentSrc);
    }

    Ref<Shader> Shader::Load(const fs::path& path, std::vector<std::string> defines)
    {
        return LoadCached(path, std::move(defines), ShaderKind::Graphics);
    }

    Ref<Shader> Shader::LoadCompute(const fs::path& path, std::vector<std::string> defines)
    {
        return LoadCached(path, std::move(defines), ShaderKind::Compute);
    }

    Ref<Shader> Shader::CreateFromSource(const fs::path& path, std::string code, ShaderCompileOptions options)
    {
        ShaderSource source{
            .Path               = path,
            .Code               = std::move(code),
            .Defines            = std::move(options.Defines),
            .IncludeDirectories = std::move(options.IncludeDirectories)
        };

        source.Precompiled = ShaderCache::GetOrCompile(source);
        return RenderBackend::Get().CreateShader(source);
    }

    Ref<Shader> Shader::CreatePrecompiled(const fs::path& path, ShaderBinaries binaries)
    {
        const ShaderSource source{ .Path = path, .Precompiled = std::move(binaries) };
        return RenderBackend::Get().CreateShader(source);
    }
}
