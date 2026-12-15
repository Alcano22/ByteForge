#include "Engine/Assets/Model.h"
#include "Engine/Core/Log.h"
#include "Engine/Core/Utf8.h"
#include "Engine/Scene/Components.h"
#include "Engine/Scene/Entity.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Renderer/MeshTangents.h"
#include "Renderer/ColorSpace.h"

#include <fastgltf/core.hpp>
#include <fastgltf/tools.hpp>
#include <fastgltf/types.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <format>
#include <limits>
#include <utility>
#include <variant>

namespace ByteForge
{
    namespace
    {
        constexpr u64 MeshIdSalt     = 0x6d65736800000000ull; // "mesh"
        constexpr u64 MaterialIdSalt = 0x6d61746c00000000ull; // "matl"
        constexpr u64 TextureIdSalt  = 0x7465787400000000ull; // "text"

        u64 Mix(u64 value)
        {
            value ^= value >> 30;
            value *= 0xbf58476d1ce4e5b9ull;
            value ^= value >> 27;
            value *= 0x94d049bb133111ebull;
            value ^= value >> 31;
            return value;
        }

        std::string ErrorText(const fastgltf::Error error)
        {
            return std::string(fastgltf::getErrorMessage(error));
        }

        Result<fastgltf::Asset> LoadAsset(const std::span<const std::byte> file)
        {
            auto data = fastgltf::GltfDataBuffer::FromBytes(file.data(), file.size());
            if (data.error() != fastgltf::Error::None)
                return Unexpected("cannot read the file: {}", ErrorText(data.error()));

            fastgltf::Parser parser(fastgltf::Extensions::KHR_mesh_quantization |
                                    fastgltf::Extensions::KHR_texture_transform |
                                    fastgltf::Extensions::KHR_materials_emissive_strength |
                                    fastgltf::Extensions::KHR_materials_transmission |
                                    fastgltf::Extensions::KHR_materials_volume |
                                    fastgltf::Extensions::KHR_materials_clearcoat |
                                    fastgltf::Extensions::KHR_materials_sheen |
                                    fastgltf::Extensions::KHR_materials_specular |
                                    fastgltf::Extensions::KHR_materials_ior);

            auto asset = parser.loadGltf(data.get(), {}, fastgltf::Options::None);
            if (asset.error() != fastgltf::Error::None)
                return Unexpected(ErrorText(asset.error()));

            return std::move(asset.get());
        }

        std::string MeshName(const fastgltf::Asset& asset, const usize index)
        {
            const auto& name = asset.meshes[index].name;
            return name.empty() ? std::format("Mesh {}", index) : std::string(name);
        }

        std::string MaterialName(const fastgltf::Asset& asset, const usize index)
        {
            const auto& name = asset.materials[index].name;
            return name.empty() ? std::format("Material {}", index) : std::string(name);
        }

        std::string ImageExtension(const std::string_view uri, const fastgltf::MimeType mime)
        {
            if (!uri.empty())
            {
                std::string extension = ToUtf8(PathFromUtf8(std::string(uri)).extension());
                std::ranges::transform(extension, extension.begin(),
                                       [](const char c) { return static_cast<char>(std::tolower(static_cast<u8>(c))); });
                if (extension == ".png") return ".png";
                if (extension == ".jpg" || extension == ".jpeg") return ".jpg";
            }

            switch (mime)
            {
                case fastgltf::MimeType::PNG:  return ".png";
                case fastgltf::MimeType::JPEG: return ".jpg";
                default:                       return {};
            }
        }

        ModelImageData ReadImage(const fastgltf::Asset& asset, const usize index)
        {
            const fastgltf::Image& image = asset.images[index];

            ModelImageData result;
            if (const auto* source = std::get_if<fastgltf::sources::URI>(&image.data); source != nullptr &&
                source->uri.isLocalPath())
                result.Uri = std::string(source->uri.path());

            const fastgltf::MimeType mime = std::visit([](const auto& source)
            {
                if constexpr (requires { source.mimeType; })
                    return source.mimeType;
                else
                    return fastgltf::MimeType::None;
            }, image.data);
            result.Extension = ImageExtension(result.Uri, mime);

            if (!image.name.empty())
                result.Name = std::string(image.name);
            else if (!result.Uri.empty())
                result.Name = ToUtf8(PathFromUtf8(result.Uri).stem());
            else
                result.Name = std::format("Image {}", index);

            return result;
        }

