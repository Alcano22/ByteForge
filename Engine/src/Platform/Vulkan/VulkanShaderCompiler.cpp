#if defined(_WIN32)
    #ifndef WIN32_LEAN_AND_MEAN
        #define WIN32_LEAN_AND_MEAN
    #endif
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #include <Windows.h>
    #include <Unknwn.h>
#else
    #define __EMULATE_UUID 1
#endif

#include "Platform/Vulkan/VulkanShaderCompiler.h"
#include "Platform/Vulkan/VulkanShader.h"
#include "Platform/SharedLibrary.h"
#include "Engine/Core/Log.h"
#include "Renderer/ShaderSource.h"

#include <directx-dxc/dxcapi.h>

#include <filesystem>
#include <format>
#include <mutex>
#include <system_error>
#include <stdexcept>
#include <string>
#include <vector>

namespace ByteForge
{
    namespace
    {
        template<typename T>
        struct ComDeleter
        {
            void operator()(T* ptr) const { if (ptr) ptr->Release(); }
        };

        template<typename T>
        using ComScope = Scope<T, ComDeleter<T>>;

#if defined(_WIN32)
        constexpr const char* DxcLibraryName = "dxcompiler.dll";
#elif defined(__APPLE__)
        constexpr const char* DxcLibraryName = "libdxcompiler.dylib";
#else
        constexpr const char* DxcLibraryName = "libdxcompiler.so";
#endif

        constexpr char EngineModuleAnchor = 0;

        fs::path FindDxcLibrary()
        {
            const fs::path engine = SharedLibrary::GetPathOf(&EngineModuleAnchor);
            fs::path library = engine.parent_path() / DxcLibraryName;

            std::error_code error;
            if (!fs::is_regular_file(library, error))
            {
                throw Error("'{}' is missing, the shader compiler belongs next to '{}'",
                            ToUtf8(library), ToUtf8(engine.filename()));
            }

            return library;
        }

        template<typename T>
        ComScope<T> CreateDxcInstance(const DxcCreateInstanceProc createInstance, REFCLSID clsid)
        {
            T* raw = nullptr;
            if (FAILED(createInstance(clsid, __uuidof(T), reinterpret_cast<void**>(&raw))))
                throw Error("Failed to create DXC instance");

            return ComScope<T>(raw, ComDeleter<T>{});
        }

        const wchar_t* TargetProfile(const ShaderStage stage)
        {
            switch (stage)
            {
                case ShaderStage::Vertex:   return L"vs_6_0";
                case ShaderStage::Fragment: return L"ps_6_0";
                case ShaderStage::Compute:  return L"cs_6_0";
            }
            throw LogicError("Unknown ShaderStage");
        }

        const char* StageName(const ShaderStage stage)
        {
            switch (stage)
            {
                case ShaderStage::Vertex:   return "vertex";
                case ShaderStage::Fragment: return "fragment";
                case ShaderStage::Compute:  return "compute";
            }
            return "unknown";
        }

        constexpr u32 ArgumentsVersion = 1;
    }

    struct VulkanShaderCompiler::Impl
    {
        Scope<SharedLibrary> Library;

        ComScope<IDxcUtils> Utils;
        ComScope<IDxcCompiler3> Compiler;
        ComScope<IDxcIncludeHandler> IncludeHandler;

        std::mutex Mutex;
    };

    VulkanShaderCompiler& VulkanShaderCompiler::Get()
    {
        static VulkanShaderCompiler instance;
        return instance;
    }

    VulkanShaderCompiler::VulkanShaderCompiler()
        : m_Impl(MakeScope<Impl>())
    {
        fs::path libraryPath;
        try
        {
            libraryPath = FindDxcLibrary();
            m_Impl->Library = MakeScope<SharedLibrary>(fs::path(DxcLibraryName));
        } catch (const std::exception& e)
        {
            throw Error("The shader compiler is not available: {}", e.what());
        }

        const auto createInstance = reinterpret_cast<DxcCreateInstanceProc>(
            m_Impl->Library->GetSymbol("DxcCreateInstance"));
        if (createInstance == nullptr)
            throw Error("'{}' has no export 'DxcCreateInstance'", DxcLibraryName);

        m_Impl->Utils = CreateDxcInstance<IDxcUtils>(createInstance, CLSID_DxcUtils);
        m_Impl->Compiler = CreateDxcInstance<IDxcCompiler3>(createInstance, CLSID_DxcCompiler);

        IDxcIncludeHandler* rawHandler = nullptr;
        if (FAILED(m_Impl->Utils->CreateDefaultIncludeHandler(&rawHandler)))
            throw Error("Failed to create DXC include handler");
        m_Impl->IncludeHandler = ComScope<IDxcIncludeHandler>(rawHandler, ComDeleter<IDxcIncludeHandler>{});

        CORE_DEBUG("DXC shader compiler initialized from '{}'", ToUtf8(libraryPath));
    }

