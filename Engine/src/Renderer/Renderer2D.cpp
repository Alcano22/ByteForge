#include "Engine/Renderer/Renderer2D.h"
#include "Engine/Renderer/Renderer.h"
#include "Renderer/ColorSpace.h"
#include "Renderer/BuiltInShaders.h"
#include "Engine/Assets/AssetManager.h"
#include "Engine/Assets/AssetRegistry.h"

#include <algorithm>
#include <array>
#include <exception>
#include <format>
#include <limits>
#include <stdexcept>
#include <vector>
#include <string>
#include <string_view>
#include <variant>

namespace ByteForge
{
    namespace
    {
        constexpr glm::vec2 WholeTextureUVMin{ 0.0f, 0.0f };
        constexpr glm::vec2 WholeTextureUVMax{ 1.0f, 1.0f };

        BufferLayout MakeVertexLayout()
        {
            return {
                { ShaderDataType::Float3, "Position" },
                { ShaderDataType::Float2, "UV"       },
                { ShaderDataType::Float4, "Color"    },
                { ShaderDataType::UInt,   "EntityId" }
            };
        }

        bool HasTexture(const Shader& program, const std::string_view name)
        {
            return std::ranges::contains(program.GetMaterialLayout().Textures, name);
        }

        bool HasValue(const Shader& program, const std::string_view name)
        {
            return std::ranges::contains(program.GetMaterialLayout().Values, name, &ShaderMaterialValue::Name);
        }

        const std::vector<std::string>& EntityIdDefines()
        {
            static const std::vector<std::string> defines{ "ENTITY_ID" };
            return defines;
        }
    }

    Renderer2D::Renderer2D(const Renderer2DSpec& spec)
        : m_Spec(spec)
    {
        static_assert(sizeof(Vertex) == 9 * sizeof(f32) + sizeof(u32),
                      "Vertex must be tightly packed to match the buffer layout");

        if (spec.MaxQuads == 0 || spec.MaxQuads > MaxSupportedQuads)
        {
            throw LogicError("Renderer2DSpec::MaxQuads must be between 1 and {}",
                             MaxSupportedQuads);
        }

        m_LinearizeColors = Renderer::StoresLinearColor(spec.ColorFormat);

        CreateBuffers(spec.MaxQuads);

        std::vector<std::string> defines;
        if (spec.EntityIdFormat != ImageFormat::None)
            defines = EntityIdDefines();

        m_ErrorShader = Shader::Load(GetBuiltInShaderPath("SpriteError.hlsl"), std::move(defines));
        m_ErrorPipeline = CreatePipeline(m_ErrorShader, BlendMode::Alpha);

        constexpr std::array<std::byte, 4> white{ std::byte{ 255 }, std::byte{ 255 },
                                                  std::byte{ 255 }, std::byte{ 255 } };
        m_WhiteTexture = Texture2D::Create(1, 1, white, { .Filter = TextureFilter::Nearest, .GenerateMips = false });
    }

    Ref<Pipeline> Renderer2D::CreatePipeline(const Ref<Shader>& program, const BlendMode blend) const
    {
        std::vector<ColorAttachment> attachments{ { .Format = m_Spec.ColorFormat, .Blend = blend } };
        if (m_Spec.EntityIdFormat != ImageFormat::None)
            attachments.push_back({ .Format = m_Spec.EntityIdFormat });

        return Pipeline::Create({
            .Shader           = program,
            .VertexLayout     = MakeVertexLayout(),
            .ColorAttachments = std::move(attachments),
            .DepthFormat      = m_Spec.DepthFormat,
            .DepthTest        = m_Spec.DepthFormat != ImageFormat::None,
            .DepthWrite       = false
        });
    }