        ModelImageUsage UsageOf(const std::string_view parameter)
        {
            if (parameter == "u_NormalMap" || parameter == "u_ClearcoatNormalMap")
                return ModelImageUsage::Normal;
            if (parameter == "u_MetallicRoughnessMap" || parameter == "u_OcclusionMap" ||
                parameter == "u_ClearcoatMap" || parameter == "u_ClearcoatRoughnessMap" ||
                parameter == "u_SheenRoughnessMap")
                return ModelImageUsage::Linear;
            return ModelImageUsage::Color;
        }

        void AddTexture(const fastgltf::Asset& asset, const fastgltf::TextureInfo& info,
                        const std::string_view parameter, ModelMaterialData& material)
        {
            if (info.texCoordIndex != 0)
            {
                material.Warnings.push_back(std::format("{} uses UV set {}, only the first UV set is read",
                                                        parameter, info.texCoordIndex));
            }

            if (info.transform)
            {
                const fastgltf::TextureTransform& transform = *info.transform;
                material.Data.Parameters[std::string(parameter) + "Transform"] = glm::vec4(
                    transform.uvScale[0], transform.uvScale[1], transform.uvOffset[0], transform.uvOffset[1]);

                if (transform.rotation != 0.0f)
                    material.Warnings.push_back(std::format("the texture rotation of {} is ignored", parameter));
            }

            if (info.textureIndex >= asset.textures.size() || !asset.textures[info.textureIndex].imageIndex.has_value() ||
                asset.textures[info.textureIndex].imageIndex.value() >= asset.images.size())
            {
                material.Warnings.push_back(std::format("{} has no PNG or JPEG image and is left out", parameter));
                return;
            }

            material.Textures.push_back({
                .Parameter = std::string(parameter),
                .Image     = asset.textures[info.textureIndex].imageIndex.value()
            });
        }

