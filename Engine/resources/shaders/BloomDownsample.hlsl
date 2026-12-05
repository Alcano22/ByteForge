[[vk::binding(0, 1)]] Texture2D<float4> u_Source;
[[vk::binding(1, 1)]] SamplerState u_SourceSampler;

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

float Luma(float3 color)
{
    return dot(color, float3(0.2126, 0.7152, 0.0722));
}

float3 Tap(float2 uv, float2 offset, float2 texel)
{
    const float3 color = u_Source.SampleLevel(u_SourceSampler, uv + offset * texel, 0.0).rgb;
    return min(max(color, 0.0), 65504.0);
}

#ifdef KARIS_AVERAGE
float3 Weighted(float3 group, float share, inout float total)
{
    const float weight = share / (1.0 + Luma(group));
    total += weight;
    return group * weight;
}
#endif

float4 PSMain(VSOutput input) : SV_Target
{
    uint width, height;
    u_Source.GetDimensions(width, height);
    const float2 texel = 1.0 / float2(width, height);
    const float2 uv = input.UV;

    const float3 a = Tap(uv, float2(-2.0, -2.0), texel);
    const float3 b = Tap(uv, float2( 0.0, -2.0), texel);
    const float3 c = Tap(uv, float2( 2.0, -2.0), texel);
    const float3 d = Tap(uv, float2(-2.0,  0.0), texel);
    const float3 e = Tap(uv, float2( 0.0,  0.0), texel);
    const float3 f = Tap(uv, float2( 2.0,  0.0), texel);
    const float3 g = Tap(uv, float2(-2.0,  2.0), texel);
    const float3 h = Tap(uv, float2( 0.0,  2.0), texel);
    const float3 i = Tap(uv, float2( 2.0,  2.0), texel);
    const float3 j = Tap(uv, float2(-1.0, -1.0), texel);
    const float3 k = Tap(uv, float2( 1.0, -1.0), texel);
    const float3 l = Tap(uv, float2(-1.0,  1.0), texel);
    const float3 m = Tap(uv, float2( 1.0,  1.0), texel);

#ifdef KARIS_AVERAGE
    float total = 0.0;
    float3 result = Weighted((j + k + l + m) * 0.25, 0.5, total);
    result += Weighted((a + b + d + e) * 0.25, 0.125, total);
    result += Weighted((b + c + e + f) * 0.25, 0.125, total);
    result += Weighted((d + e + g + h) * 0.25, 0.125, total);
    result += Weighted((e + f + h + i) * 0.25, 0.125, total);
    result /= total;
#else
    float3 result = e * 0.125;
    result += (a + c + g + i) * 0.03125;
    result += (b + d + f + h) * 0.0625;
    result += (j + k + l + m) * 0.125;
#endif

    return float4(result, 1.0);
}
