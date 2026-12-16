#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Renderer/DispatchSize.h"
#include "Engine/Renderer/Material.h"
#include "Engine/Renderer/Pipeline.h"
#include "Engine/Renderer/Shader.h"

#include <array>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace ByteForge
{
    class BYTEFORGE_API ComputeKernel
    {
    public:
        explicit ComputeKernel(const Ref<Shader>& shader);

        [[nodiscard]] static Ref<ComputeKernel> Create(const Ref<Shader>& shader);
        [[nodiscard]] static Ref<ComputeKernel> Load(const fs::path& path, std::vector<std::string> defines = {});

        [[nodiscard]] Ref<ComputeKernel> CreateInstance() const;

        template<typename T>
        void Set(const std::string_view name, const T& value) { m_Bindings->Set(name, value); }

        [[nodiscard]] std::array<u32, 3> GetWorkgroupSize() const { return m_Pipeline->GetWorkgroupSize(); }

        [[nodiscard]] DispatchSize GroupsForThreads(const DispatchSize& threads) const
        {
            return ByteForge::GroupsForThreads(threads, GetWorkgroupSize());
        }

    private:
        explicit ComputeKernel(Ref<Pipeline> pipeline);

    private:
        friend class Renderer;

        Ref<Pipeline> m_Pipeline;
        Ref<Material> m_Bindings;
    };
}