        ModelMaterialData ReadMaterial(const fastgltf::Asset& asset, const usize index)
        {
            const fastgltf::Material& source = asset.materials[index];
            const auto& pbr = source.pbrData;

            ModelMaterialData material{ .Name = MaterialName(asset, index) };
            material.Data.Shader = MeshStandardShaderId;
            material.Data.DoubleSided = source.doubleSided;

            auto& parameters = material.Data.Parameters;
            parameters["u_BaseColor"] = LinearToSrgb(glm::vec4(pbr.baseColorFactor[0], pbr.baseColorFactor[1],
                                                               pbr.baseColorFactor[2], pbr.baseColorFactor[3]));
            parameters["u_Metallic"] = static_cast<f32>(pbr.metallicFactor);
            parameters["u_Roughness"] = static_cast<f32>(pbr.roughnessFactor);
            parameters["u_EmissionColor"] = glm::vec3(LinearToSrgb(glm::vec4(source.emissiveFactor[0],
                                                                             source.emissiveFactor[1],
                                                                             source.emissiveFactor[2], 1.0f)));
            parameters["u_EmissionStrength"] = static_cast<f32>(source.emissiveStrength);

            switch (source.alphaMode)
            {
                case fastgltf::AlphaMode::Opaque:
                    parameters["u_AlphaCutoff"] = 0.0f;
                    break;
                case fastgltf::AlphaMode::Mask:
                    parameters["u_AlphaCutoff"] = static_cast<f32>(source.alphaCutoff);
                    break;
                case fastgltf::AlphaMode::Blend:
                    parameters["u_AlphaCutoff"] = 0.0f;
                    material.Data.Surface = SurfaceType::Transparent;
                    material.Data.Transparency = TransparencyMode::Alpha;
                    break;
            }

            if (source.transmission)
            {
                parameters["u_Transmission"] = static_cast<f32>(source.transmission->transmissionFactor);
                parameters["u_IOR"] = static_cast<f32>(source.ior);
                if (source.volume)
                    parameters["u_Thickness"] = static_cast<f32>(source.volume->thicknessFactor);

                material.Data.Surface = SurfaceType::Transparent;
                material.Data.Transparency = TransparencyMode::Premultiplied;

                if (source.transmission->transmissionTexture.has_value())
                    material.Warnings.emplace_back("the transmission texture is not supported yet, the factor applies everywhere");
            }

            if (source.clearcoat)
            {
                const fastgltf::MaterialClearcoat& clearcoat = *source.clearcoat;
                parameters["u_Clearcoat"] = static_cast<f32>(clearcoat.clearcoatFactor);
                parameters["u_ClearcoatRoughness"] = static_cast<f32>(clearcoat.clearcoatRoughnessFactor);

                if (clearcoat.clearcoatTexture.has_value())
                    AddTexture(asset, clearcoat.clearcoatTexture.value(), "u_ClearcoatMap", material);
                if (clearcoat.clearcoatRoughnessTexture.has_value())
                    AddTexture(asset, clearcoat.clearcoatRoughnessTexture.value(), "u_ClearcoatRoughnessMap", material);
                if (clearcoat.clearcoatNormalTexture.has_value())
                {
                    AddTexture(asset, clearcoat.clearcoatNormalTexture.value(), "u_ClearcoatNormalMap", material);
                    parameters["u_ClearcoatNormalScale"] = static_cast<f32>(clearcoat.clearcoatNormalTexture->scale);
                }
            }

            if (source.sheen)
            {
                const fastgltf::MaterialSheen& sheen = *source.sheen;
                parameters["u_SheenColor"] = glm::vec3(LinearToSrgb(glm::vec4(sheen.sheenColorFactor[0],
                                                                              sheen.sheenColorFactor[1],
                                                                              sheen.sheenColorFactor[2], 1.0f)));
                parameters["u_SheenRoughness"] = static_cast<f32>(sheen.sheenRoughnessFactor);

                if (sheen.sheenColorTexture.has_value())
                    AddTexture(asset, sheen.sheenColorTexture.value(), "u_SheenColorMap", material);
                if (sheen.sheenRoughnessTexture.has_value())
                    AddTexture(asset, sheen.sheenRoughnessTexture.value(), "u_SheenRoughnessMap", material);
            }

            if (source.specular)
                material.Warnings.emplace_back("KHR_materials_specular is not supported yet, default specular is used");

            if (pbr.baseColorTexture.has_value())
                AddTexture(asset, pbr.baseColorTexture.value(), "u_BaseColorMap", material);
            if (pbr.metallicRoughnessTexture.has_value())
                AddTexture(asset, pbr.metallicRoughnessTexture.value(), "u_MetallicRoughnessMap", material);
            if (source.normalTexture.has_value())
            {
                AddTexture(asset, source.normalTexture.value(), "u_NormalMap", material);
                parameters["u_NormalScale"] = static_cast<f32>(source.normalTexture->scale);
            }
            if (source.occlusionTexture.has_value())
            {
                AddTexture(asset, source.occlusionTexture.value(), "u_OcclusionMap", material);
                parameters["u_OcclusionStrength"] = static_cast<f32>(source.occlusionTexture->strength);
            }
            if (source.emissiveTexture.has_value())
                AddTexture(asset, source.emissiveTexture.value(), "u_EmissionMap", material);

            return material;
        }

        void ReadMaterials(const fastgltf::Asset& asset, std::vector<ModelMaterialData>& materials,
                           std::vector<ModelImageData>& images)
        {
            images.reserve(asset.images.size());
            for (usize i = 0; i < asset.images.size(); ++i)
                images.push_back(ReadImage(asset, i));

            materials.reserve(asset.materials.size());
            for (usize i = 0; i < asset.materials.size(); ++i)
            {
                ModelMaterialData& material = materials.emplace_back(ReadMaterial(asset, i));
                for (const ModelTextureSlot& slot : material.Textures)
                    images[slot.Image].Usage = std::max(images[slot.Image].Usage, UsageOf(slot.Parameter));
            }
        }