    void Renderer2D::BeginScene(const Camera& camera, const std::span<const Light2D> lights)
    {
        if (m_InScene)
            throw LogicError("Renderer2D::BeginScene: the previous scene has not been ended with EndScene");

        const u64 frame = Renderer::GetFrameNumber();
        if (frame != m_Frame)
        {
            m_Frame = frame;
            m_FrameQuads = 0;
            m_BatchStart = 0;
            m_Stats = {};
            m_OverflowReported = false;

            EvictUnusedMaterials();
        }

        const PreparedLights2D lighting = PrepareLights2D(lights, glm::vec2(camera.GetPosition()), m_LinearizeColors);
        if (lighting.Dropped > 0 && !m_LightOverflowReported)
        {
            CORE_WARN("Renderer2D: more than {} lights in one scene, the {} farthest from the camera are left out",
                      MaxLights2D, lighting.Dropped);
            m_LightOverflowReported = true;
        }

        Renderer::BeginScene(camera, SceneLighting{ .Ambient = lighting.Ambient, .Lights2D = lighting.Lights });
        m_InScene = true;
    }

    void Renderer2D::EndScene()
    {
        if (!m_InScene)
            throw LogicError("Renderer2D::EndScene: BeginScene has not been called");

        Flush();

        m_CurrentTexture = nullptr;
        m_CurrentMaterial = nullptr;
        m_InScene = false;
    }

    void Renderer2D::DrawQuad(const glm::vec3& position, const glm::vec2& size, const glm::vec4& color)
    {
        SubmitQuad(position, size, 0.0f, m_WhiteTexture, WholeTextureUVMin, WholeTextureUVMax, color, nullptr, 0);
    }

    void Renderer2D::DrawQuad(const glm::vec3& position, const glm::vec2& size,
                              const Ref<Texture2D>& texture, const glm::vec4& tint)
    {
        SubmitQuad(position, size, 0.0f, texture, WholeTextureUVMin, WholeTextureUVMax, tint, nullptr, 0);
    }

    void Renderer2D::DrawQuad(const glm::vec3& position, const glm::vec2& size,
                              const Ref<SubTexture2D>& subTexture, const glm::vec4& tint)
    {
        if (!subTexture)
            throw LogicError("Renderer2D::DrawQuad: the sub-texture must not be null");

        SubmitQuad(position, size, 0.0f, subTexture->GetTexture(),
                   subTexture->GetUVMin(), subTexture->GetUVMax(), tint, nullptr, 0);
    }

    void Renderer2D::DrawQuad(const glm::vec3& position, const glm::vec2& size, const Ref<Texture2D>& texture,
                              const glm::vec2& uvMin, const glm::vec2& uvMax, const glm::vec4& tint)
    {
        SubmitQuad(position, size, 0.0f, texture, uvMin, uvMax, tint, nullptr, 0);
    }

    void Renderer2D::DrawRotatedQuad(const glm::vec3& position, const glm::vec2& size, const f32 rotation,
                                     const glm::vec4& color, const u32 entityId)
    {
        SubmitQuad(position, size, rotation, m_WhiteTexture,
                   WholeTextureUVMin, WholeTextureUVMax, color, nullptr, entityId);
    }

    void Renderer2D::DrawRotatedQuad(const glm::vec3& position, const glm::vec2& size, const f32 rotation,
                                     const Ref<Texture2D>& texture, const glm::vec4& tint, const u32 entityId)
    {
        SubmitQuad(position, size, rotation, texture,
                   WholeTextureUVMin, WholeTextureUVMax, tint, nullptr, entityId);
    }

    void Renderer2D::DrawRotatedQuad(const glm::vec3& position, const glm::vec2& size, const f32 rotation,
                                     const Ref<SubTexture2D>& subTexture, const glm::vec4& tint,
                                     const u32 entityId)
    {
        if (!subTexture)
            throw LogicError("Renderer2D::DrawRotatedQuad: the sub-texture must not be null");

        SubmitQuad(position, size, rotation, subTexture->GetTexture(),
                   subTexture->GetUVMin(), subTexture->GetUVMax(), tint, nullptr, entityId);
    }

    void Renderer2D::DrawRotatedQuad(const glm::vec3& position, const glm::vec2& size, const f32 rotation,
                                     const Ref<Texture2D>& texture, const glm::vec2& uvMin, const glm::vec2& uvMax,
                                     const glm::vec4& tint, const u32 entityId)
    {
        SubmitQuad(position, size, rotation, texture, uvMin, uvMax, tint, nullptr, entityId);
    }

