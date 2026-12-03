#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Core/NonCopyable.h"
#include "Engine/Assets/MaterialAsset.h"
#include "Engine/Renderer/Camera.h"
#include "Engine/Renderer/ImageFormat.h"
#include "Engine/Renderer/Light2D.h"
#include "Engine/Renderer/Material.h"
#include "Engine/Renderer/Mesh.h"
#include "Engine/Renderer/Shader.h"
#include "Engine/Renderer/Pipeline.h"
#include "Engine/Renderer/Texture2D.h"
#include "Engine/Renderer/SubTexture2D.h"

#include <glm/glm.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <span>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ByteForge
{
    struct Renderer2DSpec
    {
        ImageFormat ColorFormat = ImageFormat::Swapchain;
        ImageFormat DepthFormat = ImageFormat::None;

        ImageFormat EntityIdFormat = ImageFormat::None;

        u32 MaxQuads = 20000;
    };

    struct Renderer2DStats
    {
        u32 DrawCalls = 0;
        u32 Quads = 0;
        u32 DroppedQuads = 0;
    };

    class BYTEFORGE_API Renderer2D : NonCopyable
    {
    public:
        explicit Renderer2D(const Renderer2DSpec& spec = {});

        void BeginScene(const Camera& camera, std::span<const Light2D> lights = {});
        void EndScene();

        void DrawQuad(const glm::vec3& position, const glm::vec2& size, const glm::vec4& color);
        void DrawQuad(const glm::vec3& position, const glm::vec2& size, const Ref<Texture2D>& texture,
                      const glm::vec4& tint = glm::vec4(1.0f));
        void DrawQuad(const glm::vec3& position, const glm::vec2& size, const Ref<SubTexture2D>& subTexture,
                      const glm::vec4& tint = glm::vec4(1.0f));
        void DrawQuad(const glm::vec3& position, const glm::vec2& size, const Ref<Texture2D>& texture,
                      const glm::vec2& uvMin, const glm::vec2& uvMax, const glm::vec4& tint = glm::vec4(1.0f));

        void DrawRotatedQuad(const glm::vec3& position, const glm::vec2& size, f32 rotation,
                             const glm::vec4& color, u32 entityId = 0);
        void DrawRotatedQuad(const glm::vec3& position, const glm::vec2& size, f32 rotation,
                             const Ref<Texture2D>& texture, const glm::vec4& tint = glm::vec4(1.0f),
                             u32 entityId = 0);
        void DrawRotatedQuad(const glm::vec3& position, const glm::vec2& size, f32 rotation,
                             const Ref<SubTexture2D>& subTexture, const glm::vec4& tint = glm::vec4(1.0f),
                             u32 entityId = 0);
        void DrawRotatedQuad(const glm::vec3& position, const glm::vec2& size, f32 rotation,
                             const Ref<Texture2D>& texture, const glm::vec2& uvMin, const glm::vec2& uvMax,
                             const glm::vec4& tint = glm::vec4(1.0f), u32 entityId = 0);

        void DrawRotatedQuad(const glm::vec3& position, const glm::vec2& size, f32 rotation,
                             const Ref<Texture2D>& texture, const glm::vec2& uvMin, const glm::vec2& uvMax,
                             const glm::vec4& tint, const Ref<MaterialAsset>& material, u32 entityId = 0);

        void DrawQuad(const glm::mat4& transform, const Ref<Texture2D>& texture, const glm::vec2& uvMin,
                      const glm::vec2& uvMax, const glm::vec4& tint, const Ref<MaterialAsset>& material,
                      u32 entityId = 0);

        [[nodiscard]] const Ref<Texture2D>& GetWhiteTexture() const { return m_WhiteTexture; }

        [[nodiscard]] const Renderer2DStats& GetStats() const { return m_Stats; }
        [[nodiscard]] u32 GetCapacity() const { return m_Capacity; }

    private:
        void SubmitQuad(const glm::vec3& position, const glm::vec2& size, f32 rotation,
                        const Ref<Texture2D>& texture, const glm::vec2& uvMin, const glm::vec2& uvMax,
                        const glm::vec4& color, const Ref<MaterialAsset>& material, u32 entityId);

        void AppendQuad(const std::array<glm::vec3, 4>& positions, const Ref<Texture2D>& texture,
                        const glm::vec2& uvMin, const glm::vec2& uvMax, const glm::vec4& color,
                        const Ref<MaterialAsset>& material, u32 entityId);

        void Flush();

        void CreateBuffers(u32 capacity);
        [[nodiscard]] bool Grow();

        struct DrawShader
        {
            Ref<Shader> Program;
            Ref<Pipeline> Pipeline;
            bool IsError = false;
        };

        [[nodiscard]] DrawShader ResolveShader(const MaterialAsset& asset);
        [[nodiscard]] Ref<Pipeline> CreatePipeline(const Ref<Shader>& program, BlendMode blend) const;
        void ReportShaderProblem(const MaterialAsset& asset, std::string_view problem);

        [[nodiscard]] Ref<Material> GetMaterial(const Ref<MaterialAsset>& asset, const Ref<Texture2D>& texture);
        void EvictUnusedMaterials();

        void ApplyParameters(Material& material, const MaterialAsset& asset, const Shader& program) const;

    private:
        struct Vertex
        {
            glm::vec3 Position;
            glm::vec2 UV;
            glm::vec4 Color;
            u32 EntityId;
        };

        struct MaterialKey
        {
            const MaterialAsset* Asset = nullptr;
            const Texture2D* Texture = nullptr;

            bool operator==(const MaterialKey&) const = default;
        };

        struct MaterialKeyHash
        {
            usize operator()(const MaterialKey& key) const noexcept
            {
                const usize asset = std::hash<const void*>{}(key.Asset);
                const usize texture = std::hash<const void*>{}(key.Texture);
                constexpr usize Golden = static_cast<usize>(0x9E3779B97F4A7C15ull);
                return asset ^ (texture + Golden + (asset << 6) + (asset >> 2));
            }
        };

        struct MaterialEntry
        {
            std::weak_ptr<MaterialAsset> Asset;
            std::weak_ptr<Texture2D> Texture;
            std::weak_ptr<Shader> Program;
            Ref<Material> Instance;
        };

        struct PipelineEntry
        {
            std::weak_ptr<Shader> Program;
            Ref<Pipeline> Pipeline;
        };

        Renderer2DSpec m_Spec;

        Ref<VertexBuffer> m_VertexBuffer;
        Ref<Mesh> m_Mesh;
        Ref<Texture2D> m_WhiteTexture;
        std::unordered_map<MaterialKey, MaterialEntry, MaterialKeyHash> m_Materials;

        std::unordered_map<const Shader*, PipelineEntry> m_Pipelines;
        Ref<Shader> m_ErrorShader;
        Ref<Pipeline> m_ErrorPipeline;
        std::unordered_map<UUID, u64> m_ReportedShaders;

        std::vector<Vertex> m_Vertices;

        u32 m_Capacity = 0;
        bool m_OverflowReported = false;
        bool m_LightOverflowReported = false;

        u64 m_Frame = std::numeric_limits<u64>::max();
        u32 m_FrameQuads = 0;
        u32 m_BatchStart = 0;
        Ref<Texture2D> m_CurrentTexture;
        Ref<MaterialAsset> m_CurrentMaterial;
        bool m_InScene = false;
        bool m_LinearizeColors = false;

        Renderer2DStats m_Stats;

        static constexpr u32 VerticesPerQuad = 4;
        static constexpr u32 IndicesPerQuad = 6;
        static constexpr u32 MaxSupportedQuads =
            static_cast<u32>(std::numeric_limits<u32>::max() / (VerticesPerQuad * (9 * sizeof(f32) + sizeof(u32))));
    };
}