        Result<std::vector<std::span<const std::byte>>> ResolveBuffers(const fastgltf::Asset& asset,
                                                                       const ModelFileReader& readFile,
                                                                       std::vector<std::vector<std::byte>>& storage)
        {
            std::vector<std::span<const std::byte>> buffers;
            buffers.reserve(asset.buffers.size());
            storage.reserve(asset.buffers.size());

            for (const fastgltf::Buffer& buffer : asset.buffers)
            {
                if (const auto* source = std::get_if<fastgltf::sources::URI>(&buffer.data))
                {
                    const std::string uri(source->uri.path());
                    Result<std::vector<std::byte>> bytes = readFile(PathFromUtf8(uri));
                    if (!bytes)
                        return Unexpected("cannot read buffer '{}': {}", uri, bytes.error());

                    const std::span<const std::byte> stored = storage.emplace_back(std::move(*bytes));
                    if (source->fileByteOffset > stored.size())
                        return Unexpected("buffer '{}' is shorter than its offset", uri);

                    buffers.push_back(stored.subspan(source->fileByteOffset));
                    continue;
                }

                buffers.push_back(std::visit([](const auto& source) -> std::span<const std::byte>
                {
                    if constexpr (requires { source.bytes.data(); source.bytes.size(); })
                    {
                        return { reinterpret_cast<const std::byte*>(source.bytes.data()),
                                 source.bytes.size() * sizeof(*source.bytes.data()) };
                    } else
                        return {};
                }, buffer.data));
            }

            return buffers;
        }

        usize ComponentSize(const fastgltf::ComponentType type)
        {
            switch (type)
            {
                case fastgltf::ComponentType::Byte:
                case fastgltf::ComponentType::UnsignedByte:  return 1;
                case fastgltf::ComponentType::Short:
                case fastgltf::ComponentType::UnsignedShort: return 2;
                case fastgltf::ComponentType::Int:
                case fastgltf::ComponentType::UnsignedInt:
                case fastgltf::ComponentType::Float:         return 4;
                case fastgltf::ComponentType::Double:        return 8;
                default:                                     return 0;
            }
        }

        usize ComponentCount(const fastgltf::AccessorType type)
        {
            switch (type)
            {
                case fastgltf::AccessorType::Scalar: return 1;
                case fastgltf::AccessorType::Vec2:   return 2;
                case fastgltf::AccessorType::Vec3:   return 3;
                case fastgltf::AccessorType::Vec4:   return 4;
                default:                             return 0;
            }
        }

        template<typename T>
        T Load(const std::byte* data)
        {
            T value;
            std::memcpy(&value, data, sizeof(T));
            return value;
        }

        f32 ReadComponent(const std::byte* data, const fastgltf::ComponentType type, const bool normalized)
        {
            switch (type)
            {
                case fastgltf::ComponentType::Byte:
                {
                    const f32 value = Load<i8>(data);
                    return normalized ? std::max(value / 127.0f, -1.0f) : value;
                }
                case fastgltf::ComponentType::UnsignedByte:
                {
                    const f32 value = Load<u8>(data);
                    return normalized ? value / 255.0f : value;
                }
                case fastgltf::ComponentType::Short:
                {
                    const f32 value = Load<i16>(data);
                    return normalized ? std::max(value / 32767.0f, -1.0f) : value;
                }
                case fastgltf::ComponentType::UnsignedShort:
                {
                    const f32 value = Load<u16>(data);
                    return normalized ? value / 65535.0f : value;
                }
                case fastgltf::ComponentType::Int:         return static_cast<f32>(Load<i32>(data));
                case fastgltf::ComponentType::UnsignedInt: return static_cast<f32>(Load<u32>(data));
                case fastgltf::ComponentType::Float:       return Load<f32>(data);
                case fastgltf::ComponentType::Double:      return static_cast<f32>(Load<f64>(data));
                default:                                   return 0.0f;
            }
        }

        struct AccessorReader
        {
            const std::byte* Data = nullptr;
            usize Stride = 0;
            usize Count = 0;
            fastgltf::ComponentType Type = fastgltf::ComponentType::Invalid;
            bool Normalized = false;

            [[nodiscard]] f32 Get(const usize element, const usize component) const
            {
                return ReadComponent(Data + element * Stride + component * ComponentSize(Type), Type, Normalized);
            }

            [[nodiscard]] u32 GetIndex(const usize element) const
            {
                const std::byte* data = Data + element * Stride;
                switch (Type)
                {
                    case fastgltf::ComponentType::UnsignedByte:  return Load<u8>(data);
                    case fastgltf::ComponentType::UnsignedShort: return Load<u16>(data);
                    case fastgltf::ComponentType::UnsignedInt:   return Load<u32>(data);
                    default:                                     return std::numeric_limits<u32>::max();
                }
            }
        };

