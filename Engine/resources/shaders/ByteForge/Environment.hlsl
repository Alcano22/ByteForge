#ifndef BYTEFORGE_ENVIRONMENT_HLSL
#define BYTEFORGE_ENVIRONMENT_HLSL

static const float EnvironmentPI = 3.14159265359;

float3 EvaluateGradient(float3 direction, float3 sky, float3 horizon, float3 ground)
{
    if (direction.y >= 0.0)
        return lerp(horizon, sky, pow(saturate(direction.y), 0.5));
    return lerp(horizon, ground, pow(saturate(-direction.y), 0.3));
}

float2 EquirectUV(float3 direction)
{
    return float2(atan2(direction.x, -direction.z) / (2.0 * EnvironmentPI) + 0.5,
                  acos(clamp(direction.y, -1.0, 1.0)) / EnvironmentPI);
}

float3 IntoMap(float3 direction, float s, float c)
{
    return float3(c * direction.x - s * direction.z, direction.y, s * direction.x + c * direction.z);
}

#endif
