[[vk::binding(0, 1)]] Texture2D<float4> u_Source;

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
    u_Source.GetDimensions(width, height);
    const int2 pixel = min(int2(input.UV * float2(width, height)), int2(width, height) - 1);
    return u_Source.Load(int3(pixel, 0));
}
