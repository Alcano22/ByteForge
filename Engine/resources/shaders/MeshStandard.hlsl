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
    // @uvtransform(u_ClearcoatMap)
    float4 u_ClearcoatMapTransform;
    // @uvtransform(u_ClearcoatRoughnessMap)
    float4 u_ClearcoatRoughnessMapTransform;
    // @uvtransform(u_ClearcoatNormalMap)
    float4 u_ClearcoatNormalMapTransform;
    // @uvtransform(u_SheenColorMap)
    float4 u_SheenColorMapTransform;
    // @uvtransform(u_SheenRoughnessMap)
    float4 u_SheenRoughnessMapTransform;
    // @range(0, 1) @default(0) @tooltip Share of light that passes through, like glass; needs Surface Transparent, best with Blend Premultiplied
    float u_Transmission;
    // @range(1, 2.5) @default(1.5) @name IOR @tooltip How strongly light bends inside: 1.33 water, 1.5 glass, 2.4 diamond
    float u_IOR;
    // @range(0, 1) @default(0) @tooltip Distance in meters the light travels inside; 0 for thin glass that only blurs, more bends what is behind
    float u_Thickness;
    // @range(0, 1) @default(0) @tooltip A thin clear lacquer on top, like car paint or varnished wood; 0 turns it off
    float u_Clearcoat;
    // @range(0, 1) @default(0) @tooltip 0 is a mirror-like coat, 1 a frosted one
    float u_ClearcoatRoughness;
    // @range(0, 2) @default(1) @tooltip 0 turns the coat's normal map off, above 1 exaggerates it
    float u_ClearcoatNormalScale;
    // @color @default(0, 0, 0) @tooltip Soft shine at grazing angles, like velvet or cloth; black turns it off
    float3 u_SheenColor;
    // @range(0, 1) @default(0) @tooltip Low keeps the sheen tight at the edges, high spreads it over the surface
    float u_SheenRoughness;
};

// @tooltip Clearcoat strength in red; set the texture to linear, not sRGB
[[vk::binding(11, 1)]] Texture2D u_ClearcoatMap;
[[vk::binding(12, 1)]] SamplerState u_ClearcoatMapSampler;

// @tooltip Clearcoat roughness in green; set the texture to linear, not sRGB
[[vk::binding(13, 1)]] Texture2D u_ClearcoatRoughnessMap;
[[vk::binding(14, 1)]] SamplerState u_ClearcoatRoughnessMapSampler;

// @normal @tooltip Normal map of the coat alone; without one the coat follows the mesh, not the base normal map
[[vk::binding(15, 1)]] Texture2D u_ClearcoatNormalMap;
[[vk::binding(16, 1)]] SamplerState u_ClearcoatNormalMapSampler;

[[vk::binding(17, 1)]] Texture2D u_SheenColorMap;
[[vk::binding(18, 1)]] SamplerState u_SheenColorMapSampler;

// @tooltip Sheen roughness in alpha; set the texture to linear, not sRGB
[[vk::binding(19, 1)]] Texture2D u_SheenRoughnessMap;
[[vk::binding(20, 1)]] SamplerState u_SheenRoughnessMapSampler;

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

    if (u_Clearcoat > 0.0)
    {
        const float coat = u_ClearcoatMap.Sample(u_ClearcoatMapSampler, MapUV(uv, u_ClearcoatMapTransform)).r;
        const float coatRoughness = u_ClearcoatRoughnessMap.Sample(u_ClearcoatRoughnessMapSampler, MapUV(uv, u_ClearcoatRoughnessMapTransform)).g;
        const float4 coatNormal = u_ClearcoatNormalMap.Sample(u_ClearcoatNormalMapSampler, MapUV(uv, u_ClearcoatNormalMapTransform));

        surface.Clearcoat          = u_Clearcoat * coat;
        surface.ClearcoatRoughness = u_ClearcoatRoughness * coatRoughness;
        surface.ClearcoatNormal    = TangentToWorld(input, UnpackNormal(coatNormal, u_ClearcoatNormalScale, u_FlipGreen != 0));
    }

    if (any(u_SheenColor > 0.0))
    {
        const float3 sheenColor = u_SheenColorMap.Sample(u_SheenColorMapSampler, MapUV(uv, u_SheenColorMapTransform)).rgb;
        const float sheenRoughness = u_SheenRoughnessMap.Sample(u_SheenRoughnessMapSampler, MapUV(uv, u_SheenRoughnessMapTransform)).a;

        surface.SheenColor     = u_SheenColor * sheenColor;
        surface.SheenRoughness = u_SheenRoughness * sheenRoughness;
    }

    return surface;
}

BYTEFORGE_SURFACE(StandardSurface)
