#include "ByteForge/AmbientOcclusion.hlsl"

[[vk::binding(0, 1)]] Texture2D<float2> u_Source;
[[vk::binding(1, 1)]] Texture2D<float> u_Depth;

float2 PSMain(VSOutput input) : SV_Target
{
    uint width, height;
    u_Depth.GetDimensions(width, height);
    const int2 size = int2(width, height);
    const int2 pixel = clamp(int2(input.UV * float2(size)), int2(0, 0), size - 1);
    const float2 uv = (float2(pixel) + 0.5) / float2(size);

    const float depth = u_Depth.Load(int3(pixel, 0));
    if (depth >= 1.0)
        return float2(1.0, SkyDepth);

    const float viewDepth = -ViewPosition(uv, depth).z;

    uint lowWidth, lowHeight;
    u_Source.GetDimensions(lowWidth, lowHeight);
    const int2 lowSize = int2(lowWidth, lowHeight);

    const float2 lowPosition = uv * float2(lowSize) - 0.5;
    const int2 base = int2(floor(lowPosition));
    const float2 f = lowPosition - float2(base);

    float sum = 0.0;
    float total = 0.0;

    [unroll]
    for (int i = 0; i < 4; ++i)
    {
        const int2 corner = int2(i & 1, i >> 1);
        const float2 tap = u_Source.Load(int3(clamp(base + corner, int2(0, 0), lowSize - 1), 0));

        const float bilinear = (corner.x == 1 ? f.x : 1.0 - f.x) * (corner.y == 1 ? f.y : 1.0 - f.y);
        const float similar = 1.0 / (1e-4 + abs(tap.y - viewDepth) / viewDepth);
        const float weight = bilinear * similar;

        sum += tap.x * weight;
        total += weight;
    }

    return float2(sum / max(total, 1e-6), viewDepth);
}
