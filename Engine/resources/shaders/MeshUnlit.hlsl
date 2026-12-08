// @domain Mesh

#include "ByteForge/Mesh.hlsl"

[[vk::binding(0, 1)]] Texture2D u_ColorMap;
[[vk::binding(1, 1)]] SamplerState u_ColorMapSampler;

[[vk::binding(2, 1)]] cbuffer MaterialUBO
{
    // @color @default(1, 1, 1) @tooltip Multiplied with the color map and the Mesh Renderer's color
    float3 u_Color;
    // @range(0, 20) @default(1) @tooltip Above 1 the color glows past white
    float u_Intensity;
    // @default(1, 1) @name Tiling @tooltip How often the color map repeats across the mesh
    float2 u_UVScale;
    // @default(0, 0) @name Offset @tooltip Shifts the color map, 1 is one full texture
    float2 u_UVOffset;
    // @toggle @name Scale With Object @tooltip Tiling counts per meter instead of per mesh, so scaled objects show the map at the same size
    int u_ScaleWithObject;
};

MeshVertexOutput VSMain(MeshVertexInput input) { return MeshVertex(input); }

float3 ShadeUnlit(MeshVertexOutput input)
{
    const float2 uv = MaterialUV(input, u_UVScale, u_UVOffset, u_ScaleWithObject != 0);
    const float4 texel = u_ColorMap.Sample(u_ColorMapSampler, uv);
    return float4(texel.rgb * u_Color * input.Tint.rgb * u_Intensity, texel.a * input.Tint.a);
}

BYTEFORGE_MESH_FRAGMENT(ShadeUnlit)
