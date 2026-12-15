#include "ByteForge/Scene.hlsl"
#include "ByteForge/MeshTransform.hlsl"
#include "ByteForge/Packing.hlsl"

#ifdef ALPHA_CUTOUT
[[vk::binding(0, 1)]] Texture2D u_BaseColorMap;
[[vk::binding(1, 1)]] SamplerState u_BaseColorMapSampler;
#endif

struct PrepassDrawData
{
    float4 ModelRows[3];
    float4 PreviousModelRows[3];
#ifdef ALPHA_CUTOUT
    float4 UVTransform;
    float4 Cutout;
#endif
};

[[vk::push_constant]] PrepassDrawData u_Prepass;

struct VSInput
{
    float3 Position : POSITION;
    float3 Normal   : NORMAL;
    float2 TexCoord : TEXCOORD0;
    float4 Tangent  : TANGENT;
};

struct VSOutput
{
    float4 Position     : SV_Position;
    float3 Normal       : NORMAL;
    float2 TexCoord     : TEXCOORD0;
    float4 CurrentClip  : CURRENTCLIP;
    float4 PreviousClip : PREVIOUSCLIP;
};

VSOutput VSMain(VSInput input)
{
    const float4x4 model = RowsToMatrix(u_Prepass.ModelRows);
    const float4 position = float4(input.Position, 1.0);
    const float4 world = mul(model, position);

    VSOutput output;
    output.Position     = mul(u_ViewProjection, world);
    output.Normal       = TransformNormal(model, input.Normal);
#ifdef ALPHA_CUTOUT
    output.TexCoord     = input.TexCoord * u_Prepass.UVTransform.xy + u_Prepass.UVTransform.zw;
#else
    output.TexCoord     = input.TexCoord;
#endif
    output.CurrentClip  = mul(u_UnjitteredViewProjection, world);
    output.PreviousClip = mul(u_PreviousViewProjection, mul(RowsToMatrix(u_Prepass.PreviousModelRows), position));
    return output;
}

struct PSOutput
{
    float2 Normal   : SV_Target0;
    float2 Velocity : SV_Target1;
};

PSOutput PSMain(VSOutput input, bool frontFace : SV_IsFrontFace)
{
#ifdef ALPHA_CUTOUT
    const float alpha = u_BaseColorMap.Sample(u_BaseColorMapSampler, input.TexCoord).a * u_Prepass.Cutout.y;
    clip(alpha - u_Prepass.Cutout.x);
#endif

    float3 normal = normalize(input.Normal);
    if (!frontFace)
        normal = -normal;

    PSOutput output;
    output.Normal = EncodeOctahedral(normal);
    output.Velocity = ClipMotion(input.CurrentClip, input.PreviousClip);
    return output;
}
