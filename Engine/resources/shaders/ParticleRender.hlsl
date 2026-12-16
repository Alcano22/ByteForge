#include "ByteForge/Scene.hlsl"
#include "ByteForge/Particle.hlsl"

#define GRADIENT_SAMPLES 32

[[vk::binding(0, 1)]] StructuredBuffer<Particle> u_Particles;
[[vk::binding(1, 1)]] StructuredBuffer<uint> u_AliveLists;
[[vk::binding(2, 1)]] Texture2D u_Texture;
[[vk::binding(3, 1)]] SamplerState u_TextureSampler;

[[vk::binding(4, 1)]] cbuffer ParticleUBO
{
    float4x4 u_EmitterTransform;
    float4 u_Flipbook;
    uint4 u_Draw;
    float4 u_ColorOverLifetime[GRADIENT_SAMPLES];
    float4 u_SizeOverLifetime[GRADIENT_SAMPLES / 4];
};

struct VSInput
{
    float3 Position : POSITION;
};

struct VSOutput
{
    float4 Position : SV_Position;
    float2 UV       : TEXCOORD0;
    float4 Color    : COLOR;
};

float4 ColorAt(const float t)
{
    const float x = t * (GRADIENT_SAMPLES - 1);
    const uint i = min(uint(x), GRADIENT_SAMPLES - 2);
    return lerp(u_ColorOverLifetime[i], u_ColorOverLifetime[i + 1], x - float(i));
}

float SizeSample(const uint i)
{
    return u_SizeOverLifetime[i / 4][i % 4];
}

float SizeAt(const float t)
{
    const float x = t * (GRADIENT_SAMPLES - 1);
    const uint i = min(uint(x), GRADIENT_SAMPLES - 2);
    return lerp(SizeSample(i), SizeSample(i + 1), x - float(i));
}

VSOutput VSMain(VSInput input, uint instance : SV_InstanceID)
{
    const Particle particle = u_Particles[u_AliveLists[u_Draw.x + instance]];
    const float t = saturate(particle.Age / max(particle.Lifetime, 1e-5));

    const float3 right = normalize(u_ViewProjection[0].xyz);
    const float3 up    = normalize(u_ViewProjection[1].xyz);

    float s;
    float c;
    sincos(particle.Rotation, s, c);

    const float2 corner = input.Position.xy;
    const float2 rotated = float2(c * corner.x + s * corner.y, c * corner.y - s * corner.x);

    const float3 center = mul(u_EmitterTransform, float4(particle.Position, 1.0)).xyz;
    const float halfSize = 0.5 * particle.Size * SizeAt(t);
    const float3 world = center + (right * rotated.x + up * rotated.y) * halfSize;

    const uint columns = max(uint(u_Flipbook.x), 1u);
    const uint rows = max(uint(u_Flipbook.y), 1u);
    const uint tiles = columns * rows;
    const uint frame = uint(t * u_Flipbook.z * float(tiles)) % tiles;
    const float2 tile = float2(frame % columns, frame / columns);

    VSOutput output;
    output.Position = mul(u_ViewProjection, float4(world, 1.0));
    output.UV       = (tile + corner * 0.5 + 0.5) / float2(columns, rows);
    output.Color    = particle.Color * ColorAt(t);
    return output;
}

float4 Shade(VSOutput input)
{
    return u_Texture.Sample(u_TextureSampler, input.UV) * input.Color;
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
    output.Color = Shade(input);
    if (output.Color.a < 0.01) discard;
    output.EntityId = u_Draw.y;
    return output;
}

#else

float4 PSMain(VSOutput input) : SV_Target
{
    return Shade(input);
}

#endif
