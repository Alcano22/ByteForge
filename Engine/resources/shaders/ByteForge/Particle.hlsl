#ifndef BYTEFORGE_PARTICLE_HLSL
#define BYTEFORGE_PARTICLE_HLSL

struct Particle
{
    float3 Position;
    float Age;
    float3 Velocity;
    float Lifetime;
    float4 Color;
    float Size;
    float Rotation;
    float RotationSpeed;
    uint Padding;
};

#endif
