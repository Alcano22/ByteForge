#pragma once

#include "Engine/Assets/ParticleSystem.h"
#include "Engine/Core/Core.h"
#include "Engine/Core/NonCopyable.h"
#include "Engine/Renderer/ImageFormat.h"

#include <entt/entt.hpp>
#include <glm/glm.hpp>

#include <array>
#include <limits>
#include <unordered_map>

namespace ByteForge
{
    class Material;
    class Mesh;
    class Pipeline;
    class Texture2D;
    class ParticleSimulation;

    struct ParticleRendererSpec
    {
        ImageFormat ColorFormat = ImageFormat::Swapchain;
        ImageFormat DepthFormat = ImageFormat::None;
        ImageFormat EntityIdFormat = ImageFormat::None;

        bool operator==(const ParticleRendererSpec&) const = default;
    };

    class ParticleRenderer : NonCopyable
    {
    public:
        static constexpr u32 GradientSamples = 32;

        explicit ParticleRenderer(const ParticleRendererSpec& spec);
        ~ParticleRenderer();

        [[nodiscard]] const ParticleRendererSpec& GetSpec() const { return m_Spec; }

        void Draw(entt::entity emitter, const ParticleSimulation& simulation, const ParticleSystemData& data,
                  const glm::mat4& emitterTransform, const Ref<Texture2D>& texture, u32 pickingId);

    private:
        struct Entry
        {
            Ref<Material> Instance;
            ParticleBlend Blend = ParticleBlend::Additive;
            u64 Frame = 0;
        };

        ParticleRendererSpec m_Spec;
        std::array<Ref<Pipeline>, 2> m_Pipelines;
        Ref<Mesh> m_Quad;

        std::unordered_map<entt::entity, Entry> m_Materials;
        u64 m_Frame = std::numeric_limits<u64>::max();
    };
}