    void Renderer2D::DrawRotatedQuad(const glm::vec3& position, const glm::vec2& size, const f32 rotation,
                                     const Ref<Texture2D>& texture, const glm::vec2& uvMin, const glm::vec2& uvMax,
                                     const glm::vec4& tint, const Ref<MaterialAsset>& material, const u32 entityId)
    {
        SubmitQuad(position, size, rotation, texture, uvMin, uvMax, tint, material, entityId);
    }

    void Renderer2D::DrawQuad(const glm::mat4& transform, const Ref<Texture2D>& texture, const glm::vec2& uvMin,
                              const glm::vec2& uvMax, const glm::vec4& tint, const Ref<MaterialAsset>& material,
                              const u32 entityId)
    {
        static constexpr std::array<glm::vec4, VerticesPerQuad> corners{{
            { -0.5f, -0.5f, 0.0f, 1.0f }, { 0.5f, -0.5f, 0.0f, 1.0f },
            {  0.5f,  0.5f, 0.0f, 1.0f }, { -0.5f, 0.5f, 0.0f, 1.0f }
        }};

        std::array<glm::vec3, VerticesPerQuad> positions;
        for (usize i = 0; i < VerticesPerQuad; ++i)
            positions[i] = glm::vec3(transform * corners[i]);

        AppendQuad(positions, texture, uvMin, uvMax, tint, material, entityId);
    }

    void Renderer2D::SubmitQuad(const glm::vec3& position, const glm::vec2& size, const f32 rotation,
                                const Ref<Texture2D>& texture, const glm::vec2& uvMin, const glm::vec2& uvMax,
                                const glm::vec4& color, const Ref<MaterialAsset>& material, const u32 entityId)
    {
        static constexpr std::array<glm::vec2, VerticesPerQuad> corners{{
            { -0.5f, -0.5f }, { 0.5f, -0.5f }, { 0.5f, 0.5f }, { -0.5f, 0.5f }
        }};

        const f32 sine = glm::sin(rotation);
        const f32 cosine = glm::cos(rotation);

        std::array<glm::vec3, VerticesPerQuad> positions;
        for (usize i = 0; i < VerticesPerQuad; ++i)
        {
            const glm::vec2 local = corners[i] * size;
            const glm::vec2 rotated{ local.x * cosine - local.y * sine, local.x * sine + local.y * cosine };
            positions[i] = { position.x + rotated.x, position.y + rotated.y, position.z };
        }

        AppendQuad(positions, texture, uvMin, uvMax, color, material, entityId);
    }

    void Renderer2D::AppendQuad(const std::array<glm::vec3, 4>& positions, const Ref<Texture2D>& texture,
                                const glm::vec2& uvMin, const glm::vec2& uvMax, const glm::vec4& color,
                                const Ref<MaterialAsset>& material, const u32 entityId)
    {
        if (!m_InScene)
            throw LogicError("Renderer2D: quads can only be drawn between BeginScene and EndScene");

        if (!texture)
            throw LogicError("Renderer2D: the texture of a quad must not be null");

        const Ref<MaterialAsset>& resolvedMaterial = material ? material : AssetManager::GetDefaultMaterial();
        if (texture != m_CurrentTexture || resolvedMaterial != m_CurrentMaterial)
        {
            Flush();
            m_CurrentTexture = texture;
            m_CurrentMaterial = resolvedMaterial;
        }

        if (m_FrameQuads == m_Capacity && !Grow())
        {
            ++m_Stats.DroppedQuads;
            if (!m_OverflowReported)
            {
                CORE_WARN("Renderer2D: more than {} quads in one frame, the rest is not drawn", m_Capacity);
                m_OverflowReported = true;
            }
            return;
        }

        const std::array<glm::vec2, VerticesPerQuad> uvs{{
            { uvMin.x, uvMax.y }, { uvMax.x, uvMax.y }, { uvMax.x, uvMin.y }, { uvMin.x, uvMin.y }
        }};

        const glm::vec4 vertexColor = m_LinearizeColors ? SrgbToLinear(color) : color;

        Vertex* vertices = &m_Vertices[static_cast<usize>(m_FrameQuads) * VerticesPerQuad];
        for (usize i = 0; i < VerticesPerQuad; ++i)
        {
            vertices[i] = {
                .Position = positions[i],
                .UV       = uvs[i],
                .Color    = vertexColor,
                .EntityId = entityId
            };
        }

        ++m_FrameQuads;
        ++m_Stats.Quads;
    }

