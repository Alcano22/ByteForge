#include "ByteForge/Environment.hlsl"

[[vk::binding(0, 1)]] Texture2D u_Source;
[[vk::binding(1, 1)]] SamplerState u_SourceSampler;

struct PrefilterData
{
    float4 Params;
    float4 Source;
    float4 SkyColor;
    float4 HorizonColor;
    float4 GroundColor;
};

[[vk::push_constant]] PrefilterData u_Prefilter;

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

float3 FaceDirection(uint face, float2 clip)
{
    const float sc = clip.x;
    const float tc = clip.y;

    switch (face)
    {
        case 0:  return normalize(float3( 1.0, -tc, -sc));
        case 1:  return normalize(float3(-1.0, -tc,  sc));
        case 2:  return normalize(float3( sc,  1.0,  tc));
        case 3:  return normalize(float3( sc, -1.0, -tc));
        case 4:  return normalize(float3( sc, -tc,  1.0));
        default: return normalize(float3(-sc, -tc, -1.0));
    }
}

float3 SampleSource(float3 direction, float lod)
{
    if (u_Prefilter.Params.y > 0.5)
    {
        const float level = clamp(lod, 0.0, u_Prefilter.Source.x - 1.0);
        return u_Source.SampleLevel(u_SourceSampler, EquirectUV(direction), level).rgb * u_Prefilter.Params.z;
    }

    return EvaluateGradient(direction, u_Prefilter.SkyColor.rgb, u_Prefilter.HorizonColor.rgb, u_Prefilter.GroundColor.rgb);
}

float RadicalInverse(uint bits)
{
    return float(reversebits(bits)) * 2.3283064365386963e-10;
}

float3 ImportanceSampleGGX(float2 xi, float alpha)
{
    const float phi = 2.0 * EnvironmentPI * xi.x;
    const float a2 = alpha * alpha;
    const float cosTheta = sqrt((1.0 - xi.y) / (1.0 + (a2 - 1.0) * xi.y));
    const float sinTheta = sqrt(max(0.0, 1.0 - cosTheta * cosTheta));
    return float3(sinTheta * cos(phi), sinTheta * sin(phi), cosTheta);
}

float4 PSMain(VSOutput input) : SV_Target
{
    const float3 N = FaceDirection(uint(u_Prefilter.Params.w), input.Clip);
    const float roughness = u_Prefilter.Params.x;
    const float texelSolidAngle = u_Prefilter.Source.y;

    if (roughness <= 0.0)
    {
        const float faceSize = u_Prefilter.Source.z;
        const float cubeTexel = 4.0 * EnvironmentPI / (6.0 * faceSize * faceSize);
        return float4(SampleSource(N, 0.5 * log2(max(cubeTexel / texelSolidAngle, 1.0))), 1.0);
    }

    const float alpha = roughness * roughness;
    const float a2 = alpha * alpha;

    const float3 up = abs(N.y) < 0.999 ? float3(0.0, 1.0, 0.0) : float3(1.0, 0.0, 0.0);
    const float3 T = normalize(cross(up, N));
    const float3 B = cross(N, T);

    const uint count = uint(u_Prefilter.Source.w);
    float3 sum = 0.0;
    float weight = 0.0;

    [loop]
    for (uint i = 0; i < count; ++i)
    {
        const float2 xi = float2(float(i) / float(count), RadicalInverse(i));
        const float3 h = ImportanceSampleGGX(xi, alpha);
        const float3 H = T * h.x + B * h.y + N * h.z;
        const float3 L = 2.0 * dot(N, H) * H - N;

        const float NoL = dot(N, L);
        if (NoL <= 0.0) continue;

        // pdf of L is D * NoH / (4 VoH), which is D / 4 here; pick the source mip that matches its solid angle
        const float d = h.z * h.z * (a2 - 1.0) + 1.0;
        const float D = a2 / (EnvironmentPI * d * d);
        const float sampleSolidAngle = 1.0 / (float(count) * D * 0.25 + 1e-6);
        const float lod = 0.5 * log2(sampleSolidAngle / texelSolidAngle) + 1.0;

        sum += SampleSource(L, lod) * NoL;
        weight += NoL;
    }

    return float4(sum / max(weight, 1e-4), 1.0);
}
