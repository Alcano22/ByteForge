#include "Renderer/ParticleSimulation.h"
#include "Engine/Renderer/Renderer.h"
#include "Renderer/BuiltInShaders.h"

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>
#include <vector>

namespace ByteForge
{
    namespace
    {
        constexpr glm::vec3 Gravity{ 0.0f, -9.81f, 0.0f };

        constexpr f32 MaxStepSeconds = 0.1f;

        constexpr u64 SimulateArgumentsOffset = 12;
        constexpr u32 ArgumentWords           = 10;

        struct SimulationParams
        {
            glm::vec3 Gravity{ 0.0f };
            f32 DeltaTime = 0.0f;
            f32 Drag = 0.0f;
            u32 EmitCount = 0;
            u32 Seed = 0;
            u32 Step = 0;
            u32 Current = 0;
            u32 Capacity = 0;
        };
        static_assert(sizeof(SimulationParams) == 40, "Must match SimulationParams in ParticleSimulation.hlsl");
    }

    struct ParticleSimulation::Kernels
    {
        Ref<ComputeKernel> Begin;
        Ref<ComputeKernel> Emit;
        Ref<ComputeKernel> Simulate;
        Ref<ComputeKernel> Finish;

        static Ref<Kernels> Acquire()
        {
            static WeakRef<Kernels> shared;
            if (Ref<Kernels> kernels = shared.lock())
                return kernels;

            const auto load = [](const char* define)
            {
                return ComputeKernel::Load(GetBuiltInShaderPath("ParticleSimulation.hlsl"), { define });
            };

            auto kernels = MakeRef<Kernels>(load("BEGIN"), load("EMIT"), load("SIMULATE"), load("FINISH"));
            shared = kernels;
            return kernels;
        }
    };

    ParticleSimulation::ParticleSimulation(const u32 capacity, const u32 seed)
        : m_Kernels(Kernels::Acquire()),
          m_Begin(m_Kernels->Begin->CreateInstance()),
          m_Emit(m_Kernels->Emit->CreateInstance()),
          m_Simulate(m_Kernels->Simulate->CreateInstance()),
          m_Finish(m_Kernels->Finish->CreateInstance()),
          m_Particles(StorageBuffer::Create(capacity * ParticleStride)),
          m_DeadList(StorageBuffer::Create(capacity * sizeof(u32))),
          m_AliveLists(StorageBuffer::Create(2ull * capacity * sizeof(u32))),
          m_Counters(StorageBuffer::Create(4 * sizeof(u32))),
          m_Arguments(StorageBuffer::Create(ArgumentWords * sizeof(u32))),
          m_Capacity(capacity),
          m_Seed(seed)
    {
        std::vector<u32> free(capacity);
        std::iota(free.begin(), free.end(), 0u);
        m_DeadList->SetData(std::span<const u32>(free));

        const std::array<u32, 4> counters{ capacity, 0, 0, 0 };
        m_Counters->SetData(std::span(counters));

        const std::array<u32, ArgumentWords> arguments{};
        m_Arguments->SetData(std::span(arguments));

        m_Begin->Set("u_Counters", m_Counters);
        m_Begin->Set("u_Arguments", m_Arguments);

        for (const Ref<ComputeKernel>& kernel : { m_Emit, m_Simulate })
        {
            kernel->Set("u_Particles", m_Particles);
            kernel->Set("u_DeadList", m_DeadList);
            kernel->Set("u_AliveLists", m_AliveLists);
            kernel->Set("u_Counters", m_Counters);
        }

        m_Finish->Set("u_Counters", m_Counters);
        m_Finish->Set("u_Arguments", m_Arguments);
    }

    ParticleSimulation::~ParticleSimulation() = default;

    void ParticleSimulation::Dispatch(const ParticleSystemData& data, const glm::mat4& emitterTransform,
                                      const f32 dt, const u32 emitCount)
    {
        glm::mat4 transform{ 1.0f };
        glm::vec3 gravity = Gravity * data.GravityScale;

        if (data.Space == ParticleSpace::World)
            transform = emitterTransform;
        else if (const glm::mat3 basis(emitterTransform); std::abs(glm::determinant(basis)) > 1e-8f)
            gravity = glm::inverse(basis) * gravity;

        constexpr f32 toRadians = glm::pi<f32>() / 180.0f;

        m_Emit->Set("u_EmitterTransform", transform);
        m_Emit->Set("u_StartColor", data.StartColor);
        m_Emit->Set("u_LifetimeSpeed", glm::vec4(data.Lifetime.Min, data.Lifetime.Max,
                                                 data.Speed.Min, data.Speed.Max));
        m_Emit->Set("u_SizeRotation", glm::vec4(data.Size.Min, data.Size.Max,
                                                data.Rotation.Min * toRadians, data.Rotation.Max * toRadians));
        m_Emit->Set("u_RotationSpeedShape", glm::vec4(data.RotationSpeed.Min * toRadians,
                                                      data.RotationSpeed.Max * toRadians,
                                                      data.Shape.Radius, data.Shape.Angle * toRadians));
        m_Emit->Set("u_BoxSize", glm::vec4(data.Shape.BoxSize, data.Shape.FromSurface ? 1.0f : 0.0f));
        m_Emit->Set("u_Shape", glm::uvec4(static_cast<u32>(data.Shape.Shape), 0, 0, 0));

        const SimulationParams params{
            .Gravity   = gravity,
            .DeltaTime = std::min(dt, MaxStepSeconds),
            .Drag      = data.Drag,
            .EmitCount = std::min(emitCount, m_Capacity),
            .Seed      = m_Seed,
            .Step      = m_Step++,
            .Current   = m_Current,
            .Capacity  = m_Capacity
        };

        Renderer::Dispatch(m_Begin, params, DispatchSize{});
        Renderer::DispatchIndirect(m_Emit, params, m_Arguments, 0);
        Renderer::DispatchIndirect(m_Simulate, params, m_Arguments, SimulateArgumentsOffset);
        Renderer::Dispatch(m_Finish, params, DispatchSize{});

        m_Current = 1 - m_Current;
    }
}
