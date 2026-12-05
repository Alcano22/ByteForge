#ifndef BYTEFORGE_MESH_HLSL
#define BYTEFORGE_MESH_HLSL

#include "ByteForge/Scene.hlsl"

[[vk::binding(30, 1)]] TextureCube _EnvironmentSpecular;
[[vk::binding(31, 1)]] SamplerState _EnvironmentSpecularSampler;
[[vk::binding(32, 1)]] Texture2D _BrdfLut;
[[vk::binding(33, 1)]] SamplerState _BrdfLutSampler;
[[vk::binding(34, 1)]] Texture2DArray _ShadowMap;
[[vk::binding(35, 1)]] SamplerComparisonState _ShadowMapSampler;

struct MeshDrawData
{
    float4 ModelRows[3];
    float4 PreviousModelRows[3];
    float4 Tint;
    uint EntityId;
    uint Flags;
    uint2 _Pad;
};

[[vk::push_constant]] MeshDrawData u_Draw;

float4x4 RowsToMatrix(float4 rows[3])
{
    return float4x4(rows[0], rows[1], rows[2], float4(0.0, 0.0, 0.0, 1.0));
}

float4x4 DrawModel() { return RowsToMatrix(u_Draw.ModelRows); }

struct MeshVertexInput
{
    float3 Position : POSITION;
    float3 Normal   : NORMAL;
    float2 TexCoord : TEXCOORD0;
    float4 Tangent  : TANGENT;
};