        Result<AccessorReader> ReadAccessor(const fastgltf::Asset& asset,
                                            const std::span<const std::span<const std::byte>> buffers,
                                            const usize index, const usize expectedComponents)
        {
            if (index >= asset.accessors.size())
                return Unexpected("accessor {} does not exist", index);

            const fastgltf::Accessor& accessor = asset.accessors[index];
            if (accessor.sparse.has_value())
                return Unexpected("accessor {} is sparse, which is not supported", index);
            if (!accessor.bufferViewIndex.has_value() || *accessor.bufferViewIndex >= asset.bufferViews.size())
                return Unexpected("accessor {} has no data", index);

            const usize components = ComponentCount(accessor.type);
            const usize componentSize = ComponentSize(accessor.componentType);
            if (components != expectedComponents || componentSize == 0)
                return Unexpected("accessor {} has an unexpected type", index);

            const fastgltf::BufferView& view = asset.bufferViews[*accessor.bufferViewIndex];
            if (view.bufferIndex >= buffers.size())
                return Unexpected("accessor {} refers to a missing buffer", index);

            const std::span<const std::byte> buffer = buffers[view.bufferIndex];
            const usize elementSize = components * componentSize;
            const usize stride = view.byteStride.has_value() ? *view.byteStride : elementSize;
            const usize needed = accessor.count == 0 ? 0 : stride * (accessor.count - 1) + elementSize;

            if (view.byteOffset + view.byteLength > buffer.size() || accessor.byteOffset + needed > view.byteLength)
                return Unexpected("accessor {} reaches past the end of its buffer", index);

            return AccessorReader{
                .Data       = buffer.data() + view.byteOffset + accessor.byteOffset,
                .Stride     = stride,
                .Count      = accessor.count,
                .Type       = accessor.componentType,
                .Normalized = accessor.normalized
            };
        }

        void ComputeNormals(std::vector<MeshVertex>& vertices, const u32 first, const std::span<const u32> triangles)
        {
            for (usize i = first; i < vertices.size(); ++i)
                vertices[i].Normal = glm::vec3(0.0f);

            for (usize i = 0; i + 2 < triangles.size(); i += 3)
            {
                MeshVertex& a = vertices[triangles[i]];
                MeshVertex& b = vertices[triangles[i + 1]];
                MeshVertex& c = vertices[triangles[i + 2]];

                const glm::vec3 face = glm::cross(b.Position - a.Position, c.Position - a.Position);
                a.Normal += face;
                b.Normal += face;
                c.Normal += face;
            }

            for (usize i = first; i < vertices.size(); ++i)
            {
                const f32 length = glm::length(vertices[i].Normal);
                vertices[i].Normal = length > 1e-12f ? vertices[i].Normal / length : glm::vec3(0.0f, 1.0f, 0.0f);
            }
        }

