[[vk::binding(0, 1)]] Texture2D<float2> u_Current;
[[vk::binding(1, 1)]] Texture2D<float2> u_History;
[[vk::binding(2, 1)]] SamplerState u_HistorySampler;
[[vk::binding(3, 1)]] Texture2D<float2> u_Velocity;

struct TemporalData
{
    float4 Params;
};

[[vk::push_constant]] TemporalData u_Temporal;

static const float SkyDepth = 65000.0;
static const float DepthTolerance = 0.1;
static const float ClampMargin = 0.05;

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
    u_Current.GetDimensions(width, height);
    const int2 size = int2(width, height);
    const int2 pixel = clamp(int2(input.UV * float2(size)), int2(0, 0), size - 1);
    const float2 uv = (float2(pixel) + 0.5) / float2(size);

    const float2 current = u_Current.Load(int3(pixel, 0));
    if (u_Temporal.Params.x < 0.5 || current.y >= SkyDepth)
        return current;

    uint velocityWidth, velocityHeight;
    u_Velocity.GetDimensions(velocityWidth, velocityHeight);
    const int2 velocitySize = int2(velocityWidth, velocityHeight);
    const int2 velocityPixel = min(int2(uv * float2(velocitySize)), velocitySize - 1);

    const float2 historyUV = uv - u_Velocity.Load(int3(velocityPixel, 0));
    if (any(historyUV != saturate(historyUV)))
        return current;

    const float2 history = u_History.SampleLevel(u_HistorySampler, historyUV, 0.0);

    if (abs(history.y - current.y) > current.y * DepthTolerance)
        return current;

    float low = current.x;
    float high = current.x;

    [unroll]
    for (int y = -1; y <= 1; ++y)
    {
        [unroll]
        for (int x = -1; x <= 1; ++x)
        {
            const float neighbor = u_Current.Load(int3(clamp(pixel + int2(x, y), int2(0, 0), size - 1), 0)).x;
            low = min(low, neighbor);
            high = max(high, neighbor);
        }
    }

    const float clamped = clamp(history.x, low - ClampMargin, high + ClampMargin);
    return float2(lerp(clamped, current.x, u_Temporal.Params.y), current.y);
}
