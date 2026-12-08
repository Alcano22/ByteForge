#include "ByteForge/AmbientOcclusion.hlsl"
#include "ByteForge/Packing.hlsl"

[[vk::binding(0, 1)]] Texture2D<float> u_Depth;
[[vk::binding(1, 1)]] Texture2D<float2> u_Normals;

static const float PI = 3.14159265359;
static const float HalfPI = 1.57079632679;
static const uint SliceCount = 3;
static const uint StepsPerSide = 4;
static const float MaxRadiusPixels = 192.0;
static const float FalloffShare = 0.615;

float InterleavedGradientNoise(float2 pixel)
{
    return frac(52.9829189 * frac(dot(pixel, float2(0.06711056, 0.00583715))));
}

float SampleHorizon(float2 sampleUV, int2 size, float3 P, float3 V, float lowCos, float falloffMul, float falloffAdd)
{
    if (any(sampleUV != saturate(sampleUV)))
        return lowCos;

    const float depth = u_Depth.Load(int3(min(int2(sampleUV * float2(size)), size - 1), 0));
    if (depth >= 1.0)
        return lowCos;

    const float3 delta = ViewPosition(sampleUV, depth) - P;
    const float distance = length(delta);
    const float weight = saturate(distance * falloffMul + falloffAdd);
    return lerp(lowCos, dot(delta, V) / max(distance, 1e-5), weight);
}

float2 PSMain(VSOutput input) : SV_Target
{
    uint width, height;
    u_Depth.GetDimensions(width, height);
    const int2 size = int2(width, height);
    const float2 texel = 1.0 / float2(size);

    const int2 pixel = clamp(int2(input.UV * float2(size)), int2(0, 0), size - 1);
    const float2 uv = (float2(pixel) + 0.5) * texel;

    const float depth = u_Depth.Load(int3(pixel, 0));
    if (depth >= 1.0)
        return float2(1.0, SkyDepth);

    const float3 P = ViewPosition(uv, depth);
    const float viewDepth = -P.z;

    const float3 worldNormal = DecodeOctahedral(u_Normals.Load(int3(pixel, 0)));
    const float3 N = normalize(float3(dot(u_AO.ViewRows[0].xyz, worldNormal),
                                      dot(u_AO.ViewRows[1].xyz, worldNormal),
                                      dot(u_AO.ViewRows[2].xyz, worldNormal)));

    const bool perspective = u_AO.Params.w > 0.5;
    const float3 V = perspective ? normalize(-P) : float3(0.0, 0.0, 1.0);

    const float pixelsPerUnit = 0.5 * float(size.y) / abs(u_AO.InverseProjection[1][1])
                              / (perspective ? viewDepth : 1.0);

    const float radius = u_AO.Params.x;
    const float radiusPixels = min(radius * pixelsPerUnit, MaxRadiusPixels);
    if (radiusPixels < 1.0)
        return float2(1.0, viewDepth);

    const float falloffRange = FalloffShare * radius;
    const float falloffMul = -1.0 / falloffRange;
    const float falloffAdd = (radius - falloffRange) / falloffRange + 1.0;

    const float minStep = saturate(1.5 / radiusPixels);

    const float2 noisePixel = float2(pixel) + u_AO.Params.z * 5.588238;
    const float sliceNoise = InterleavedGradientNoise(noisePixel);
    const float stepNoise = InterleavedGradientNoise(noisePixel + float2(23.0, 47.0));

    float visibility = 0.0;

    [unroll]
    for (uint slice = 0; slice < SliceCount; ++slice)
    {
        const float phi = (float(slice) + sliceNoise) * PI / float(SliceCount);
        const float2 omega = float2(cos(phi), sin(phi)) * texel;

        const float3 along = ViewPosition(uv + omega, depth) - P;
        const float3 direction = normalize(along - V * dot(along, V));
        const float3 axis = normalize(cross(direction, V));

        const float3 projectedNormal = N - axis * dot(N, axis);
        const float projectedLength = length(projectedNormal);
        const float cosN = saturate(dot(projectedNormal, V) / max(projectedLength, 1e-4));
        const float n = sign(dot(direction, projectedNormal)) * acos(cosN);

        const float lowCos0 = cos(n + HalfPI);
        const float lowCos1 = cos(n - HalfPI);
        float horizonCos0 = lowCos0;
        float horizonCos1 = lowCos1;

        [unroll]
        for (uint step = 0; step < StepsPerSide; ++step)
        {
            float s = (float(step) + stepNoise) / float(StepsPerSide);
            s = lerp(minStep, 1.0, s * s);
            const float2 offset = omega * (s * radiusPixels);

            horizonCos0 = max(horizonCos0, SampleHorizon(uv + offset, size, P, V, lowCos0, falloffMul, falloffAdd));
            horizonCos1 = max(horizonCos1, SampleHorizon(uv - offset, size, P, V, lowCos1, falloffMul, falloffAdd));
        }

        float h0 = -acos(clamp(horizonCos1, -1.0, 1.0));
        float h1 = acos(clamp(horizonCos0, -1.0, 1.0));
        h0 = n + clamp(h0 - n, -HalfPI, HalfPI);
        h1 = n + clamp(h1 - n, -HalfPI, HalfPI);

        const float sinN = sin(n);
        const float arc0 = (cosN + 2.0 * h0 * sinN - cos(2.0 * h0 - n)) * 0.25;
        const float arc1 = (cosN + 2.0 * h1 * sinN - cos(2.0 * h1 - n)) * 0.25;
        visibility += projectedLength * (arc0 + arc1);
    }

    visibility = saturate(visibility / float(SliceCount));
    return float2(pow(visibility, u_AO.Params.y), viewDepth);
}
