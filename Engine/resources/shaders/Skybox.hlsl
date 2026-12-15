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

float2 SkyMotion(float3 direction)
{
    const float4 current = mul(u_UnjitteredViewProjection, float4(direction, 0.0));
    const float4 previous = mul(u_PreviousViewProjection, float4(direction, 0.0));
    if (abs(current.w) < 1e-5 || abs(previous.w) < 1e-5)
        return float2(0.0, 0.0);
    
    return (current.xy / current.w - previous.xy / previous.w) * 0.5;
}

#ifdef ENTITY_ID

struct PSOutput
{
    float4 Color    : SV_Target0;
    float2 Velocity : SV_Target1;
    uint   EntityId : SV_Target2;
};

#else

struct PSOutput
{
    float4 Color    : SV_Target0;
    float2 Velocity : SV_Target1;
};

#endif

PSOutput PSMain(VSOutput input)
{
    const float3 direction = ViewDirection(input.Clip);

    PSOutput output;
    output.Color = float4(SkyRadiance(direction), 1.0);
    output.Velocity = SkyMotion(direction);
#ifdef ENTITY_ID
    output.EntityId = 0;
#endif
    return output;
}
