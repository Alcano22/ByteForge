#include "ByteForge/Scene.hlsl"

struct DrawData
{
    float4x4 Model;
    float4 Color;
    uint EntityId;
    float Shininess;
    float Specular;
    float _Pad;
};

[[vk::push_constant]] DrawData u_Draw;

struct VSInput
{
    float3 Position : POSITION;
    float3 Normal   : NORMAL;
    float2 TexCoord : TEXCOORD0;
};

struct VSOutput
{
    float4 Position               : SV_Position;
    float3 WorldPosition          : WORLDPOS;
    float3 Normal                 : NORMAL;
    float4 Color                  : COLOR;
    float2 TexCoord               : TEXCOORD0;
    nointerpolation uint EntityId : ENTITYID;
};

float3 TransformNormal(float4x4 model, float3 normal)
{
    const float3 c0 = model._m00_m10_m20;
    const float3 c1 = model._m01_m11_m21;
    const float3 c2 = model._m02_m12_m22;

    const float3 cofactor = cross(c1, c2) * normal.x + cross(c2, c0) * normal.y + cross(c0, c1) * normal.z;
    return dot(c0, cross(c1, c2)) < 0.0 ? -cofactor : cofactor;
}

VSOutput VSMain(VSInput input)
{
    const float4 world = mul(u_Draw.Model, float4(input.Position, 1.0));

    VSOutput output;
    output.Position = mul(u_ViewProjection, world);
    output.WorldPosition = world.xyz;
    output.Normal = TransformNormal(u_Draw.Model, input.Normal);
    output.Color = u_Draw.Color;
    output.TexCoord = input.TexCoord;
    output.EntityId = u_Draw.EntityId;
    return output;
}

float3 BlinnPhong(float3 albedo, float3 normal, float3 toViewer, float3 toLight, float3 radiance)
{
    const float diffuse = saturate(dot(normal, toLight));
    if (diffuse <= 0.0)
        return 0.0;

    const float3 halfway = normalize(toLight + toViewer);
    const float specular = pow(saturate(dot(normal, halfway)), max(u_Draw.Shininess, 1.0)) * u_Draw.Specular;

    return radiance * (albedo * diffuse + specular);
}

float4 ShadeMesh(VSOutput input)
{
    const float3 normal = normalize(input.Normal);
    const float3 toViewer = normalize(u_CameraPosition.xyz - input.WorldPosition);
    const float3 albedo = input.Color.rgb;

    float3 color = albedo * u_AmbientColor.rgb;

    for (uint i = 0; i < u_Light3DCount.x; ++i)
    {
        const DirectionalLight3D light = u_DirectionalLights[i];
        color += BlinnPhong(albedo, normal, toViewer, -light.Direction.xyz, light.Color.rgb);
    }

    for (uint j = 0; j < u_Light3DCount.y; ++j)
    {
        const Light3D light = u_Lights3D[j];
        const float3 offset = light.PositionRange.xyz - input.WorldPosition;
        const float range = light.PositionRange.w;
        const float distanceSquared = dot(offset, offset);
        if (distanceSquared >= range * range) continue;

        const float3 toLight = offset * rsqrt(max(distanceSquared, 1e-8));

        const float window = saturate(1.0 - distanceSquared / (range * range));
        const float cone = smoothstep(light.DirectionOuter.w, light.ColorInner.w,
                                      dot(-toLight, light.DirectionOuter.xyz));

        color += BlinnPhong(albedo, normal, toViewer, toLight, light.ColorInner.rgb * window * window * cone);
    }

    return float4(color, input.Color.a);
}

#ifdef ENTITY_ID

struct PSOutput
{
    float4 Color    : SV_Target0;
    uint   EntityId : SV_Target1;
};

PSOutput PSMain(VSOutput input)
{
    PSOutput output;
    output.Color = ShadeMesh(input);
    output.EntityId = input.EntityId;
    return output;
}

#else

float4 PSMain(VSOutput input) : SV_Target
{
    return ShadeMesh(input);
}

#endif