struct MeshVertexOutput
{
    float4 Position               : SV_Position;
    float3 WorldPosition          : WORLDPOS;
    float3 Normal                 : NORMAL;
    float4 Tangent                : TANGENT;
    float2 TexCoord               : TEXCOORD0;
    float2 ObjectScale            : OBJECTSCALE;
    float4 Tint                   : COLOR;
    float4 CurrentClip            : CURRENTCLIP;
    float4 PreviousClip           : PREVIOUSCLIP;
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

float3 TransformDirection(float4x4 model, float3 direction)
{
    return model._m00_m10_m20 * direction.x + model._m01_m11_m21 * direction.y + model._m02_m12_m22 * direction.z;
}

float4 TransformTangent(float4x4 model, float4 tangent)
{
    const float3 c0 = model._m00_m10_m20;
    const float3 c1 = model._m01_m11_m21;
    const float3 c2 = model._m02_m12_m22;

    const float handedness = dot(c0, cross(c1, c2)) < 0.0 ? -1.0 : 1.0;
    return float4(TransformDirection(model, tangent.xyz), tangent.w * handedness);
}

float2 ObjectUVScale(float4x4 model, float3 normal, float4 tangent)
{
    const float3 u = tangent.xyz;
    const float3 v = cross(normal, tangent.xyz);

    const float lengthU = length(u);
    const float lengthV = length(v);
    if (lengthU < 1e-6 || lengthV < 1e-6)
        return float2(1.0, 1.0);

    return float2(length(TransformDirection(model, u)) / lengthU,
                  length(TransformDirection(model, v)) / lengthV);
}

MeshVertexOutput MeshVertex(MeshVertexInput input)
{
    const float4x4 model = DrawModel();
    const float4 position = float4(input.Position, 1.0);
    const float4 world = mul(model, position);

    MeshVertexOutput output;
    output.Position      = mul(u_ViewProjection, world);
    output.WorldPosition = world.xyz;
    output.Normal        = TransformNormal(model, input.Normal);
    output.Tangent       = TransformTangent(model, input.Tangent);
    output.TexCoord      = input.TexCoord;
    output.ObjectScale   = ObjectUVScale(model, input.Normal, input.Tangent);
    output.Tint          = u_Draw.Tint;
    output.CurrentClip   = mul(u_UnjitteredViewProjection, world);
    output.PreviousClip  = mul(u_PreviousViewProjection, mul(RowsToMatrix(u_Draw.PreviousModelRows), position));
    output.EntityId      = u_Draw.EntityId;
    return output;
}

static const float PI = 3.14159265359;

struct Surface
{
    float3 BaseColor;
    float Metallic;
    float Roughness;
    float Occlusion;
    float3 Emission;
    float3 Normal;
};

Surface DefaultSurface(MeshVertexOutput input)
{
    Surface surface;
    surface.BaseColor = input.Tint.rgb;
    surface.Metallic  = 0.0;
    surface.Roughness = 0.5;
    surface.Occlusion = 1.0;
    surface.Emission  = float3(0.0, 0.0, 0.0);
    surface.Normal    = normalize(input.Normal);
    return surface;
}

float3 UnpackNormal(float4 texel, float scale, bool flipGreen)
{
    float3 normal = texel.xyz * 2.0 - 1.0;
    if (flipGreen)
        normal.y = -normal.y;
    normal.xy *= scale;
    return normalize(normal);
}

float3 TangentToWorld(MeshVertexOutput input, float3 tangentNormal)
{
    const float3 N = normalize(input.Normal);

    float3 T = input.Tangent.xyz - N * dot(N, input.Tangent.xyz);
    const float lengthT = length(T);
    if (lengthT < 1e-6)
        return N;
    T /= lengthT;

    const float3 B = cross(N, T) * input.Tangent.w;
    return normalize(T * tangentNormal.x + B * tangentNormal.y + N * tangentNormal.z);
}

float2 MaterialUV(MeshVertexOutput input, float2 tiling, float2 offset, bool scaleWithObject)
{
    const float2 scale = scaleWithObject ? tiling * input.ObjectScale : tiling;
    return input.TexCoord * scale + offset;
}

float3 EnvironmentBRDF(float3 f0, float roughness, float NoV)
{
    const float4 c0 = float4(-1.0, -0.0275, -0.572, 0.022);
    const float4 c1 = float4(1.0, 0.0425, 1.04, -0.04);
    const float4 r = roughness * c0 + c1;
    const float a004 = min(r.x * r.x, exp2(-9.28 * NoV)) * r.x + r.y;
    const float2 ab = float2(-1.04, 1.04) * a004 + r.zw;
    return f0 * ab.x + ab.y;
}

float3 EvaluateLight(float3 N, float3 V, float NoV, float alpha, 
                     float3 diffuseColor, float3 f0, float3 L, float3 radiance)
{
    const float NoL = saturate(dot(N, L));
    if (NoL <= 0.0)
        return float3(0.0, 0.0, 0.0);

    const float3 H = normalize(L + V);
    const float NoH = saturate(dot(N, H));
    const float VoH = saturate(dot(V, H));

    const float a2 = alpha * alpha;
    const float d = NoH * NoH * (a2 - 1.0) + 1.0;
    const float distribution = a2 / (PI * d * d);

    const float visibilityV = NoL * sqrt(NoV * NoV * (1.0 - a2) + a2);
    const float visibilityL = NoV * sqrt(NoL * NoL * (1.0 - a2) + a2);
    const float visibility = 0.5 / max(visibilityV + visibilityL, 1e-5);

    const float3 fresnel = f0 + (1.0 - f0) * pow(1.0 - VoH, 5.0);

    const float3 specular = distribution * visibility * fresnel * PI;
    return (diffuseColor + specular) * radiance * NoL;
}

float SampleShadowCascade(uint cascade, float3 worldPosition, float3 normal)
{
    const float4 info = u_ShadowCascades[cascade];
    const float3 position = worldPosition + normal * (u_ShadowParams.w * info.y);
    const float4 clip = mul(u_ShadowMatrices[cascade], float4(position, 1.0));
    const float3 coord = clip.xyz / clip.w;

    const float2 uv = coord.xy * 0.5 + 0.5;
    const float depth = coord.z - u_ShadowParams.z * info.y / info.z;
    if (any(uv < 0.0) || any(uv > 1.0) || depth > 1.0)
        return 1.0;

    const float texel = u_ShadowMap.x;
    float lit = 0.0;

    [unroll]
    for (int y = -1; y <= 1; ++y)
    {
        [unroll]
        for (int x = -1; x <= 1; ++x)
            lit += _ShadowMap.SampleCmpLevelZero(_ShadowMapSampler, float3(uv + float2(x, y) * texel, float(cascade)), depth);
    }

    return lit / 9.0;
}

float EvaluateShadow(float3 worldPosition, float3 normal)
{
    const uint count = uint(u_ShadowParams.x);
    if (count == 0 || (u_Draw.Flags & 1u) == 0)
        return 1.0;

    const float viewDepth = dot(worldPosition - u_CameraPosition.xyz, u_ShadowCamera.xyz);
    const float distance = u_ShadowCamera.w;
    if (viewDepth >= distance)
        return 1.0;

    uint cascade = 0;
    while (cascade + 1 < count && viewDepth > u_ShadowCascades[cascade].x)
        ++cascade;

    float lit = SampleShadowCascade(cascade, worldPosition, normal);

    const float far = u_ShadowCascades[cascade].x;
    const float start = cascade == 0 ? 0.0 : u_ShadowCascades[cascade - 1].x;
    const float blendStart = far - (far - start) * u_ShadowMap.y;
    if (cascade + 1 < count && viewDepth > blendStart)
    {
        const float next = SampleShadowCascade(cascade + 1, worldPosition, normal);
        lit = lerp(lit, next, saturate((viewDepth - blendStart) / max(far - blendStart, 1e-4)));
    }

    const float fadeStart = distance * u_ShadowMap.z;
    lit = lerp(lit, 1.0, saturate((viewDepth - fadeStart) / max(distance - fadeStart, 1e-4)));

    return lerp(1.0, lit, u_ShadowParams.y);
}

int ShadowCascadeAt(float3 worldPosition)
{
    const uint count = uint(u_ShadowParams.x);
    const float viewDepth = dot(worldPosition - u_CameraPosition.xyz, u_ShadowCamera.xyz);
    if (count == 0 || viewDepth >= u_ShadowCamera.w)
        return -1;

    uint cascade = 0;
    while (cascade + 1 < count && viewDepth > u_ShadowCascades[cascade].x)
        ++cascade;
    return int(cascade);
}

float3 CascadeDebugTint(int cascade)
{
    static const float3 tints[4] = {
        float3(1.00, 0.35, 0.35),
        float3(0.35, 1.00, 0.35),
        float3(0.35, 0.50, 1.00),
        float3(1.00, 1.00, 0.30)
    };
    return cascade < 0 ? float3(1.0, 1.0, 1.0) : tints[cascade];
}

float3 ShadeSurface(Surface surface, float3 worldPosition)
{
    const float3 N = normalize(surface.Normal);
    const float3 V = normalize(u_CameraPosition.xyz - worldPosition);
    const float NoV = max(dot(N, V), 1e-4);

    const float roughness = clamp(surface.Roughness, 0.045, 1.0);
    const float alpha = roughness * roughness;
    const float metallic = saturate(surface.Metallic);
    const float3 diffuseColor = surface.BaseColor * (1.0 - metallic);
    const float3 f0 = lerp(float3(0.04, 0.04, 0.04), surface.BaseColor, metallic);

    const float3 R = reflect(-V, N);

    float3 specular;
    if (u_EnvironmentSpecular.w > 0.5)
    {
        const float3 lookup = IntoMap(R, u_EnvironmentSpecular.x, u_EnvironmentSpecular.y);
        const float3 radiance = _EnvironmentSpecular.SampleLevel(_EnvironmentSpecularSampler, lookup,
                                                                 roughness * u_EnvironmentSpecular.z).rgb;
        const float2 dfg = _BrdfLut.SampleLevel(_BrdfLutSampler, float2(NoV, roughness), 0.0).rg;
        specular = radiance * (f0 * dfg.x + dfg.y);
    } else
        specular = EvaluateAmbient(R) * EnvironmentBRDF(f0, roughness, NoV);

    float3 color = (EvaluateAmbient(N) * diffuseColor + specular) * surface.Occlusion;

    const float shadow = EvaluateShadow(worldPosition, N);

    for (uint i = 0; i < u_Light3DCount.x; ++i)
    {
        const DirectionalLight3D light = u_DirectionalLights[i];
        const float3 radiance = light.Direction.w > 0.5 ? light.Color.rgb * shadow : light.Color.rgb;
        color += EvaluateLight(N, V, NoV, alpha, diffuseColor, f0, -light.Direction.xyz, radiance);
    }

    for (uint j = 0; j < u_Light3DCount.y; ++j)
    {
        const Light3D light = u_Lights3D[j];
        const float3 offset = light.PositionRange.xyz - worldPosition;
        const float range = light.PositionRange.w;
        const float distanceSquared = dot(offset, offset);
        if (distanceSquared >= range * range) continue;

        const float3 L = offset * rsqrt(max(distanceSquared, 1e-8));

        const float ratio = distanceSquared / (range * range);
        const float window = saturate(1.0 - ratio * ratio);
        const float attenuation = window * window / (distanceSquared + 1.0);

        const float cone = smoothstep(light.DirectionOuter.w, light.ColorInner.w, dot(-L, light.DirectionOuter.xyz));

        color += EvaluateLight(N, V, NoV, alpha, diffuseColor, f0, L, light.ColorInner.rgb * attenuation * cone);
    }

    if (u_ShadowMap.w > 0.5)
        color *= CascadeDebugTint(ShadowCascadeAt(worldPosition));

    return color + surface.Emission;
}

float2 MotionVector(MeshVertexOutput input)
{
    const float2 current = input.CurrentClip.xy / input.CurrentClip.w;
    const float2 previous = input.PreviousClip.xy / input.PreviousClip.w;
    return (current - previous) * 0.5;
}

MeshVertexOutput ApplyFacing(MeshVertexOutput input, bool frontFace)
{
    if (!frontFace)
    {
        input.Normal = -input.Normal;
        input.Tangent.w = -input.Tangent.w;
    }
    return input;
}

#ifdef ENTITY_ID

#define BYTEFORGE_MESH_FRAGMENT(shade)                                          \
    struct PSOutput                                                             \
    {                                                                           \
        float4 Color    : SV_Target0;                                           \
        float2 Velocity : SV_Target1;                                           \
        uint   EntityId : SV_Target2;                                           \
    };                                                                          \
                                                                                \
    PSOutput PSMain(MeshVertexOutput input, bool frontFace : SV_IsFrontFace)    \
    {                                                                           \
        PSOutput output;                                                        \
        output.Color = float4(shade(ApplyFacing(input, frontFace)), 1.0);       \
        output.Velocity = MotionVector(input);                                  \
        output.EntityId = input.EntityId;                                       \
        return output;                                                          \
    }

#else

#define BYTEFORGE_MESH_FRAGMENT(shade)                                          \
    struct PSOutput                                                             \
    {                                                                           \
        float4 Color    : SV_Target0;                                           \
        float2 Velocity : SV_Target1;                                           \
    };                                                                          \
                                                                                \
    PSOutput PSMain(MeshVertexOutput input, bool frontFace : SV_IsFrontFace)    \
    {                                                                           \
        PSOutput output;                                                        \
        output.Color = float4(shade(ApplyFacing(input, frontFace)), 1.0);       \
        output.Velocity = MotionVector(input);                                  \
        return output;                                                          \
    }

#endif

#define BYTEFORGE_SURFACE(surface)                                                  \
    float3 BYTEFORGE_ShadeSurface_##surface(MeshVertexOutput input)                 \
    {                                                                               \
        return ShadeSurface(surface(input), input.WorldPosition);                   \
    }                                                                               \
    BYTEFORGE_MESH_FRAGMENT(BYTEFORGE_ShadeSurface_##surface)

#endif
