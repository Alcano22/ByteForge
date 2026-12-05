struct ShadowDrawData
{
    float4x4 LightModelViewProjection;
};

[[vk::push_constant]] ShadowDrawData u_Shadow;

struct VSInput
{
    float3 Position : POSITION;
};

struct VSOutput
{
    float4 Position : SV_Position;
};

VSOutput VSMain(VSInput input)
{
    VSOutput output;
    output.Position = mul(u_Shadow.LightModelViewProjection, float4(input.Position, 1.0));
    output.Position.z = max(output.Position.z, 0.0);
    return output;
}

void PSMain(VSOutput input) {}