    VulkanShaderCompiler::~VulkanShaderCompiler() = default;

    const std::string& VulkanShaderCompiler::GetIdentity()
    {
        static const std::string identity = []
        {
            std::string id = std::format("dxc|spirv|vulkan1.3|vs_6_0|ps_6_0|cs_6_0|VSMain|PSMain|CSMain|args{}",
                                         ArgumentsVersion);

            try
            {
                const fs::path library = FindDxcLibrary();

                std::error_code error;
                const std::uintmax_t size = fs::file_size(library, error);
                const fs::file_time_type time = fs::last_write_time(library, error);
                id += std::format("|{}|{}", size, time.time_since_epoch().count());
            } catch (const std::exception&)
            {
                id += "|missing";
            }
            return id;
        }();
        return identity;
    }

    std::vector<u32> VulkanShaderCompiler::Compile(const ShaderSource& source, const ShaderStage stage,
                                                   const std::string& entryPoint) const
    {
        std::scoped_lock lock(m_Impl->Mutex);

        const bool fromFile = !source.Path.empty();

        const std::wstring wEntryPoint(entryPoint.begin(), entryPoint.end());

        const std::wstring path = source.Path.wstring();

        const fs::path directory = source.Path.parent_path();
        const std::wstring includeDirectory = directory.empty() ? std::wstring(L".") : directory.wstring();

        std::vector<std::wstring> defines;
        defines.reserve(source.Defines.size());
        for (const std::string& define : source.Defines)
            defines.emplace_back(define.begin(), define.end());

        std::vector<std::wstring> includeDirectories;
        includeDirectories.reserve(source.IncludeDirectories.size());
        for (const fs::path& includeRoot : source.IncludeDirectories)
            includeDirectories.push_back(includeRoot.wstring());

        std::vector<LPCWSTR> arguments;
        if (fromFile)
            arguments.push_back(path.c_str());

        arguments.insert(arguments.end(), {
            L"-E", wEntryPoint.c_str(),
            L"-T", TargetProfile(stage),
            L"-spirv",
            L"-fspv-target-env=vulkan1.3"
        });

        if (fromFile)
        {
            arguments.push_back(L"-I");
            arguments.push_back(includeDirectory.c_str());

            for (const std::wstring& includeRoot : includeDirectories)
            {
                arguments.push_back(L"-I");
                arguments.push_back(includeRoot.c_str());
            }
        }

        for (const std::wstring& define : defines)
        {
            arguments.push_back(L"-D");
            arguments.push_back(define.c_str());
        }

        const DxcBuffer sourceBuffer{
            .Ptr      = source.Code.data(),
            .Size     = source.Code.size(),
            .Encoding = DXC_CP_UTF8
        };

        IDxcResult* rawResult = nullptr;
        if (FAILED(m_Impl->Compiler->Compile(&sourceBuffer,
                                             arguments.data(),
                                             static_cast<UINT32>(arguments.size()),
                                             m_Impl->IncludeHandler.get(),
                                             IID_PPV_ARGS(&rawResult))))
            throw Error("DXC compilation call failed");

        const ComScope<IDxcResult> result(rawResult, ComDeleter<IDxcResult>{});

        IDxcBlobUtf8* rawErrors = nullptr;
        result->GetOutput(DXC_OUT_ERRORS, IID_PPV_ARGS(&rawErrors), nullptr);
        const ComScope<IDxcBlobUtf8> errors(rawErrors, ComDeleter<IDxcBlobUtf8>{});

        std::string errorText;
        if (errors && errors->GetStringLength() > 0)
            errorText = errors->GetStringPointer();

        HRESULT compileStatus = S_OK;
        result->GetStatus(&compileStatus);
        if (FAILED(compileStatus))
        {
            const std::string name = fromFile ? ToUtf8(source.Path.filename()) : std::string("<inline>");
            throw Error("Shader '{}' failed to compile its {} stage ({}):\n{}",
                        name, StageName(stage), entryPoint, errorText);
        }

        if (!errorText.empty())
            CORE_WARN("[DXC] {}", errorText);

        IDxcBlob* rawObject = nullptr;
        result->GetOutput(DXC_OUT_OBJECT, IID_PPV_ARGS(&rawObject), nullptr);
        const ComScope<IDxcBlob> object(rawObject, ComDeleter<IDxcBlob>{});

        const u32* data = static_cast<const u32*>(object->GetBufferPointer());
        const usize wordCount = object->GetBufferSize() / sizeof(u32);
        return { data, data + wordCount };
    }
}
