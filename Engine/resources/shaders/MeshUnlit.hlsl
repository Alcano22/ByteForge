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
};

MeshVertexOutput VSMain(MeshVertexInput input) { return MeshVertex(input); }

float3 ShadeUnlit(MeshVertexOutput input)
{
    return u_ColorMap.Sample(u_ColorMapSampler, input.TexCoord).rgb * u_Color * input.Tint.rgb * u_Intensity;
}

BYTEFORGE_MESH_FRAGMENT(ShadeUnlit)
