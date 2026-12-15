#ifndef BYTEFORGE_MESH_HLSL
#define BYTEFORGE_MESH_HLSL

#include "ByteForge/Scene.hlsl"
#include "ByteForge/MeshTransform.hlsl"

[[vk::binding(30, 1)]] TextureCube _EnvironmentSpecular;
[[vk::binding(31, 1)]] SamplerState _EnvironmentSpecularSampler;
[[vk::binding(32, 1)]] Texture2D _BrdfLut;
[[vk::binding(33, 1)]] SamplerState _BrdfLutSampler;
[[vk::binding(34, 1)]] Texture2DArray _ShadowMap;
[[vk::binding(35, 1)]] SamplerComparisonState _ShadowMapSampler;
[[vk::binding(36, 1)]] Texture2D _AmbientOcclusion;
[[vk::binding(37, 1)]] SamplerState _AmbientOcclusionSampler;
[[vk::binding(38, 1)]] Texture2D _SceneColor;
[[vk::binding(39, 1)]] SamplerState _SceneColorSampler;
[[vk::binding(40, 1)]] Texture2D _SceneColorHalf;
[[vk::binding(41, 1)]] SamplerState _SceneColorHalfSampler;
[[vk::binding(42, 1)]] Texture2D _SceneColorQuarter;
[[vk::binding(43, 1)]] SamplerState _SceneColorQuarterSampler;
[[vk::binding(44, 1)]] Texture2DArray _LocalShadowAtlas;
[[vk::binding(45, 1)]] SamplerComparisonState _LocalShadowAtlasSampler;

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
    float Alpha;
    float Transmission;
    float IOR;
    float Thickness;
    float Clearcoat;
    float ClearcoatRoughness;
    float3 ClearcoatNormal;
    float3 SheenColor;
    float SheenRoughness;
};

