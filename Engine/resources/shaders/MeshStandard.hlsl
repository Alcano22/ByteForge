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

// @normal @tooltip Tangent-space normal map, OpenGL style (green up); set the texture type to Normal Map
[[vk::binding(8, 1)]] Texture2D u_NormalMap;
[[vk::binding(9, 1)]] SamplerState u_NormalMapSampler;

[[vk::binding(10, 1)]] cbuffer MaterialUBO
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
    // @range(0, 2) @default(1) @tooltip 0 turns the normal map off, above 1 exaggerates it
    float u_NormalScale;
    // @toggle @tooltip For DirectX-style normal maps (green down), e.g. from Unreal or some Substance exports
    int u_FlipGreen;
    // @default(1, 1) @name Tiling @tooltip How often all maps repeat across the mesh; each map can add its own tiling under its texture. Keep it positive, negative values mirror the maps and the normal map then lights the wrong way
    float2 u_UVScale;
    // @default(0, 0) @name Offset @tooltip Shifts all maps, 1 is one full texture; each map can add its own offset under its texture
    float2 u_UVOffset;
    // @toggle @name Scale With Object @tooltip Tiling counts per meter instead of per mesh, so scaled objects show the maps at the same size
    int u_ScaleWithObject;
    // @uvtransform(u_BaseColorMap)
    float4 u_BaseColorMapTransform;
    // @uvtransform(u_MetallicRoughnessMap)
    float4 u_MetallicRoughnessMapTransform;
    // @uvtransform(u_OcclusionMap)
    float4 u_OcclusionMapTransform;
    // @uvtransform(u_EmissionMap)
    float4 u_EmissionMapTransform;
    // @uvtransform(u_NormalMap)
    float4 u_NormalMapTransform;
    // @range(0, 1) @default(0) @tooltip Share of light that passes through, like glass; needs Surface Transparent, best with Blend Premultiplied
    float u_Transmission;
    // @range(1, 2.5) @default(1.5) @name IOR @tooltip How strongly light bends inside: 1.33 water, 1.5 glass, 2.4 diamond
    float u_IOR;
    // @range(0, 1) @default(0) @tooltip Distance in meters the light travels inside; 0 for thin glass that only blurs, more bends what is behind
    float u_Thickness;
};

MeshVertexOutput VSMain(MeshVertexInput input) { return MeshVertex(input); }

Surface StandardSurface(MeshVertexOutput input)
{
    const float2 uv = MaterialUV(input, u_UVScale, u_UVOffset, u_ScaleWithObject != 0);

    const float4 baseColor = u_BaseColorMap.Sample(u_BaseColorMapSampler, MapUV(uv, u_BaseColorMapTransform)) * u_BaseColor;
    if (baseColor.a < u_AlphaCutoff) discard;

    const float4 metallicRoughness = u_MetallicRoughnessMap.Sample(u_MetallicRoughnessMapSampler, MapUV(uv, u_MetallicRoughnessMapTransform));
    const float occlusion = u_OcclusionMap.Sample(u_OcclusionMapSampler, MapUV(uv, u_OcclusionMapTransform)).r;
    const float3 emission = u_EmissionMap.Sample(u_EmissionMapSampler, MapUV(uv, u_EmissionMapTransform)).rgb;
    const float4 normalTexel = u_NormalMap.Sample(u_NormalMapSampler, MapUV(uv, u_NormalMapTransform));

    Surface surface       = DefaultSurface(input);
    surface.BaseColor    *= baseColor.rgb;
    surface.Metallic      = u_Metallic * metallicRoughness.b;
    surface.Roughness     = u_Roughness * metallicRoughness.g;
    surface.Occlusion     = lerp(1.0, occlusion, u_OcclusionStrength);
    surface.Emission      = emission * u_EmissionColor * u_EmissionStrength;
    surface.Normal        = TangentToWorld(input, UnpackNormal(normalTexel, u_NormalScale, u_FlipGreen != 0));
    surface.Alpha        *= baseColor.a;
    surface.Transmission  = u_Transmission;
    surface.IOR           = u_IOR;
    surface.Thickness     = u_Thickness;
    return surface;
}

BYTEFORGE_SURFACE(StandardSurface)