    void Renderer2D::Flush()
    {
        const u32 quadCount = m_FrameQuads - m_BatchStart;
        if (quadCount == 0) return;

        const u32 firstVertex = m_BatchStart * VerticesPerQuad;

        m_VertexBuffer->SetData(&m_Vertices[firstVertex],
                                static_cast<u32>(quadCount * VerticesPerQuad * sizeof(Vertex)),
                                static_cast<u32>(firstVertex * sizeof(Vertex)));

        const DrawRange range{
            .Count        = quadCount * IndicesPerQuad,
            .First        = 0,
            .VertexOffset = static_cast<i32>(firstVertex)
        };
        Renderer::Submit(GetMaterial(m_CurrentMaterial, m_CurrentTexture), m_Mesh, range);

        ++m_Stats.DrawCalls;
        m_BatchStart = m_FrameQuads;
    }

    void Renderer2D::CreateBuffers(const u32 capacity)
    {
        m_VertexBuffer = VertexBuffer::Create(static_cast<u32>(capacity * VerticesPerQuad * sizeof(Vertex)));
        m_VertexBuffer->SetLayout(MakeVertexLayout());

        constexpr std::array<u32, IndicesPerQuad> pattern{ 0, 1, 2, 2, 3, 0 };

        std::vector<u32> indices(static_cast<usize>(capacity) * IndicesPerQuad);
        for (u32 quad = 0; quad < capacity; ++quad)
        {
            const u32 firstVertex = quad * VerticesPerQuad;
            const usize firstIndex = static_cast<usize>(quad) * IndicesPerQuad;

            for (usize i = 0; i < IndicesPerQuad; ++i)
                indices[firstIndex + i] = firstVertex + pattern[i];
        }

        m_Mesh = MakeRef<Mesh>(m_VertexBuffer, IndexBuffer::Create(indices));

        m_Vertices.resize(static_cast<usize>(capacity) * VerticesPerQuad);
        m_Capacity = capacity;
    }

    bool Renderer2D::Grow()
    {
        if (m_Capacity >= MaxSupportedQuads)
            return false;

        const u32 capacity = m_Capacity > MaxSupportedQuads / 2 ? MaxSupportedQuads : m_Capacity * 2;
        CreateBuffers(capacity);

        CORE_DEBUG("Renderer2D: quad budget raised to {}", capacity);
        return true;
    }

    Ref<Material> Renderer2D::GetMaterial(const Ref<MaterialAsset>& asset, const Ref<Texture2D>& texture)
    {
        const DrawShader shader = ResolveShader(*asset);
        const MaterialKey key{ .Asset = asset.get(), .Texture = texture.get() };

        Ref<Material> material;
        if (const auto it = m_Materials.find(key); it != m_Materials.end() && it->second.Asset.lock() == asset &&
            it->second.Texture.lock() == texture && it->second.Program.lock() == shader.Program)
        {
            material = it->second.Instance;
        } else
        {
            material = Material::Create(shader.Pipeline);
            m_Materials.insert_or_assign(key, MaterialEntry{
                .Asset    = asset,
                .Texture  = texture,
                .Program  = shader.Program,
                .Instance = material
            });
        }

        if (HasTexture(*shader.Program, "u_Texture"))
            material->Set("u_Texture", texture);

        if (!shader.IsError)
            ApplyParameters(*material, *asset, *shader.Program);

        return material;
    }

