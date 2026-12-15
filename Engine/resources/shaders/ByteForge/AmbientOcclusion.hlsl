#ifndef BYTEFORGE_AMBIENT_OCCLUSION_HLSL
#define BYTEFORGE_AMBIENT_OCCLUSION_HLSL

struct AmbientOcclusionData
{
    float4x4 InverseProjection;
    float4 ViewRows[3];
    float4 Params;
};

[[vk::push_constant]] AmbientOcclusionData u_AO;

static const float SkyDepth = 65000.0;

float3 ViewPosition(float2 uv, float depth)
{
    const float4 view = mul(u_AO.InverseProjection, float4(uv * 2.0 - 1.0, depth, 1.0));
    return view.xyz / view.w;
}

struct VSInput
{
    float3 Position : POSITION;
};

struct VSOutput
{
    float4 Position : SV_Position;
    float2 UV       : TEXCOORD0;
};

VSOutput VSMain(VSInput input)
{
    VSOutput output;
    output.Position = float4(input.Position.xy, 0.0, 1.0);
    output.UV = input.Position.xy * 0.5 + 0.5;
    return output;
}

#endif
