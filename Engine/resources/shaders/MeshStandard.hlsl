// @domain Mesh

#include "ByteForge/Mesh.hlsl"

[[vk::binding(0, 1)]] Texture2D u_BaseColorMap;
[[vk::binding(1, 1)]] SamplerState u_BaseColorMapSampler;

// @tooltip Roughness in green, metallic in blue like glTF; set the texture to linear, not sRGB
[[vk::binding(2, 1)]] Texture2D u_MetallicRoughnessMap;
[[vk::binding(3, 1)]] SamplerState u_MetallicRoughnessMapSampler;

// @tooltip Ambient occlusion in red; set the texture to linear, not sRGB
[[vk::binding(4, 1)]] Texture2D u_OcclusionMap;
[[vk::binding(5, 1)]] SamplerState u_OcclusionMapSampler;

[[vk::binding(6, 1)]] Texture2D u_EmissionMap;
[[vk::binding(7, 1)]] SamplerState u_EmissionMapSampler;

[[vk::binding(8, 1)]] cbuffer MaterialUBO
{
    // @color @default(1, 1, 1, 1) @tooltip Multiplied with the base color map and the Mesh Renderer's color
    float4 u_BaseColor;
    // @range(0, 1) @default(0) @tooltip 0 for plastic, wood or stone, 1 for metal
    float u_Metallic;
    // @range(0, 1) @default(0.5) @tooltip 0 is a mirror, 1 is fully matte
    float u_Roughness;
    // @range(0, 1) @default(1) @tooltip How much the occlusion map darkens ambient light
    float u_OcclusionStrength;
    // @range(0, 1) @default(0) @tooltip Cuts out pixels whose base color alpha is below this, 0 turns it off
    float u_AlphaCutoff;
    // @color @default(0, 0, 0) @tooltip Light the surface gives off itself, lighting has no effect on it
    float3 u_EmissionColor;
    // @range(0, 20) @default(1) @tooltip Above 1 the emission glows past white, the tonemapper handles that
    float u_EmissionStrength;
};

MeshVertexOutput VSMain(MeshVertexInput input) { return MeshVertex(input); }

Surface StandardSurface(MeshVertexOutput input)
{
    const float4 baseColor = u_BaseColorMap.Sample(u_BaseColorMapSampler, input.TexCoord) * u_BaseColor;
    if (baseColor.a < u_AlphaCutoff) discard;

    const float4 metallicRoughness = u_MetallicRoughnessMap.Sample(u_MetallicRoughnessMapSampler, input.TexCoord);
    const float occlusion = u_OcclusionMap.Sample(u_OcclusionMapSampler, input.TexCoord).r;
    const float3 emission = u_EmissionMap.Sample(u_EmissionMapSampler, input.TexCoord).rgb;

    Surface surface = DefaultSurface(input);
    surface.BaseColor *= baseColor.rgb;
    surface.Metallic   = u_Metallic * metallicRoughness.b;
    surface.Roughness  = u_Roughness * metallicRoughness.g;
    surface.Occlusion  = lerp(1.0, occlusion, u_OcclusionStrength);
    surface.Emission   = emission * u_EmissionColor * u_EmissionStrength;
    return surface;
}

BYTEFORGE_SURFACE(StandardSurface)