        Result<> AppendPrimitive(const fastgltf::Asset& asset,
                                 const std::span<const std::span<const std::byte>> buffers,
                                 const fastgltf::Primitive& primitive, const f32 scale, ModelMeshData& mesh)
        {
            std::optional<usize> positionIndex, normalIndex, texCoordIndex, tangentIndex;
            for (const auto& attribute : primitive.attributes)
            {
                if (attribute.name == "POSITION")
                    positionIndex = attribute.accessorIndex;
                else if (attribute.name == "NORMAL")
                    normalIndex = attribute.accessorIndex;
                else if (attribute.name == "TEXCOORD_0")
                    texCoordIndex = attribute.accessorIndex;
                else if (attribute.name == "TANGENT")
                    tangentIndex = attribute.accessorIndex;
            }

            if (!positionIndex)
                return Unexpected("a primitive has no positions");

            const Result<AccessorReader> positions = ReadAccessor(asset, buffers, *positionIndex, 3);
            if (!positions)
                return Unexpected(positions.error());

            std::optional<AccessorReader> normals;
            if (normalIndex)
            {
                const Result<AccessorReader> read = ReadAccessor(asset, buffers, *normalIndex, 3);
                if (!read || read->Count != positions->Count)
                    return Unexpected("the normals do not match the positions: {}", read ? "wrong count" : read.error());
                normals = *read;
            }

            std::optional<AccessorReader> texCoords;
            if (texCoordIndex)
            {
                const Result<AccessorReader> read = ReadAccessor(asset, buffers, *texCoordIndex, 2);
                if (!read || read->Count != positions->Count)
                    return Unexpected("the UVs do not match the positions: {}", read ? "wrong count" : read.error());
                texCoords = *read;
            }

            std::optional<AccessorReader> tangents;
            if (tangentIndex && normals)
            {
                const Result<AccessorReader> read = ReadAccessor(asset, buffers, *tangentIndex, 4);
                if (!read || read->Count != positions->Count)
                    return Unexpected("the tangents do not match the positions: {}", read ? "wrong count" : read.error());
                tangents = *read;
            }

            std::vector<MeshVertex> vertices;
            vertices.reserve(positions->Count);
            for (usize i = 0; i < positions->Count; ++i)
            {
                MeshVertex vertex;
                vertex.Position = glm::vec3(positions->Get(i, 0), positions->Get(i, 1), positions->Get(i, 2)) * scale;
                if (normals)
                    vertex.Normal = glm::vec3(normals->Get(i, 0), normals->Get(i, 1), normals->Get(i, 2));
                if (texCoords)
                    vertex.TexCoord = glm::vec2(texCoords->Get(i, 0), texCoords->Get(i, 1));
                if (tangents)
                {
                    vertex.Tangent = glm::vec4(tangents->Get(i, 0), tangents->Get(i, 1), tangents->Get(i, 2),
                                               tangents->Get(i, 3) < 0.0f ? -1.0f : 1.0f);
                }
                vertices.push_back(vertex);
            }

            std::vector<u32> triangles;
            if (primitive.indicesAccessor.has_value())
            {
                const Result<AccessorReader> indices = ReadAccessor(asset, buffers, *primitive.indicesAccessor, 1);
                if (!indices)
                    return Unexpected(indices.error());

                triangles.reserve(indices->Count);
                for (usize i = 0; i < indices->Count; ++i)
                {
                    const u32 index = indices->GetIndex(i);
                    if (index >= positions->Count)
                        return Unexpected("an index points past the vertices");
                    triangles.push_back(index);
                }
            } else
            {
                triangles.reserve(positions->Count);
                for (usize i = 0; i < positions->Count; ++i)
                    triangles.push_back(static_cast<u32>(i));
            }

            if (triangles.size() % 3 != 0)
                return Unexpected("a triangle list has {} indices, which is not a multiple of 3", triangles.size());

            if (!normals)
                ComputeNormals(vertices, 0, triangles);

            if (!tangents)
                GenerateTangents(vertices, triangles);

            if (mesh.Vertices.size() + vertices.size() > std::numeric_limits<u32>::max())
                return Unexpected("the mesh has too many vertices");

            const auto first = static_cast<u32>(mesh.Vertices.size());
            mesh.Vertices.insert(mesh.Vertices.end(), vertices.begin(), vertices.end());

            mesh.Submeshes.push_back({
                .First = static_cast<u32>(mesh.Indices.size()),
                .Count = static_cast<u32>(triangles.size())
            });

            std::optional<usize> material;
            if (primitive.materialIndex.has_value() && primitive.materialIndex.value() < asset.materials.size())
                material = primitive.materialIndex.value();
            mesh.SubmeshMaterials.push_back(material);

            for (const u32 index : triangles)
                mesh.Indices.push_back(first + index);

            return {};
        }

        void Decompose(const glm::mat4& matrix, ModelNode& node)
        {
            node.Position = glm::vec3(matrix[3]);

            const glm::vec3 axes[3] = { glm::vec3(matrix[0]), glm::vec3(matrix[1]), glm::vec3(matrix[2]) };
            node.Scale = { glm::length(axes[0]), glm::length(axes[1]), glm::length(axes[2]) };

            if (glm::determinant(glm::mat3(matrix)) < 0.0f)
                node.Scale.x = -node.Scale.x;

            if (std::abs(node.Scale.x) < 1e-8f || std::abs(node.Scale.y) < 1e-8f || std::abs(node.Scale.z) < 1e-8f)
                return;

            const glm::mat3 rotation(axes[0] / node.Scale.x, axes[1] / node.Scale.y, axes[2] / node.Scale.z);
            node.Rotation = glm::normalize(glm::quat_cast(rotation));
        }

