[[vk::binding(0, 1)]] Texture2D<float2> u_Source;

static const float SkyDepth = 65000.0;
static const float DepthTolerance = 0.05;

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

float2 PSMain(VSOutput input) : SV_Target
{
    uint width, height;
    u_Source.GetDimensions(width, height);
    const int2 size = int2(width, height);
    const int2 pixel = clamp(int2(input.UV * float2(size)), int2(0, 0), size - 1);

    const float2 center = u_Source.Load(int3(pixel, 0));
    if (center.y >= SkyDepth)
        return center;

    float sum = 0.0;
    float total = 0.0;

    [unroll]
    for (int y = -2; y <= 2; ++y)
    {
        [unroll]
        for (int x = -2; x <= 2; ++x)
        {
            const float2 neighbor = u_Source.Load(int3(clamp(pixel + int2(x, y), int2(0, 0), size - 1), 0));

            const float spatial = exp(-float(x * x + y * y) / 4.5);
            const float similar = saturate(1.0 - abs(neighbor.y - center.y) / (center.y * DepthTolerance));
            const float weight = spatial * similar;

            sum += neighbor.x * weight;
            total += weight;
        }
    }

    return float2(sum / total, center.y);
}
