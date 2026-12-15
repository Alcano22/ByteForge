[[vk::binding(0, 1)]] Texture2D<float4> u_Ldr;
[[vk::binding(1, 1)]] SamplerState u_LdrSampler;
[[vk::binding(2, 1)]] Texture2D<float> u_Depth;
#ifdef ENTITY_IDS
[[vk::binding(3, 1)]] Texture2D<uint> u_EntityIds;
#endif

static const float ReduceMin = 1.0 / 128.0;
static const float ReduceMul = 1.0 / 8.0;
static const float SpanMax = 8.0;
static const float ContrastThreshold = 0.0312;
static const float RelativeThreshold = 0.125;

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

float Luma(float4 color)
{
    const float3 rgb = color.a > 0.0 ? color.rgb / color.a : float3(0.0, 0.0, 0.0);
    return dot(rgb, float3(0.299, 0.587, 0.114));
}

float4 Fetch(float2 uv)
{
    return u_Ldr.SampleLevel(u_LdrSampler, uv, 0.0);
}

float4 FXAA(float2 uv, float2 texel)
{
    const float4 center = Fetch(uv);
    const float lumaM = Luma(center);
    const float lumaNW = Luma(Fetch(uv + float2(-0.5, -0.5) * texel));
    const float lumaNE = Luma(Fetch(uv + float2( 0.5, -0.5) * texel));
    const float lumaSW = Luma(Fetch(uv + float2(-0.5,  0.5) * texel));
    const float lumaSE = Luma(Fetch(uv + float2( 0.5,  0.5) * texel));

    const float lumaMin = min(lumaM, min(min(lumaNW, lumaNE), min(lumaSW, lumaSE)));
    const float lumaMax = max(lumaM, max(max(lumaNW, lumaNE), max(lumaSW, lumaSE)));
    if (lumaMax - lumaMin < max(ContrastThreshold, lumaMax * RelativeThreshold))
        return center;

    float2 direction = float2(-((lumaNW + lumaNE) - (lumaSW + lumaSE)),
                                ((lumaNW + lumaSW) - (lumaNE + lumaSE)));

    const float reduce = max((lumaNW + lumaNE + lumaSW + lumaSE) * 0.25 * ReduceMul, ReduceMin);
    const float scale = 1.0 / (min(abs(direction.x), abs(direction.y)) + reduce);
    direction = clamp(direction * scale, -SpanMax, SpanMax) * texel;

    const float4 narrow = 0.5 * (Fetch(uv + direction * (1.0 / 3.0 - 0.5)) +
                                 Fetch(uv + direction * (2.0 / 3.0 - 0.5)));
    const float4 wide = narrow * 0.5 + 0.25 * (Fetch(uv - direction * 0.5) + Fetch(uv + direction * 0.5));

    const float lumaWide = Luma(wide);
    return lumaWide < lumaMin || lumaWide > lumaMax ? narrow : wide;
}

float3 DecodeSrgb(float3 encoded)
{
    return select(encoded <= 0.04045, encoded / 12.92, pow((encoded + 0.055) / 1.055, 2.4));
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
    const float2 size = float2(width, height);

    const float4 result = FXAA(input.UV, 1.0 / size);
    if (result.a <= 0.0) discard;

    const int2 pixel = min(int2(input.UV * size), int2(width, height) - 1);

    PSOutput output;
    output.Color = float4(DecodeSrgb(result.rgb / result.a), result.a);
#ifdef ENTITY_IDS
    output.EntityId = u_EntityIds.Load(int3(pixel, 0));
#endif
    output.Depth = u_Depth.Load(int3(pixel, 0));
    return output;
}