        void AddNode(const fastgltf::Asset& asset, const usize index, const std::optional<usize> parent,
                     const f32 scale, ModelData& model, std::vector<bool>& visited)
        {
            if (index >= asset.nodes.size() || visited[index]) return;
            visited[index] = true;

            const fastgltf::Node& source = asset.nodes[index];

            const fastgltf::math::fmat4x4 local = fastgltf::getTransformMatrix(source);
            glm::mat4 matrix;
            for (glm::length_t column = 0; column < 4; ++column)
                for (glm::length_t row = 0; row < 4; ++row)
                    matrix[column][row] = local[static_cast<usize>(column)][static_cast<usize>(row)];

            ModelNode node;
            node.Name = source.name.empty() ? std::format("Node {}", index) : std::string(source.name);
            node.Parent = parent;
            Decompose(matrix, node);
            node.Position *= scale;

            if (source.meshIndex.has_value() && *source.meshIndex < model.Meshes.size())
                node.MeshIndex = *source.meshIndex;

            const usize self = model.Nodes.size();
            model.Nodes.push_back(std::move(node));

            for (const usize child : source.children)
                AddNode(asset, child, self, scale, model, visited);
        }

        std::vector<usize> FindRoots(const fastgltf::Asset& asset)
        {
            if (!asset.scenes.empty())
            {
                const usize scene = asset.defaultScene.has_value() && *asset.defaultScene < asset.scenes.size()
                                  ? *asset.defaultScene : 0;
                return { asset.scenes[scene].nodeIndices.begin(), asset.scenes[scene].nodeIndices.end() };
            }

            std::vector<bool> isChild(asset.nodes.size(), false);
            for (const fastgltf::Node& node : asset.nodes)
                for (const usize child : node.children)
                    if (child < isChild.size())
                        isChild[child] = true;

            std::vector<usize> roots;
            for (usize i = 0; i < asset.nodes.size(); ++i)
                if (!isChild[i])
                    roots.push_back(i);
            return roots;
        }
    }

    Result<ModelData> ParseModel(const std::span<const std::byte> file, const ModelFileReader& readFile,
                                 const f32 importScale)
    {
        if (!std::isfinite(importScale) || importScale <= 0.0f)
            return Unexpected("the import scale must be positive");

        Result<fastgltf::Asset> asset = LoadAsset(file);
        if (!asset)
            return Unexpected(asset.error());

        std::vector<std::vector<std::byte>> storage;
        const Result<std::vector<std::span<const std::byte>>> buffers = ResolveBuffers(*asset, readFile, storage);
        if (!buffers)
            return Unexpected(buffers.error());

        ModelData model;
        model.Meshes.reserve(asset->meshes.size());

        for (usize i = 0; i < asset->meshes.size(); ++i)
        {
            ModelMeshData& mesh = model.Meshes.emplace_back();
            mesh.Name = MeshName(*asset, i);

            usize skipped = 0;
            for (const fastgltf::Primitive& primitive : asset->meshes[i].primitives)
            {
                if (primitive.type != fastgltf::PrimitiveType::Triangles)
                {
                    ++skipped;
                    continue;
                }

                if (const Result<> appended = AppendPrimitive(*asset, *buffers, primitive, importScale, mesh); !appended)
                    return Unexpected("mesh '{}': {}", mesh.Name, appended.error());
            }

            if (skipped > 0)
            {
                CORE_WARN("Model: mesh '{}' has {} primitive(s) that are not triangles, they are left out",
                          mesh.Name, skipped);
            }
        }

        ReadMaterials(*asset, model.Materials, model.Images);

        std::vector<bool> visited(asset->nodes.size(), false);
        for (const usize root : FindRoots(*asset))
            AddNode(*asset, root, std::nullopt, importScale, model, visited);

        return model;
    }

    Result<ModelInfo> ReadModelInfo(const std::span<const std::byte> file)
    {
        const Result<fastgltf::Asset> asset = LoadAsset(file);
        if (!asset)
            return Unexpected(asset.error());

        ModelInfo info;
        info.MeshNames.reserve(asset->meshes.size());
        for (usize i = 0; i < asset->meshes.size(); ++i)
            info.MeshNames.push_back(MeshName(*asset, i));

        ReadMaterials(*asset, info.Materials, info.Images);
        return info;
    }

