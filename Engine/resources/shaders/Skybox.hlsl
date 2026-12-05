#include "ByteForge/Scene.hlsl"

[[vk::binding(0, 1)]] Texture2D u_EnvironmentMap;
[[vk::binding(1, 1)]] SamplerState u_EnvironmentMapSampler;

struct SkyboxData
{
    float4x4 InverseViewProjection;
    float4 Map;
};

[[vk::push_constant]] SkyboxData u_Skybox;

struct VSInput
{
    float3 Position : POSITION;
};

struct VSOutput
{
    float4 Position : SV_Position;
    float2 Clip     : TEXCOORD0;
};

VSOutput VSMain(VSInput input)
{
    VSOutput output;
    output.Position = float4(input.Position.xy, 0.0, 1.0);
    output.Clip     = input.Position.xy;
    return output;
}

float3 ViewDirection(float2 clip)
{
    const float4 nearPoint = mul(u_Skybox.InverseViewProjection, float4(clip, 0.0, 1.0));
    const float4 farPoint = mul(u_Skybox.InverseViewProjection, float4(clip, 1.0, 1.0));
    return normalize(farPoint.xyz / farPoint.w - nearPoint.xyz / nearPoint.w);
}

float3 SkyRadiance(float3 direction)
{
    if (u_Skybox.Map.x > 0.5)
    {
        const float2 uv = EquirectUV(IntoMap(direction, u_Skybox.Map.y, u_Skybox.Map.z));
        return u_EnvironmentMap.SampleLevel(u_EnvironmentMapSampler, uv, 0.0).rgb * u_Skybox.Map.w;
    }

    float3 color = SkyGradient(direction);

    if (u_SunDirection.w <= 1.0)
        color += u_SunColor.rgb * smoothstep(u_SunDirection.w, u_SunColor.w, dot(direction, u_SunDirection.xyz));

    return color;
}

#ifdef ENTITY_ID

struct PSOutput
{
    float4 Color    : SV_Target0;
    uint   EntityId : SV_Target1;
};

PSOutput PSMain(VSOutput input)
{
    PSOutput output;
    output.Color    = float4(SkyRadiance(ViewDirection(input.Clip)), 1.0);
    output.EntityId = 0;
    return output;
}

#else

float4 PSMain(VSOutput input) : SV_Target
{
    return float4(SkyRadiance(ViewDirection(input.Clip)), 1.0);
}

#endif