    Renderer2D::DrawShader Renderer2D::ResolveShader(const MaterialAsset& asset)
    {
        const DrawShader error{ .Program = m_ErrorShader, .Pipeline = m_ErrorPipeline, .IsError = true };

        const Ref<ShaderAsset>& shader = asset.GetShader();
        if (!shader)
        {
            ReportShaderProblem(asset, "it has no shader");
            return error;
        }

        if (!shader->GetProgram())
        {
            ReportShaderProblem(asset, std::format("its shader cannot be used: {}", shader->GetError()));
            return error;
        }

        if (shader->GetDomain() != ShaderDomain::Sprite)
        {
            ReportShaderProblem(asset, "its shader is not a Sprite shader");
            return error;
        }

        const bool entityIds = m_Spec.EntityIdFormat != ImageFormat::None;
        const Result<Ref<Shader>> program = entityIds ? shader->GetVariant(EntityIdDefines()) : shader->GetVariant({});
        if (!program)
        {
            ReportShaderProblem(asset, program.error());
            return error;
        }

        if (const auto it = m_Pipelines.find(program->get()); it != m_Pipelines.end() &&
            it->second.Program.lock() == *program)
        {
            if (!it->second.Pipeline)
                return error;
            return { .Program = *program, .Pipeline = it->second.Pipeline };
        }

        Ref<Pipeline> pipeline;
        try
        {
            pipeline = CreatePipeline(*program, shader->GetBlend());
        } catch (const std::exception& e)
        {
            ReportShaderProblem(asset, e.what());
        }

        m_Pipelines.insert_or_assign(program->get(), PipelineEntry{ .Program = *program, .Pipeline = pipeline });
        if (!pipeline)
            return error;

        return { .Program = *program, .Pipeline = pipeline };
    }

    void Renderer2D::ReportShaderProblem(const MaterialAsset& asset, const std::string_view problem)
    {
        const u64 revision = asset.GetShader() ? asset.GetShader()->GetRevision() : 0;

        const auto [it, inserted] = m_ReportedShaders.try_emplace(asset.GetHandle(), revision);
        if (!inserted && it->second == revision) return;
        it->second = revision;

        AssetMetadata metadata;
        const std::string name = AssetRegistry::TryGetMetadata(asset.GetHandle(), metadata)
                               ? ToGenericUtf8(metadata.Path)
                               : asset.GetHandle().IsSet() ? std::format("{:016x}", static_cast<u64>(asset.GetHandle()))
                                                           : std::string("the default material");

        CORE_ERROR("Renderer2D: '{}' is drawn magenta, {}", name, problem);
    }

    void Renderer2D::ApplyParameters(Material& material, const MaterialAsset& asset, const Shader& program) const
    {
        const MaterialData& data = asset.GetData();

        for (const ShaderProperty& property : asset.GetShader()->GetProperties())
        {
            const MaterialValue value = ResolveMaterialValue(data, property);

            if (property.Type == ShaderPropertyType::Texture)
            {
                if (!HasTexture(program, property.Name)) continue;

                const UUID handle = std::get<MaterialTexture>(value).Handle;
                const TextureAsset* texture = handle.IsSet() ? asset.FindTexture(handle) : nullptr;
                material.Set(property.Name, texture != nullptr ? texture->GetTexture() : m_WhiteTexture);
                continue;
            }

            if (!HasValue(program, property.Name)) continue;

            switch (property.Type)
            {
                case ShaderPropertyType::Float:   material.Set(property.Name, std::get<f32>(value));       break;
                case ShaderPropertyType::Int:     material.Set(property.Name, std::get<i32>(value));       break;
                case ShaderPropertyType::Vector2: material.Set(property.Name, std::get<glm::vec2>(value)); break;
                case ShaderPropertyType::Vector3: material.Set(property.Name, std::get<glm::vec3>(value)); break;
                case ShaderPropertyType::Vector4: material.Set(property.Name, std::get<glm::vec4>(value)); break;
                case ShaderPropertyType::Color:
                {
                    glm::vec4 color = std::get<glm::vec4>(value);
                    if (m_LinearizeColors)
                        color = SrgbToLinear(color);

                    if (property.HasAlpha)
                        material.Set(property.Name, color);
                    else
                        material.Set(property.Name, glm::vec3(color));
                    break;
                }
                case ShaderPropertyType::Texture:
                    break;
            }
        }
    }

    void Renderer2D::EvictUnusedMaterials()
    {
        std::erase_if(m_Materials, [](const auto& entry)
        {
            return entry.second.Asset.expired() || entry.second.Texture.use_count() <= 1 ||
                   entry.second.Program.expired();
        });

        std::erase_if(m_Pipelines, [](const auto& entry) { return entry.second.Program.expired(); });
    }
}
