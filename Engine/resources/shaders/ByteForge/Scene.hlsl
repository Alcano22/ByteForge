#ifndef BYTEFORGE_SCENE_HLSL
#define BYTEFORGE_SCENE_HLSL

#include "ByteForge/Environment.hlsl"

#define MAX_LIGHTS_2D 64
#define MAX_DIRECTIONAL_LIGHTS 4
#define MAX_LIGHTS_3D 64
#define MAX_SHADOW_TILES 48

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
    float4 Shadow;
};

struct ShadowTile
{
    float4x4 ViewProjection;
    float4 Rect;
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

    float4 u_AmbientSH[9];
    float4 u_SkyColor;
    float4 u_HorizonColor;
    float4 u_GroundColor;
    float4 u_SunDirection;
    float4 u_SunColor;
    float4 u_EnvironmentSpecular;

    float4x4 u_ShadowMatrices[4];
    float4 u_ShadowCascades[4];
    float4 u_ShadowParams;
    float4 u_ShadowCamera;
    float4 u_ShadowMap;

    float4x4 u_UnjitteredViewProjection;
    float4x4 u_PreviousViewProjection;

    float4 u_AmbientOcclusion;

    ShadowTile u_ShadowTiles[MAX_SHADOW_TILES];
    float4 u_LocalShadowAtlas;
};

float3 SkyGradient(float3 direction)
{
    return EvaluateGradient(direction, u_SkyColor.rgb, u_HorizonColor.rgb, u_GroundColor.rgb);
}

float3 EvaluateAmbient(float3 n)
{
    float3 result = u_AmbientSH[0].rgb * 0.282095
                  + u_AmbientSH[1].rgb * (0.488603 * n.y)
                  + u_AmbientSH[2].rgb * (0.488603 * n.z)
                  + u_AmbientSH[3].rgb * (0.488603 * n.x)
                  + u_AmbientSH[4].rgb * (1.092548 * n.x * n.y)
                  + u_AmbientSH[5].rgb * (1.092548 * n.y * n.z)
                  + u_AmbientSH[6].rgb * (0.315392 * (3.0 * n.z * n.z - 1.0))
                  + u_AmbientSH[7].rgb * (1.092548 * n.x * n.z)
                  + u_AmbientSH[8].rgb * (0.546274 * (n.x * n.x - n.y * n.y));
    return max(result, 0.0);
}

#endif
