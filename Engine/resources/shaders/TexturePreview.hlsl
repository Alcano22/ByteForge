[[vk::binding(0, 1)]] Texture2D<float4> u_Texture;
[[vk::binding(1, 1)]] SamplerState u_TextureSampler;

struct PreviewData
{
    float4 View;
    float4 Region;
    float4 Channels;
    float4 Params;
};

[[vk::push_constant]] PreviewData u_Preview;

static const float CheckerSize = 8.0;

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

float3 DecodeSrgb(float3 encoded)
{
    return select(encoded <= 0.04045, encoded / 12.92, pow((encoded + 0.055) / 1.055, 2.4));
}

float4 PSMain(VSOutput input) : SV_Target
{
    const float2 uv = lerp(u_Preview.View.xy, u_Preview.View.zw, input.UV);
    const float2 regionMin = min(u_Preview.Region.xy, u_Preview.Region.zw);
    const float2 regionMax = max(u_Preview.Region.xy, u_Preview.Region.zw);

    if (any(uv < regionMin) || any(uv > regionMax))
        return float4(0.012, 0.012, 0.012, 1.0);

    float4 color;
    if (u_Preview.Params.z > 0.5)
    {
        const uint mip = uint(u_Preview.Params.w);
        uint width, height, levels;
        u_Texture.GetDimensions(mip, width, height, levels);
        const int2 texel = clamp(int2(floor(uv * float2(width, height))), int2(0, 0), int2(width, height) - 1);
        color = u_Texture.Load(int3(texel, mip));
    } else
        color = u_Texture.SampleLevel(u_TextureSampler, uv, u_Preview.Params.x);

    if (u_Preview.Params.y > 0.5)
        color.rgb = DecodeSrgb(saturate(color.rgb));

    const float4 mask = u_Preview.Channels;
    const float colorChannels = mask.r + mask.g + mask.b;

    if (colorChannels == 0.0)
        return float4(DecodeSrgb(saturate(color.aaa)), 1.0);

    float3 rgb = color.rgb * mask.rgb;
    if (colorChannels == 1.0)
        rgb = dot(color.rgb, mask.rgb).xxx;

    if (mask.a < 0.5)
        return float4(rgb, 1.0);

    const float2 cell = floor(input.Position.xy / CheckerSize);
    const float shade = lerp(0.04, 0.08, fmod(cell.x + cell.y, 2.0));
    return float4(lerp(float3(shade, shade, shade), rgb, saturate(color.a)), 1.0);
}