    UUID GetModelMeshId(const UUID model, const usize meshIndex)
    {
        const u64 id = Mix(static_cast<u64>(model) ^ (MeshIdSalt + meshIndex));
        return UUID(id != 0 ? id : 1);
    }

    UUID GetModelMaterialId(const UUID model, const usize materialIndex)
    {
        const u64 id = Mix(static_cast<u64>(model) ^ (MaterialIdSalt + materialIndex));
        return UUID(id != 0 ? id : 1);
    }

    UUID GetModelTextureId(const UUID model, const usize imageIndex)
    {
        const u64 id = Mix(static_cast<u64>(model) ^ (TextureIdSalt + imageIndex));
        return UUID(id != 0 ? id : 1);
    }

    Result<std::vector<std::byte> > ReadModelImage(const std::span<const std::byte> file,
                                                   const ModelFileReader& readFile, const usize imageIndex)
    {
        const Result<fastgltf::Asset> asset = LoadAsset(file);
        if (!asset)
            return Unexpected(asset.error());

        if (imageIndex >= asset->images.size())
            return Unexpected("the model has no image {}", imageIndex);

        const fastgltf::Image& image = asset->images[imageIndex];

        if (const auto* view = std::get_if<fastgltf::sources::BufferView>(&image.data))
        {
            std::vector<std::vector<std::byte>> storage;
            const Result<std::vector<std::span<const std::byte>>> buffers = ResolveBuffers(*asset, readFile, storage);
            if (!buffers)
                return Unexpected(buffers.error());

            if (view->bufferViewIndex >= asset->bufferViews.size())
                return Unexpected("image {} points to a missing buffer view", imageIndex);

            const fastgltf::BufferView& bufferView = asset->bufferViews[view->bufferViewIndex];
            if (bufferView.bufferIndex >= buffers->size())
                return Unexpected("image {} points to a missing buffer", imageIndex);

            const std::span<const std::byte> buffer = (*buffers)[bufferView.bufferIndex];
            if (bufferView.byteOffset > buffer.size() || bufferView.byteLength > buffer.size() - bufferView.byteOffset)
                return Unexpected("image {} reaches past the end of its buffer", imageIndex);

            const std::span<const std::byte> bytes = buffer.subspan(bufferView.byteOffset, bufferView.byteLength);
            return std::vector<std::byte>(bytes.begin(), bytes.end());
        }

        std::vector<std::byte> bytes = std::visit([](const auto& source) -> std::vector<std::byte>
        {
            if constexpr (requires { source.bytes.data(); source.bytes.size(); })
            {
                const auto* data = reinterpret_cast<const std::byte*>(source.bytes.data());
                return { data, data + source.bytes.size() * sizeof(*source.bytes.data()) };
            } else
                return {};
        }, image.data);

        if (bytes.empty())
            return Unexpected("image {} is not embedded in the model", imageIndex);
        return bytes;
    }

    TextureAssetSettings GetModelTextureSettings(const ModelImageUsage usage)
    {
        TextureAssetSettings settings;
        if (usage == ModelImageUsage::Normal)
            settings.Type = TextureType::NormalMap;
        else if (usage == ModelImageUsage::Linear)
            settings.Sampling.Format = ImageFormat::RGBA8_UNORM;
        return settings;
    }

    Entity CreateModelEntities(Scene& scene, const UUID model, const ModelData& data, const std::string& name)
    {
        const Entity root = scene.CreateEntity(name);

        std::vector<Entity> entities;
        entities.reserve(data.Nodes.size());

        for (const ModelNode& node : data.Nodes)
        {
            const Entity entity = scene.CreateEntity(node.Name);
            entity.SetParent(node.Parent ? entities[*node.Parent] : root, false);

            auto& transform = entity.GetComponent<TransformComponent>();
            transform.Position = node.Position;
            transform.Rotation = node.Rotation;
            transform.Scale = node.Scale;

            if (node.MeshIndex)
                entity.AddComponent<MeshRendererComponent>().Mesh = GetModelMeshId(model, *node.MeshIndex);

            entities.push_back(entity);
        }

        return root;
    }
}
