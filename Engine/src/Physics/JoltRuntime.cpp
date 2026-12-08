#include "Physics/JoltRuntime.h"
#include "Engine/Core/Log.h"

#include <Jolt/Core/Factory.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/RegisterTypes.h>

#include <algorithm>
#include <array>
#include <cstdarg>
#include <cstdio>
#include <thread>

namespace ByteForge
{
    namespace
    {
        constexpr usize TempAllocatorSize = 16 * 1024 * 1024;
        constexpr u32 MaxWorkerThreads = 4;

        void Trace(const char* format, ...)
        {
            std::array<char, 1024> buffer{};
            va_list args;
            va_start(args, format);
            std::vsnprintf(buffer.data(), buffer.size(), format, args);
            va_end(args);
            CORE_INFO("Jolt: {}", buffer.data());
        }

#ifdef JPH_ENABLE_ASSERTS
        bool AssertFailed(const char* expression, const char* message, const char* file, const JPH::uint line)
        {
            CORE_ERROR("Jolt assertion '{}' failed at {}:{}{}{}", expression, file, line,
                       message != nullptr ? ": " : "", message != nullptr ? message : "");
            return false;
        }
#endif

        int WorkerThreads()
        {
            const u32 hardware = std::thread::hardware_concurrency();
            return static_cast<int>(std::clamp(hardware > 1 ? hardware - 1 : 1u, 1u, MaxWorkerThreads));
        }
    }

    JoltRuntime& JoltRuntime::Get()
    {
        static JoltRuntime runtime;
        return runtime;
    }

    JoltRuntime::JoltRuntime()
    {
        JPH::RegisterDefaultAllocator();
        JPH::Trace = Trace;
        JPH_IF_ENABLE_ASSERTS(JPH::AssertFailed = AssertFailed;)

        JPH::Factory::sInstance = new JPH::Factory();
        JPH::RegisterTypes();

        m_TempAllocator = MakeScope<JPH::TempAllocatorImpl>(TempAllocatorSize);
        const int threads = WorkerThreads();
        m_JobSystem = MakeScope<JPH::JobSystemThreadPool>(JPH::cMaxPhysicsJobs, JPH::cMaxPhysicsBarriers, threads);

        CORE_INFO("Jolt Physics initialized with {} worker thread(s)", threads);
    }

    JoltRuntime::~JoltRuntime()
    {
        m_JobSystem.reset();
        m_TempAllocator.reset();

        JPH::UnregisterTypes();
        delete JPH::Factory::sInstance;
        JPH::Factory::sInstance = nullptr;
    }
}
