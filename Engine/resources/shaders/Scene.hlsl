#ifndef BYTEFORGE_SCENE_HLSL
#define BYTEFORGE_SCENE_HLSL

#define MAX_LIGHTS_2D 64
#define MAX_DIRECTIONAL_LIGHTS 4
#define MAX_LIGHTS_3D 64

struct Light2D
{
    float4 PositionRadius;
    float4 Color;
    float4 DirectionCone;
};

struct DirectionalLight3D
{
    float4 Direction;
    float4 Color;
};

struct Light3D
{
    float4 PositionRange;
    float4 ColorInner;
    float4 DirectionOuter;
};

cbuffer SceneUBO : register(b0)
{
    float4x4 u_ViewProjection;
    float4 u_CameraPosition;
    float4 u_AmbientColor;

    uint4 u_Light2DCount;
    Light2D u_Lights2D[MAX_LIGHTS_2D];

    uint4 u_Light3DCount;
    DirectionalLight3D u_DirectionalLights[MAX_DIRECTIONAL_LIGHTS];
    Light3D u_Lights3D[MAX_LIGHTS_3D];
};

#endif