Surface DefaultSurface(MeshVertexOutput input)
{
    Surface surface;
    surface.BaseColor          = input.Tint.rgb;
    surface.Metallic           = 0.0;
    surface.Roughness          = 0.5;
    surface.Occlusion          = 1.0;
    surface.Emission           = float3(0.0, 0.0, 0.0);
    surface.Normal             = normalize(input.Normal);
    surface.Alpha              = input.Tint.a;
    surface.Transmission       = 0.0;
    surface.IOR                = 1.5;
    surface.Thickness          = 0.0;
    surface.Clearcoat          = 0.0;
    surface.ClearcoatRoughness = 0.0;
    surface.ClearcoatNormal    = surface.Normal;
    surface.SheenColor         = float3(0.0, 0.0, 0.0);
    surface.SheenRoughness     = 0.0;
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

float2 MapUV(float2 uv, float4 transform)
{
    return uv * transform.xy + transform.zw;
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

float3 SpecularLobe(float3 N, float3 V, float NoV, float alpha, float3 f0, float3 L)
{
    const float NoL = saturate(dot(N, L));
    if (NoL <= 0.0) return float3(0.0, 0.0, 0.0);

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

    return distribution * visibility * fresnel * PI * NoL;
}

float SheenLobe(float3 N, float3 V, float NoV, float roughness, float3 L)
{
    const float NoL = saturate(dot(N, L));
    if (NoL <= 0.0)
        return 0.0;

    const float3 H = normalize(L + V);
    const float NoH = saturate(dot(N, H));

    const float alpha = roughness * roughness;
    const float invAlpha = 1.0 / alpha;
    const float sin2h = max(1.0 - NoH * NoH, 0.0078125);
    const float distribution = (2.0 + invAlpha) * pow(sin2h, invAlpha * 0.5) / (2.0 * PI);

    const float visibility = saturate(1.0 / (4.0 * (NoL + NoV - NoL * NoV)));

    return distribution * visibility * PI * NoL;
}

float SheenAmbient(float NoV, float roughness)
{
    const float r2 = roughness * roughness;
    const float a = roughness < 0.25 ? -339.2 * r2 + 161.4 * roughness - 25.9 : -8.48 * r2 + 14.3 * roughness - 9.95;
    const float b = roughness < 0.25 ? 44.0 * r2 - 23.7 * roughness + 3.26 : 1.97 * r2 - 3.27 * roughness + 0.72;
    const float dg = exp(a * NoV + b) + (roughness < 0.25 ? 0.0 : 0.1 * (roughness - 0.25));
    return saturate(dg / PI) * PI;
}

struct Layers
{
    float CoatStrength;
    float3 CoatN;
    float CoatNoV;
    float CoatAlpha;
    float3 SheenColor;
    float SheenRoughness;
};

struct LayerLight
{
    float3 Coat;
    float3 Sheen;
};

void EvaluateLight(float3 N, float3 V, float NoV, float alpha, float3 diffuseColor, float3 f0, Layers layers,
                   float3 L, float3 radiance, inout float3 diffuse, inout float3 specular, inout LayerLight layerLight)
{
    const float NoL = saturate(dot(N, L));
    if (NoL > 0.0)
    {
        diffuse += diffuseColor * radiance * NoL;
        specular += SpecularLobe(N, V, NoV, alpha, f0, L) * radiance;

        if (any(layers.SheenColor > 0.0))
            layerLight.Sheen += SheenLobe(N, V, NoV, layers.SheenRoughness, L) * layers.SheenColor * radiance;
    }

    if (layers.CoatStrength > 0.0)
        layerLight.Coat += SpecularLobe(layers.CoatN, V, layers.CoatNoV, layers.CoatAlpha, float3(0.04, 0.04, 0.04), L) * radiance;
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

float SampleLocalShadow(Light3D light, float3 worldPosition, float3 normal)
{
    const int first = int(light.Shadow.x);
    if (first < 0 || (u_Draw.Flags & 1u) == 0)
        return 1.0;

    const float3 toSurface = worldPosition - light.PositionRange.xyz;

    uint index = uint(first);
    if (light.DirectionOuter.w < -1.5)
    {
        const float3 a = abs(toSurface);
        if (a.x >= a.y && a.x >= a.z)
            index += toSurface.x >= 0.0 ? 0u : 1u;
        else if (a.y >= a.z)
            index += toSurface.y >= 0.0 ? 2u : 3u;
        else
            index += toSurface.z >= 0.0 ? 4u : 5u;
    }

    const ShadowTile tile = u_ShadowTiles[index];

    const float distance = length(toSurface);
    const float texelWorld = tile.Rect.w * distance;
    const float3 towardLight = -toSurface / max(distance, 1e-5);
    const float3 position = worldPosition + normal * (light.Shadow.w * texelWorld)
                                          + towardLight * (light.Shadow.z * texelWorld);

    const float4 clip = mul(tile.ViewProjection, float4(position, 1.0));
    if (clip.w <= 0.0)
        return 1.0;

    const float3 coord = clip.xyz / clip.w;
    const float2 local = coord.xy * 0.5 + 0.5;
    if (any(local < 0.0) || any(local > 1.0) || coord.z > 1.0)
        return 1.0;

    const float texel = u_LocalShadowAtlas.x;
    const float2 uv = tile.Rect.xy + local * tile.Rect.z;
    const float2 low = tile.Rect.xy + texel * 0.5;
    const float2 high = tile.Rect.xy + tile.Rect.z - texel * 0.5;

    float lit = 0.0;
    [unroll]
    for (int y = -1; y <= 1; ++y)
    {
        [unroll]
        for (int x = -1; x <= 1; ++x)
        {
            const float2 tap = clamp(uv + float2(x, y) * texel, low, high);
            lit += _LocalShadowAtlas.SampleCmpLevelZero(_LocalShadowAtlasSampler, float3(tap, 0.0), coord.z);
        }
    }

    return lerp(1.0, lit / 9.0, light.Shadow.y);
}

float ScreenAmbientOcclusion(float2 pixel)
{
    if (u_AmbientOcclusion.x < 0.5)
        return 1.0;

    uint width, height;
    _AmbientOcclusion.GetDimensions(width, height);
    return _AmbientOcclusion.SampleLevel(_AmbientOcclusionSampler, pixel / float2(width, height), 0.0).r;
}

float SpecularOcclusion(float NoV, float occlusion, float roughness)
{
    return saturate(pow(NoV + occlusion, exp2(-16.0 * roughness - 1.0)) - 1.0 + occlusion);
}

static const uint SurfaceOpaque        = 0;
static const uint SurfaceAlpha         = 1;
static const uint SurfacePremultiplied = 2;
static const uint SurfaceAdditive      = 3;
static const uint SurfaceMultiply      = 4;

uint SurfaceMode() { return (u_Draw.Flags >> 1) & 7u; }

float4 ComposeColor(float4 color)
{
    const float alpha = saturate(color.a);
    switch (SurfaceMode())
    {
        case SurfaceAlpha:
        case SurfacePremultiplied: return float4(color.rgb * alpha, alpha);
        case SurfaceAdditive:      return float4(color.rgb, alpha);
        case SurfaceMultiply:      return float4(lerp(float3(1.0, 1.0, 1.0), color.rgb, alpha), alpha);
        default:                   return float4(color.rgb, 1.0);
    }
}

float4 ComposeSurface(float3 diffuse, float3 specular, float alpha)
{
    if (SurfaceMode() == SurfacePremultiplied)
    {
        const float a = saturate(alpha);
        return float4(diffuse * a + specular, a);
    }
    return ComposeColor(float4(diffuse + specular, alpha));
}

float4 StraightColor(float3 color) { return float4(color, 1.0); }
float4 StraightColor(float4 color) { return color; }

static const uint SceneColorFlag = 1u << 4;
static const uint UnlitFlag      = 1u << 5;

float3 SampleRefraction(float3 worldPosition, float3 N, float3 V, float ior, float thickness, float roughness)
{
    const float3 refracted = refract(-V, N, 1.0 / max(ior, 1.0));
    const float3 exit = worldPosition + refracted * max(thickness, 0.0);

    const float4 clip = mul(u_ViewProjection, float4(exit, 1.0));
    const float2 uv = saturate(clip.xy / max(clip.w, 1e-5) * 0.5 + 0.5);

    const float3 sharp = _SceneColor.SampleLevel(_SceneColorSampler, uv, 0.0).rgb;
    const float3 half = _SceneColorHalf.SampleLevel(_SceneColorHalfSampler, uv, 0.0).rgb;
    const float3 quarter = _SceneColorQuarter.SampleLevel(_SceneColorQuarterSampler, uv, 0.0).rgb;

    const float level = saturate(roughness) * 2.0;
    return level < 1.0 ? lerp(sharp, half, level) : lerp(half, quarter, level - 1.0);
}

float3 EnvironmentSpecular(float3 R, float roughness, float NoV, float3 f0, out float3 reflectance)
{
    if (u_EnvironmentSpecular.w > 0.5)
    {
        const float3 lookup = IntoMap(R, u_EnvironmentSpecular.x, u_EnvironmentSpecular.y);
        const float2 dfg = _BrdfLut.SampleLevel(_BrdfLutSampler, float2(NoV, roughness), 0.0).rg;
        reflectance = f0 * dfg.x + dfg.y;
        return _EnvironmentSpecular.SampleLevel(_EnvironmentSpecularSampler, lookup, roughness * u_EnvironmentSpecular.z).rgb;
    }

    reflectance = EnvironmentBRDF(f0, roughness, NoV);
    return EvaluateAmbient(R);
}

float4 ShadeSurface(Surface surface, float3 worldPosition, float2 pixel)
{
    if ((u_Draw.Flags & UnlitFlag) != 0)
        return ComposeSurface(surface.BaseColor, float3(0.0, 0.0, 0.0), surface.Alpha);

    const float3 N = normalize(surface.Normal);
    const float3 V = normalize(u_CameraPosition.xyz - worldPosition);
    const float NoV = max(dot(N, V), 1e-4);

    const float roughness = clamp(surface.Roughness, 0.045, 1.0);
    const float alpha = roughness * roughness;
    const float metallic = saturate(surface.Metallic);
    const float3 diffuseColor = surface.BaseColor * (1.0 - metallic);
    const float3 f0 = lerp(float3(0.04, 0.04, 0.04), surface.BaseColor, metallic);

    float3 reflectance;
    const float3 environmentRadiance = EnvironmentSpecular(reflect(-V, N), roughness, NoV, f0, reflectance);

    const float coatRoughness = clamp(surface.ClearcoatRoughness, 0.045, 1.0);
    Layers layers;
    layers.CoatStrength   = saturate(surface.Clearcoat);
    layers.CoatN          = normalize(surface.ClearcoatNormal);
    layers.CoatNoV        = max(dot(layers.CoatN, V), 1e-4);
    layers.CoatAlpha      = coatRoughness * coatRoughness;
    layers.SheenColor     = max(surface.SheenColor, float3(0.0, 0.0, 0.0));
    layers.SheenRoughness = clamp(surface.SheenRoughness, 0.07, 1.0);

    LayerLight layerLight;
    layerLight.Coat  = float3(0.0, 0.0, 0.0);
    layerLight.Sheen = float3(0.0, 0.0, 0.0);

    const float screenOcclusion = ScreenAmbientOcclusion(pixel);
    if (u_AmbientOcclusion.z > 0.5)
        return float4(screenOcclusion.xxx, 1.0);

    const float occlusion = min(surface.Occlusion, screenOcclusion);
    const float specularOcclusion = u_AmbientOcclusion.y > 0.5 ? SpecularOcclusion(NoV, occlusion, roughness)
                                                               : occlusion;

    const float3 ambient = EvaluateAmbient(N);
    float3 diffuse = ambient * diffuseColor * occlusion;
    float3 specular = environmentRadiance * reflectance * specularOcclusion;

    const float shadow = EvaluateShadow(worldPosition, N);

    for (uint i = 0; i < u_Light3DCount.x; ++i)
    {
        const DirectionalLight3D light = u_DirectionalLights[i];
        const float3 radiance = light.Direction.w > 0.5 ? light.Color.rgb * shadow : light.Color.rgb;
        EvaluateLight(N, V, NoV, alpha, diffuseColor, f0, layers, -light.Direction.xyz, radiance,
                      diffuse, specular, layerLight);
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
        if (cone <= 0.0) continue;

        const float lightShadow = SampleLocalShadow(light, worldPosition, N);

        EvaluateLight(N, V, NoV, alpha, diffuseColor, f0, layers, L,
                      light.ColorInner.rgb * attenuation * cone * lightShadow, diffuse, specular, layerLight);
    }

    if (surface.Transmission > 0.0 && (u_Draw.Flags & SceneColorFlag) != 0)
    {
        const float3 behind = SampleRefraction(worldPosition, N, V, surface.IOR, surface.Thickness, roughness);
        const float3 transmitted = behind * surface.BaseColor * (1.0 - reflectance);
        diffuse = lerp(diffuse, transmitted, saturate(surface.Transmission) * (1.0 - metallic));
    }

    float sheenScaling = 1.0;
    if (any(layers.SheenColor > 0.0))
    {
        layerLight.Sheen += ambient * layers.SheenColor * SheenAmbient(NoV, layers.SheenRoughness) * occlusion;

        const float sheenMax = max(layers.SheenColor.r, max(layers.SheenColor.g, layers.SheenColor.b));
        sheenScaling = 1.0 - 0.157 * sheenMax;
    }

    float coatAttenuation = 1.0;
    if (layers.CoatStrength > 0.0)
    {
        float3 coatReflectance;
        const float3 coatEnvironment = EnvironmentSpecular(reflect(-V, layers.CoatN), coatRoughness, layers.CoatNoV,
                                                           float3(0.04, 0.04, 0.04), coatReflectance);
        const float coatOcclusion = u_AmbientOcclusion.y > 0.5
                                  ? SpecularOcclusion(layers.CoatNoV, occlusion, coatRoughness) : occlusion;
        layerLight.Coat += coatEnvironment * coatReflectance * coatOcclusion;
        layerLight.Coat *= layers.CoatStrength;

        const float coatFresnel = 0.04 + 0.96 * pow(1.0 - layers.CoatNoV, 5.0);
        coatAttenuation = 1.0 - layers.CoatStrength * coatFresnel;
    }

    if (u_ShadowMap.w > 0.5)
    {
        const float3 tint = CascadeDebugTint(ShadowCascadeAt(worldPosition));
        diffuse *= tint;
        specular *= tint;
        layerLight.Coat *= tint;
        layerLight.Sheen *= tint;
    }

    const float3 baseDiffuse = diffuse * sheenScaling;
    const float3 baseSpecular = (specular + surface.Emission) * sheenScaling + layerLight.Sheen;
    return ComposeSurface(baseDiffuse * coatAttenuation, baseSpecular * coatAttenuation + layerLight.Coat, surface.Alpha);
}

float2 MotionVector(MeshVertexOutput input)
{
    return ClipMotion(input.CurrentClip, input.PreviousClip);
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
#define BYTEFORGE_MESH_ENTITY_OUTPUT uint EntityId : SV_Target2;
#define BYTEFORGE_MESH_ENTITY_WRITE  output.EntityId = input.EntityId;
#else
#define BYTEFORGE_MESH_ENTITY_OUTPUT
#define BYTEFORGE_MESH_ENTITY_WRITE
#endif

#define BYTEFORGE_MESH_PIXEL_SHADER(color)                                      \
    struct PSOutput                                                             \
    {                                                                           \
        float4 Color    : SV_Target0;                                           \
        float2 Velocity : SV_Target1;                                           \
        BYTEFORGE_MESH_ENTITY_OUTPUT                                            \
    };                                                                          \
                                                                                \
    PSOutput PSMain(MeshVertexOutput input, bool frontFace : SV_IsFrontFace)    \
    {                                                                           \
        const MeshVertexOutput facing = ApplyFacing(input, frontFace);          \
        PSOutput output;                                                        \
        output.Color = color;                                                   \
        output.Velocity = MotionVector(input);                                  \
        BYTEFORGE_MESH_ENTITY_WRITE                                             \
        return output;                                                          \
    }

#define BYTEFORGE_MESH_FRAGMENT(shade) \
    BYTEFORGE_MESH_PIXEL_SHADER(ComposeColor(StraightColor(shade(facing))))

#define BYTEFORGE_SURFACE(surface) \
    BYTEFORGE_MESH_PIXEL_SHADER(ShadeSurface(surface(facing), facing.WorldPosition, input.Position.xy))

#endif
