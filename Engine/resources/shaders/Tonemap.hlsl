[[vk::binding(0, 1)]] Texture2D<float4> u_Scene;

#ifndef LDR_OUTPUT
[[vk::binding(1, 1)]] Texture2D<float> u_Depth;
#ifdef ENTITY_IDS
[[vk::binding(2, 1)]] Texture2D<uint> u_EntityIds;
#endif
#endif

[[vk::binding(8,  1)]] Texture2D<float4> u_Bloom;
[[vk::binding(9,  1)]] SamplerState u_BloomSampler;
[[vk::binding(10, 1)]] Texture2D<float4> u_LensDirt;
[[vk::binding(11, 1)]] SamplerState u_LensDirtSampler;

struct TonemapData
{
    float Exposure;
    int Mode;
    float BloomIntensity;
    float LensDirtIntensity;
    float4 BloomTint;
};

[[vk::push_constant]] TonemapData u_Tonemap;

static const int TonemapperNone = 0;
static const int TonemapperACES = 1;

struct VSInput
{
    float3 Position : POSITION;
    float3 Normal   : NORMAL;
    float2 TexCoord : TEXCOORD0;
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

static const float3x3 ACESInput = {
    0.59719, 0.35458, 0.04823,
    0.07600, 0.90834, 0.01566,
    0.02840, 0.13383, 0.83777
};

static const float3x3 ACESOutput = {
     1.60475, -0.53108, -0.07367,
    -0.10208,  1.10813, -0.00605,
    -0.00327, -0.07276,  1.07602
};

float3 RRTAndODTFit(float3 v)
{
    const float3 a = v * (v + 0.0245786) - 0.000090537;
    const float3 b = v * (0.983729 * v + 0.4329510) + 0.238081;
    return a / b;
}

float3 TonemapACES(float3 color)
{
    color = mul(ACESInput, color);
    color = RRTAndODTFit(color);
    color = mul(ACESOutput, color);
    return saturate(color);
}

float3 ApplyTonemap(float3 hdr)
{
    const float3 color = hdr * u_Tonemap.Exposure;
    return u_Tonemap.Mode == TonemapperACES ? TonemapACES(color) : saturate(color);
}

float3 ApplyBloom(float3 hdr, float2 uv)
{
    float3 bloom = u_Bloom.SampleLevel(u_BloomSampler, uv, 0.0).rgb * u_Tonemap.BloomTint.rgb;
    bloom *= 1.0 + u_LensDirt.SampleLevel(u_LensDirtSampler, uv, 0.0).rgb * u_Tonemap.LensDirtIntensity;
    return lerp(hdr, bloom, u_Tonemap.BloomIntensity);
}

int2 ScenePixel(float2 uv)
{
    uint width, height;
    u_Scene.GetDimensions(width, height);
    return min(int2(uv * float2(width, height)), int2(width, height) - 1);
}

#ifdef LDR_OUTPUT

float3 EncodeSrgb(float3 linearColor)
{
    return select(linearColor <= 0.0031308, linearColor * 12.92, 1.055 * pow(linearColor, 1.0 / 2.4) - 0.055);
}

float4 PSMain(VSOutput input) : SV_Target
{
    const float4 hdr = u_Scene.Load(int3(ScenePixel(input.UV), 0));
    if (hdr.a <= 0.0)
        return float4(0.0, 0.0, 0.0, 0.0);

    const float3 color = ApplyBloom(hdr.rgb, input.UV);
    return float4(EncodeSrgb(ApplyTonemap(color)) * hdr.a, hdr.a);
}

#else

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
    const int2 pixel = ScenePixel(input.UV);

    const float4 hdr = u_Scene.Load(int3(pixel, 0));
    if (hdr.a <= 0.0) discard;

    const float3 color = ApplyTonemap(ApplyBloom(hdr.rgb, input.UV));

    PSOutput output;
    output.Color = float4(color, hdr.a);
#ifdef ENTITY_IDS
    output.EntityId = u_EntityIds.Load(int3(pixel, 0));
#endif
    output.Depth = u_Depth.Load(int3(pixel, 0));
    return output;
}

#endif
