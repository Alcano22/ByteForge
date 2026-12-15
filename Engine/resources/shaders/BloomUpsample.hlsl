[[vk::binding(0, 1)]] Texture2D<float4> u_Current;
[[vk::binding(1, 1)]] Texture2D<float4> u_Lower;
[[vk::binding(2, 1)]] SamplerState u_LowerSampler;

struct UpsampleData
{
    float4 Params;
};

[[vk::push_constant]] UpsampleData u_Upsample;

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

float4 PSMain(VSOutput input) : SV_Target
{
    uint width, height;
    u_Current.GetDimensions(width, height);
    const int2 size = int2(width, height);
    const int2 pixel = clamp(int2(input.UV * float2(size)), int2(0, 0), size - 1);
    const float3 current = u_Current.Load(int3(pixel, 0)).rgb;

    uint lowerWidth, lowerHeight;
    u_Lower.GetDimensions(lowerWidth, lowerHeight);
    const float2 texel = 1.0 / float2(lowerWidth, lowerHeight);

    float3 lower = 0.0;
    [unroll]
    for (int y = -1; y <= 1; ++y)
    {
        [unroll]
        for (int x = -1; x <= 1; ++x)
        {
            const float weight = (2.0 - abs(float(x))) * (2.0 - abs(float(y))) / 16.0;
            lower += u_Lower.SampleLevel(u_LowerSampler, input.UV + float2(x, y) * texel, 0.0).rgb * weight;
        }
    }

    return float4(lerp(current, lower, saturate(u_Upsample.Params.x)), 1.0);
}
