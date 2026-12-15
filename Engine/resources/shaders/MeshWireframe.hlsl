#include "ByteForge/Scene.hlsl"
#include "ByteForge/MeshTransform.hlsl"

struct WireframeDrawData
{
    float4 ModelRows[3];
    float4 PreviousModelRows[3];
    float4 Color;
    uint EntityId;
    uint Flags;
    uint2 _Pad;
};

[[vk::push_constant]] WireframeDrawData u_Draw;

struct VSInput
{
    float3 Position : POSITION;
};

struct VSOutput
{
    float4 Position               : SV_Position;
    nointerpolation uint EntityId : ENTITYID;
};

VSOutput VSMain(VSInput input)
{
    const float4 world = mul(RowsToMatrix(u_Draw.ModelRows), float4(input.Position, 1.0));

    VSOutput output;
    output.Position = mul(u_ViewProjection, world);
    output.EntityId = u_Draw.EntityId;
    return output;
}

struct PSOutput
{
    float4 Color    : SV_Target0;
    float2 Velocity : SV_Target1;
#ifdef ENTITY_ID
    uint EntityId   : SV_Target2;
#endif
};

PSOutput PSMain(VSOutput input)
{
    PSOutput output;
    output.Color    = u_Draw.Color;
    output.Velocity = float2(0.0, 0.0);
#ifdef ENTITY_ID
    output.EntityId = input.EntityId;
#endif
    return output;
}
