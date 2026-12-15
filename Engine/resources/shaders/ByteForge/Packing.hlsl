#ifndef BYTEFORGE_PACKING_HLSL
#define BYTEFORGE_PACKING_HLSL

float2 OctahedralWrap(float2 v)
{
    return (1.0 - abs(v.yx)) * select(v >= 0.0, float2(1.0, 1.0), float2(-1.0, -1.0));
}

float2 EncodeOctahedral(float3 n)
{
    n /= abs(n.x) + abs(n.y) + abs(n.z);
    return n.z >= 0.0 ? n.xy : OctahedralWrap(n.xy);
}

float3 DecodeOctahedral(float2 encoded)
{
    float3 n = float3(encoded, 1.0 - abs(encoded.x) - abs(encoded.y));
    const float t = saturate(-n.z);
    n.xy += select(n.xy >= 0.0, float2(-t, -t), float2(t, t));
    return normalize(n);
}

#endif
