[[vk::binding(0, 1)]] Texture2D<float4> u_Mask;

struct OutlineData
{
    float4 Color;
    float HiddenAlpha;
    int Thickness;
    float2 Padding;
};

[[vk::push_constant]] OutlineData u_Outline;

struct VSInput
{
    float3 Position : POSITION;
    float3 Normal   : NORMAL;
    float2 TexCoord : TEXCOORD0;
};

float4 VSMain(VSInput input) : SV_Position
{
    return float4(input.Position.xy, 0.0, 1.0);
}

float4 PSMain(float4 position : SV_Position) : SV_Target
{
    uint width, height;
    u_Mask.GetDimensions(width, height);
    const int2 size = int2(width, height);
    const int2 pixel = int2(position.xy);

    if (u_Mask.Load(int3(pixel, 0)).g > 0.5) discard;

    const int radius = u_Outline.Thickness;
    float visible = 0.0;
    float covered = 0.0;

    for (int y = -radius; y <= radius; ++y)
    {
        for (int x = -radius; x <= radius; ++x)
        {
            if (x * x + y * y > radius * radius) continue;

            const int2 neighbour = clamp(pixel + int2(x, y), int2(0, 0), size - 1);
            const float4 mask = u_Mask.Load(int3(neighbour, 0));
            visible = max(visible, mask.r);
            covered = max(covered, mask.g);
        }
    }

    if (covered < 0.5) discard;

    const float alpha = visible > 0.5 ? 1.0 : u_Outline.HiddenAlpha;
    return float4(u_Outline.Color.rgb, u_Outline.Color.a * alpha);
}
