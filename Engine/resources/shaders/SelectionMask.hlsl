#include "ByteForge/Scene.hlsl"

#ifdef SPRITE
[[vk::binding(0, 1)]] Texture2D u_Texture;
[[vk::binding(1, 1)]] SamplerState u_TextureSampler;
#endif

struct DrawData
{
    float4x4 Model;
    float4 Color;
#ifdef SPRITE
    float4 UVRect;
#endif
};

[[vk::push_constant]] DrawData u_Draw;

struct VSInput
{
    float3 Position : POSITION;
    float3 Normal   : NORMAL;
    float2 TexCoord : TEXCOORD0;
};

struct VSOutput
{
    float4 Position : SV_Position;
    float2 TexCoord : TEXCOORD0;
};

VSOutput VSMain(VSInput input)
{
    VSOutput output;
    output.Position = mul(u_ViewProjection, mul(u_Draw.Model, float4(input.Position, 1.0)));
#ifdef SPRITE
    output.TexCoord = lerp(u_Draw.UVRect.xy, u_Draw.UVRect.zw, input.TexCoord);
#else
    output.TexCoord = input.TexCoord;
#endif
    return output;
}

float4 PSMain(VSOutput input) : SV_Target
{
#ifdef SPRITE
    if (u_Texture.Sample(u_TextureSampler, input.TexCoord).a < 0.5) discard;
#endif
    return u_Draw.Color;
}
