[[vk::binding(0, 1)]] Texture2D<float4> u_Scene;
[[vk::binding(1, 1)]] Texture2D<float2> u_Velocity;
[[vk::binding(2, 1)]] Texture2D<float> u_Depth;
#ifdef ENTITY_IDS
[[vk::binding(3, 1)]] Texture2D<uint> u_EntityIds;
#endif

static const float Scale = 10.0;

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
    u_Scene.GetDimensions(width, height);
    const int2 pixel = min(int2(input.UV * float2(width, height)), int2(width, height) - 1);

    if (u_Scene.Load(int3(pixel, 0)).a <= 0.0) discard;

    const float2 velocity = u_Velocity.Load(int3(pixel, 0));

    PSOutput output;
    output.Color = float4(saturate(0.5 + velocity.x * Scale), saturate(0.5 + velocity.y * Scale), 0.5, 1.0);
#ifdef ENTITY_IDS
    output.EntityId = u_EntityIds.Load(int3(pixel, 0));
#endif
    output.Depth = u_Depth.Load(int3(pixel, 0));
    return output;
}
