#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Renderer/Buffer.h"
#include "Engine/Renderer/Shader.h"
#include "Engine/Renderer/ImageFormat.h"

#include <array>
#include <cstdint>
#include <vector>

namespace ByteForge
{
    enum class PrimitiveTopology { TriangleList, TriangleStrip, LineList };
    enum class CullMode { None, Front, Back };
    enum class FrontFace { Clockwise, CounterClockwise };
    enum class BlendMode { None, Alpha, Additive, Multiply, Premultiplied };
    enum class CompareOp { Less, LessOrEqual, Always };
    enum class PolygonMode { Fill, Line };

    struct ColorAttachment
    {
        ImageFormat Format = ImageFormat::Swapchain;
        BlendMode Blend = BlendMode::None;

        bool WriteEnabled = true;
    };

    struct PipelineSpec
    {
        Ref<ByteForge::Shader> Shader;
        BufferLayout VertexLayout;
        PrimitiveTopology Topology = PrimitiveTopology::TriangleList;
        CullMode Cull = CullMode::None;
        FrontFace Front = FrontFace::Clockwise;
        PolygonMode Polygon = PolygonMode::Fill;

        std::vector<ColorAttachment> ColorAttachments{ ColorAttachment{} };
        ImageFormat DepthFormat = ImageFormat::None;

        bool DepthTest = false;
        bool DepthWrite = false;
        CompareOp DepthCompare = CompareOp::Less;
    };

    struct ComputePipelineSpec
    {
        Ref<ByteForge::Shader> Shader;
    };

    class BYTEFORGE_API Pipeline
    {
    public:
        virtual ~Pipeline() = default;

        [[nodiscard]] virtual ShaderKind GetKind() const = 0;

        [[nodiscard]] virtual std::array<u32, 3> GetWorkgroupSize() const = 0;

        static Ref<Pipeline> Create(const PipelineSpec& spec);
        static Ref<Pipeline> CreateCompute(const ComputePipelineSpec& spec);
    };
}
