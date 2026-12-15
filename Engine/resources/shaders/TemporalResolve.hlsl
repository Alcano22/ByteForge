[[vk::binding(0, 1)]] Texture2D<float4> u_Current;
[[vk::binding(1, 1)]] Texture2D<float2> u_Velocity;
[[vk::binding(2, 1)]] Texture2D<float> u_Depth;
[[vk::binding(3, 1)]] Texture2D<float4> u_History;
[[vk::binding(4, 1)]] SamplerState u_HistorySampler;

struct ResolveData
{
    float4 Params;
};

[[vk::push_constant]] ResolveData u_Resolve;

static const float BoxScale = 1.25;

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
    output.UV       = input.Position.xy * 0.5 + 0.5;
    return output;
}

float Luma(float3 color)
{
    return dot(color, float3(0.299, 0.587, 0.114));
}

float3 Compress(float3 color)
{
    return color / (1.0 + max(color.r, max(color.g, color.b)));
}

float3 Expand(float3 color)
{
    return color / max(1.0 - max(color.r, max(color.g, color.b)), 1e-4);
}


float3 ToYCoCg(float3 rgb)
{
    return float3(dot(rgb, float3(0.25, 0.5, 0.25)), dot(rgb, float3(0.5, 0.0, -0.5)), dot(rgb, float3(-0.25, 0.5, -0.25)));
}

float3 FromYCoCg(float3 ycocg)
{
    return float3(ycocg.x + ycocg.y - ycocg.z, ycocg.x + ycocg.z, ycocg.x - ycocg.y - ycocg.z);
}

float4 SampleHistory(float2 uv, float2 size)
{
    const float2 position = uv * size;
    const float2 center = floor(position - 0.5) + 0.5;
    const float2 f = position - center;

    const float2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f));
    const float2 w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
    const float2 w2 = f * (0.5 + f * (2.0 - 1.5 * f));
    const float2 w3 = f * f * (-0.5 + 0.5 * f);

    const float2 w12 = w1 + w2;
    const float2 uv0 = (center - 1.0) / size;
    const float2 uv12 = (center + w2 / w12) / size;
    const float2 uv3 = (center + 2.0) / size;

    float4 result = 0.0;
    result += u_History.SampleLevel(u_HistorySampler, float2(uv0.x,  uv0.y),  0.0) * (w0.x  * w0.y);
    result += u_History.SampleLevel(u_HistorySampler, float2(uv12.x, uv0.y),  0.0) * (w12.x * w0.y);
    result += u_History.SampleLevel(u_HistorySampler, float2(uv3.x,  uv0.y),  0.0) * (w3.x  * w0.y);
    result += u_History.SampleLevel(u_HistorySampler, float2(uv0.x,  uv12.y), 0.0) * (w0.x  * w12.y);
    result += u_History.SampleLevel(u_HistorySampler, float2(uv12.x, uv12.y), 0.0) * (w12.x * w12.y);
    result += u_History.SampleLevel(u_HistorySampler, float2(uv3.x,  uv12.y), 0.0) * (w3.x  * w12.y);
    result += u_History.SampleLevel(u_HistorySampler, float2(uv0.x,  uv3.y),  0.0) * (w0.x  * w3.y);
    result += u_History.SampleLevel(u_HistorySampler, float2(uv12.x, uv3.y),  0.0) * (w12.x * w3.y);
    result += u_History.SampleLevel(u_HistorySampler, float2(uv3.x,  uv3.y),  0.0) * (w3.x  * w3.y);

    return max(result, 0.0);
}

float4 PSMain(VSOutput input) : SV_Target
{
    uint width, height;
    u_Current.GetDimensions(width, height);
    const int2 size = int2(width, height);
    const int2 pixel = clamp(int2(input.UV * float2(size)), int2(0, 0), size - 1);

    const float4 current = u_Current.Load(int3(pixel, 0));
    if (u_Resolve.Params.x < 0.5)
        return current;

    float3 sum = 0.0;
    float3 sumSquares = 0.0;
    float alphaMin = 1.0;
    float alphaMax = 0.0;
    float closestDepth = 1.0;
    int2 closest = pixel;

    [unroll]
    for (int y = -1; y <= 1; ++y)
    {
        [unroll]
        for (int x = -1; x <= 1; ++x)
        {
            const int2 neighbor = clamp(pixel + int2(x, y), int2(0, 0), size - 1);
            const float4 color = u_Current.Load(int3(neighbor, 0));

            const float3 ycocg = ToYCoCg(Compress(color.rgb));
            sum += ycocg;
            sumSquares += ycocg * ycocg;
            alphaMin = min(alphaMin, color.a);
            alphaMax = max(alphaMax, color.a);

            const float depth = u_Depth.Load(int3(neighbor, 0));
            if (depth < closestDepth)
            {
                closestDepth = depth;
                closest = neighbor;
            }
        }
    }

    const float2 historyUV = input.UV - u_Velocity.Load(int3(closest, 0));
    if (any(historyUV < 0.0) || any(historyUV > 1.0))
        return current;

    float4 history = SampleHistory(historyUV, float2(size));

    const float3 mean = sum / 9.0;
    const float3 deviation = sqrt(abs(sumSquares / 9.0 - mean * mean));
    const float3 boxMin = mean - deviation * BoxScale;
    const float3 boxMax = mean + deviation * BoxScale;

    history.rgb = Expand(FromYCoCg(clamp(ToYCoCg(Compress(history.rgb)), boxMin, boxMax)));
    history.a = clamp(history.a, alphaMin, alphaMax);

    const float currentWeight = u_Resolve.Params.y / (1.0 + Luma(current.rgb));
    const float historyWeight = (1.0 - u_Resolve.Params.y) / (1.0 + Luma(history.rgb));

    return (current * currentWeight + history * historyWeight) / (currentWeight + historyWeight);
}
