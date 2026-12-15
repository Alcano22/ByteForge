struct VSInput
{
    float3 Position : POSITION;
};

float4 VSMain(VSInput input) : SV_Position
{
    return float4(input.Position.xy, 1.0, 1.0);
}

void PSMain() {}
