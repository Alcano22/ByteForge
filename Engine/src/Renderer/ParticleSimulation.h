#pragma once

#include "Engine/Assets/ParticleSystem.h"
#include "Engine/Core/Core.h"
#include "Engine/Core/NonCopyable.h"
#include "Engine/Renderer/ComputeKernel.h"
#include "Engine/Renderer/StorageBuffer.h"

#include <glm/glm.hpp>

namespace ByteForge
{
    class ParticleSimulation : NonCopyable
    {
    public:
        ParticleSimulation(u32 capacity, u32 seed);
        ~ParticleSimulation();

        void Dispatch(const ParticleSystemData& data, const glm::mat4& emitterTransform, f32 dt, u32 emitCount);

        [[nodiscard]] u32 GetCapacity() const { return m_Capacity; }

        [[nodiscard]] const Ref<StorageBuffer>& GetParticles() const { return m_Particles; }
        [[nodiscard]] const Ref<StorageBuffer>& GetAliveLists() const { return m_AliveLists; }
        [[nodiscard]] const Ref<StorageBuffer>& GetArguments() const { return m_Arguments; }

        [[nodiscard]] u32 GetAliveOffset() const { return m_Current * m_Capacity; }

    public:
        static constexpr u64 ParticleStride      = 64;
        static constexpr u64 DrawArgumentsOffset = 24;

    private:
        struct Kernels;

        Ref<Kernels> m_Kernels;
        Ref<ComputeKernel> m_Begin;
        Ref<ComputeKernel> m_Emit;
        Ref<ComputeKernel> m_Simulate;
        Ref<ComputeKernel> m_Finish;

        Ref<StorageBuffer> m_Particles;
        Ref<StorageBuffer> m_DeadList;
        Ref<StorageBuffer> m_AliveLists;
        Ref<StorageBuffer> m_Counters;
        Ref<StorageBuffer> m_Arguments;

        u32 m_Capacity = 0;
        u32 m_Seed = 0;
        u32 m_Step = 0;
        u32 m_Current = 0;
    };
}
