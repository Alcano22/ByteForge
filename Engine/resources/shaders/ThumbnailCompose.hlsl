[[vk::binding(0, 1)]] Texture2D<float4> u_Color;
[[vk::binding(1, 1)]] SamplerState u_ColorSampler;
[[vk::binding(2, 1)]] Texture2D<float> u_Depth;
[[vk::binding(3, 1)]] SamplerState u_DepthSampler;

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
    u_Color.GetDimensions(width, height);
    const float2 texel = 1.0 / float2(width, height);
    const float2 corner = floor(input.Position.xy) * 2.0;

    float3 color = float3(0.0, 0.0, 0.0);
    float covered = 0.0;

    [unroll]
    for (int y = 0; y < 2; ++y)
    {
        [unroll]
        for (int x = 0; x < 2; ++x)
        {
            const float2 uv = (corner + float2(x, y) + 0.5) * texel;

            if (u_Depth.SampleLevel(u_DepthSampler, uv, 0.0) < 1.0)
            {
                color += u_Color.SampleLevel(u_ColorSampler, uv, 0.0).rgb;
                covered += 1.0;
            }
        }
    }

    if (covered == 0.0)
        return float4(0.0, 0.0, 0.0, 0.0);

    return float4(color / covered, covered * 0.25);
}
