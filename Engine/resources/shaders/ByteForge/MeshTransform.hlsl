#ifndef BYTEFORGE_MESH_TRANSFORM_HLSL
#define BYTEFORGE_MESH_TRANSFORM_HLSL

float4x4 RowsToMatrix(float4 rows[3])
{
    return float4x4(rows[0], rows[1], rows[2], float4(0.0, 0.0, 0.0, 1.0));
}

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

float2 ClipMotion(float4 currentClip, float4 previousClip)
{
    return (currentClip.xy / currentClip.w - previousClip.xy / previousClip.w) * 0.5;
}

#endif
