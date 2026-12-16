#include "Engine/Renderer/ComputeKernel.h"

#include <utility>

namespace ByteForge
{
    ComputeKernel::ComputeKernel(const Ref<Shader>& shader)
        : m_Pipeline(Pipeline::CreateCompute({ .Shader = shader })),
          m_Bindings(Material::Create(m_Pipeline)) {}

    ComputeKernel::ComputeKernel(Ref<Pipeline> pipeline)
        : m_Pipeline(std::move(pipeline)),
          m_Bindings(Material::Create(m_Pipeline)) {}

    Ref<ComputeKernel> ComputeKernel::Create(const Ref<Shader>& shader)
    {
        return MakeRef<ComputeKernel>(shader);
    }

    Ref<ComputeKernel> ComputeKernel::Load(const fs::path& path, std::vector<std::string> defines)
    {
        return Create(Shader::LoadCompute(path, std::move(defines)));
    }

    Ref<ComputeKernel> ComputeKernel::CreateInstance() const
    {
        return Ref<ComputeKernel>(new ComputeKernel(m_Pipeline));
    }
}
