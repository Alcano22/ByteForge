[[vk::binding(0, 1)]] Texture2D<float4> u_Ldr;
[[vk::binding(1, 1)]] Texture2D<float> u_Depth;
#ifdef ENTITY_IDS
[[vk::binding(2, 1)]] Texture2D<uint> u_EntityIds;
#endif

struct SharpenData
{
    float4 Params;
};

[[vk::push_constant]] SharpenData u_Sharpen;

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

float3 DecodeSrgb(float3 encoded)
{
    return select(encoded <= 0.04045, encoded / 12.92, pow((encoded + 0.055) / 1.055, 2.4));
}

float4 Fetch(int2 pixel, int2 size)
{
    return u_Ldr.Load(int3(clamp(pixel, int2(0, 0), size - 1), 0));
}

struct PSOutput
{
    float4 Color    : SV_Target0;
#ifdef ENTITY_IDS
    uint   EntityId : SV_Target1;
#endif
    float  Depth    : SV_Depth;
};

PSOutput PSMain(VSOutput input)
{
    uint width, height;
    u_Ldr.GetDimensions(width, height);
    const int2 size = int2(width, height);
    const int2 pixel = clamp(int2(input.UV * float2(size)), int2(0, 0), size - 1);

    const float4 center = Fetch(pixel, size);
    if (center.a <= 0.0) discard;

    float3 rgb = center.rgb;
    const float sharpness = saturate(u_Sharpen.Params.x);
    if (sharpness > 0.0)
    {
        const float3 up = Fetch(pixel + int2(0, -1), size).rgb;
        const float3 left = Fetch(pixel + int2(-1, 0), size).rgb;
        const float3 right = Fetch(pixel + int2(1, 0), size).rgb;
        const float3 down = Fetch(pixel + int2(0, 1), size).rgb;

        const float3 low = min(center.rgb, min(min(up, left), min(right, down)));
        const float3 high = max(center.rgb, max(max(up, left), max(right, down)));

        const float3 amount = sqrt(saturate(min(low, 1.0 - high) / max(high, 1e-4)));
        const float3 weight = amount * (-1.0 / lerp(8.0, 5.0, sharpness));

        rgb = saturate((center.rgb + (up + left + right + down) * weight) / (1.0 + 4.0 * weight));
    }

    PSOutput output;
    output.Color = float4(DecodeSrgb(rgb / center.a), center.a);
#ifdef ENTITY_IDS
    output.EntityId = u_EntityIds.Load(int3(pixel, 0));
#endif
    output.Depth = u_Depth.Load(int3(pixel, 0));
    return output;
}
