#ifdef ALPHA_CUTOUT
[[vk::binding(0, 1)]] Texture2D u_BaseColorMap;
[[vk::binding(1, 1)]] SamplerState u_BaseColorMapSampler;
#endif

struct ShadowDrawData
{
    float4x4 LightModelViewProjection;
#ifdef ALPHA_CUTOUT
    float4 UVTransform;
    float4 Cutout;
#endif
};

[[vk::push_constant]] ShadowDrawData u_Shadow;

struct VSInput
{
    float3 Position : POSITION;
    float3 Normal   : NORMAL;
    float2 TexCoord : TEXCOORD0;
    float4 Tangent  : TANGENT;
};

struct VSOutput
{
    float4 Position : SV_Position;
    float2 TexCoord : TEXCOORD0;
};

VSOutput VSMain(VSInput input)
{
    VSOutput output;
    output.Position = mul(u_Shadow.LightModelViewProjection, float4(input.Position, 1.0));
    output.Position.z = max(output.Position.z, 0.0);
#ifdef ALPHA_CUTOUT
    output.TexCoord = input.TexCoord * u_Shadow.UVTransform.xy + u_Shadow.UVTransform.zw;
#else
    output.TexCoord = input.TexCoord;
#endif
    return output;
}

void PSMain(VSOutput input)
{
#ifdef ALPHA_CUTOUT
    const float alpha = u_BaseColorMap.Sample(u_BaseColorMapSampler, input.TexCoord).a * u_Shadow.Cutout.y;
    clip(alpha - u_Shadow.Cutout.x);
#endif
}
