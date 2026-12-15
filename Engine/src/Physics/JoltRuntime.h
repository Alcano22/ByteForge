#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Core/NonCopyable.h"

#include <Jolt/Jolt.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Core/TempAllocator.h>

namespace ByteForge
{
    class JoltRuntime : NonCopyable
    {
    public:
        [[nodiscard]] static JoltRuntime& Get();

        [[nodiscard]] JPH::TempAllocator& GetTempAllocator() { return *m_TempAllocator; }
        [[nodiscard]] JPH::JobSystem& GetJobSystem() { return *m_JobSystem; }

    private:
        JoltRuntime();
        ~JoltRuntime();

        Scope<JPH::TempAllocatorImpl> m_TempAllocator;
        Scope<JPH::JobSystemThreadPool> m_JobSystem;
    };
}
