#include "Platform/PlatformDetail.h"
#include "Platform/SharedLibrary.h"
#include "Engine/Core/Platform.h"

#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <format>
#include <stdexcept>
#include <string>
#include <vector>
#include <crt_externs.h>
#include <dlfcn.h>
#include <mach-o/dyld.h>

namespace ByteForge
{
    SharedLibrary::SharedLibrary(const fs::path& path)
        : m_Handle(dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL))
    {
        if (m_Handle == nullptr)
        {
            const char* error = dlerror();
            throw Error("Platform: cannot load '{}': {}",
                        ToUtf8(path), error != nullptr ? error : "unknown error");
        }
    }

    SharedLibrary::~SharedLibrary()
    {
        if (m_Handle != nullptr)
            dlclose(m_Handle);
    }

    void* SharedLibrary::GetSymbol(const char* name) const
    {
        return dlsym(m_Handle, name);
    }

    fs::path SharedLibrary::GetPathOf(const void* address)
    {
        Dl_info info{};
        if (dladdr(address, &info) == 0 || info.dli_fname == nullptr)
            throw Error("Platform: no loaded library contains address {}", address);

        return fs::absolute(fs::path(info.dli_fname));
    }
}

namespace ByteForge::Platform::Detail
{
    fs::path QueryExecutablePath()
    {
        u32 size = 0;
        _NSGetExecutablePath(nullptr, &size);

        std::string buffer(size, '\0');
        if (_NSGetExecutablePath(buffer.data(), &size) != 0)
            throw Error("Platform: _NSGetExecutablePath failed");

        buffer.resize(std::strlen(buffer.c_str()));

        return fs::canonical(buffer);
    }

    std::vector<std::string> QueryCommandLineArguments()
    {
        const i32 count = *_NSGetArgc();
        char** values = *_NSGetArgv();
        return std::vector<std::string>(values, values + count);
    }

    fs::path QueryUserConfigDirectory()
    {
        if (const char* home = std::getenv("HOME"); home != nullptr && *home != '\0')
            return fs::path(home) / "Library" / "Application Support";

        return QueryExecutablePath().parent_path() / "UserData";
    }

    fs::path QueryUserDataDirectory() { return QueryUserConfigDirectory(); }

    fs::path QueryUserCacheDirectory()
    {
        if (const char* home = std::getenv("HOME"); home != nullptr && *home != '\0')
            return fs::path(home) / "Library" / "Caches";

        return QueryExecutablePath().parent_path() / "UserData" / "Cache";
    }
}

namespace ByteForge::Platform
{
    Result<> MoveToTrash(const fs::path& path)
    {
        std::error_code error;
        const fs::path absolute = fs::absolute(path, error).lexically_normal();
        if (error)
            return Unexpected(error.message());

        std::string literal;
        for (const char c : absolute.native())
        {
            if (c == '\\' || c == '"')
                literal += '\\';
            literal += c;
        }

        const ProcessResult result = RunProcess({
            "osascript", "-e", std::format("tell application \"Finder\" to delete (POSIX file \"{}\")", literal)
        });

        if (result.ExitCode != 0)
            return Unexpected("Finder could not move '{}' to the trash: {}", ToUtf8(absolute), result.Output);

        return {};
    }

    Result<> ShowInFileManager(const fs::path& path)
    {
        std::error_code error;
        const fs::path absolute = fs::absolute(path, error).lexically_normal();
        if (error)
            return Unexpected(error.message());

        return LaunchProcess({ "open", "-R", absolute.string() });
    }
}
