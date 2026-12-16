static const uint ThreadCount = 64;

static const uint CounterDead   = 0;
static const uint CounterAlive0 = 1;
static const uint CounterEmit   = 3;

static const float TwoPi = 6.28318530718;

struct SimulationParams
{
    float3 Gravity;
    float DeltaTime;
    float Drag;
    uint EmitCount;
    uint Seed;
    uint Step;
    uint Current;
    uint Capacity;
};

[[vk::push_constant]] SimulationParams u_Params;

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
    uint _Pad;
};

#if defined(EMIT) || defined(SIMULATE)
[[vk::binding(0, 1)]] RWStructuredBuffer<Particle> u_Particles;
[[vk::binding(1, 1)]] RWStructuredBuffer<uint> u_DeadList;
[[vk::binding(2, 1)]] RWStructuredBuffer<uint> u_AliveLists;
#endif

[[vk::binding(3, 1)]] RWStructuredBuffer<uint> u_Counters;

#if defined(BEGIN) || defined(FINISH)
[[vk::binding(4, 1)]] RWStructuredBuffer<uint> u_Arguments;
#endif

uint NextList() { return 1 - u_Params.Current; }

#if defined(BEGIN)

[numthreads(1, 1, 1)]
void CSMain()
{
    const uint alive = u_Counters[CounterAlive0 + u_Params.Current];
    const uint emit = min(u_Params.EmitCount, u_Counters[CounterDead]);

    u_Counters[CounterEmit] = emit;
    u_Counters[CounterAlive0 + NextList()] = 0;

    u_Arguments[0] = (emit + ThreadCount - 1) / ThreadCount;
    u_Arguments[1] = 1;
    u_Arguments[2] = 1;

    u_Arguments[3] = (alive + emit + ThreadCount - 1) / ThreadCount;
    u_Arguments[4] = 1;
    u_Arguments[5] = 1;
}

#elif defined(EMIT)

[[vk::binding(5, 1)]] cbuffer EmitterUBO
{
    float4x4 u_EmitterTransform;
    float4 u_StartColor;
    float4 u_LifetimeSpeed;
    float4 u_SizeRotation;
    float4 u_RotationSpeedShape;
    float4 u_BoxSize;
    uint4 u_Shape;
};

uint Hash(uint value)
{
    const uint state = value * 747796405u + 2891336453u;
    const uint word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    return (word >> 22u) ^ word;
}

float Random(inout uint state)
{
    state = Hash(state);
    return float(state >> 8) * (1.0 / 16777216.0);
}

float RandomRange(inout uint state, float low, float high)
{
    return lerp(low, high, Random(state));
}

float3 RandomDirection(inout uint state)
{
    const float z = Random(state) * 2.0 - 1.0;
    const float phi = Random(state) * TwoPi;
    const float r = sqrt(max(0.0, 1.0 - z * z));
    return float3(r * cos(phi), r * sin(phi), z);
}

void SampleShape(inout uint state, out float3 position, out float3 direction)
{
    const float radius = u_RotationSpeedShape.z;
    const bool surface = u_BoxSize.w > 0.5;

    switch (u_Shape.x)
    {
        case 1: // Sphere
        case 2: // Hemisphere
        {
            direction = RandomDirection(state);
            if (u_Shape.x == 2)
                direction.y = abs(direction.y);
            position = direction * radius * (surface ? 1.0 : pow(Random(state), 1.0 / 3.0));
            break;
        }
        case 3: // Cone
        {
            const float angle = Random(state) * TwoPi;
            const float distance = radius * (surface ? 1.0 : sqrt(Random(state)));
            position = float3(cos(angle), 0.0, sin(angle)) * distance;

            const float cosTheta = lerp(1.0, cos(u_RotationSpeedShape.w), Random(state));
            const float sinTheta = sqrt(max(0.0, 1.0 - cosTheta * cosTheta));
            const float phi = Random(state) * TwoPi;
            direction = float3(sinTheta * cos(phi), cosTheta, sinTheta * sin(phi));
            break;
        }
        case 4: // Box
        {
            float3 local = float3(Random(state), Random(state), Random(state)) - 0.5;
            if (surface)
            {
                const uint axis = min(uint(Random(state) * 3.0), 2u);
                local[axis] = Random(state) < 0.5 ? -0.5 : 0.5;
            }
            position = local * u_BoxSize.xyz;
            direction = float3(0.0, 1.0, 0.0);
            break;
        }
        case 5: // Circle
        {
            const float angle = Random(state) * TwoPi;
            direction = float3(cos(angle), sin(angle), 0.0);
            position = direction * radius * (surface ? 1.0 : sqrt(Random(state)));
            break;
        }
        default: // Point
        {
            position = 0.0;
            direction = RandomDirection(state);
            break;
        }
    }
}

[numthreads(ThreadCount, 1, 1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
    if (id.x >= u_Counters[CounterEmit]) return;

    uint free;
    InterlockedAdd(u_Counters[CounterDead], 0xFFFFFFFFu, free);
    const uint index = u_DeadList[free - 1];

    uint state = Hash(u_Params.Seed + Hash(u_Params.Step + Hash(id.x)));

    float3 position;
    float3 direction;
    SampleShape(state, position, direction);

    const float3 worldDirection = mul(u_EmitterTransform, float4(direction, 0.0)).xyz;
    const float length2 = dot(worldDirection, worldDirection);

    Particle particle;
    particle.Position = mul(u_EmitterTransform, float4(position, 1.0)).xyz;
    particle.Age = 0.0;
    particle.Lifetime = RandomRange(state, u_LifetimeSpeed.x, u_LifetimeSpeed.y);
    particle.Velocity = (length2 > 1e-12 ? worldDirection * rsqrt(length2) : direction) *
                        RandomRange(state, u_LifetimeSpeed.z, u_LifetimeSpeed.w);
    particle.Color = u_StartColor;
    particle.Size = RandomRange(state, u_SizeRotation.x, u_SizeRotation.y);
    particle.Rotation = RandomRange(state, u_SizeRotation.z, u_SizeRotation.w);
    particle.RotationSpeed = RandomRange(state, u_RotationSpeedShape.x, u_RotationSpeedShape.y);
    particle.Padding = 0;
    u_Particles[index] = particle;

    uint slot;
    InterlockedAdd(u_Counters[CounterAlive0 + u_Params.Current], 1, slot);
    u_AliveLists[u_Params.Current * u_Params.Capacity + slot] = index;
}

#elif defined(SIMULATE)

[numthreads(ThreadCount, 1, 1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
    const uint current = u_Params.Current;
    if (id.x >= u_Counters[CounterAlive0 + current]) return;

    const uint index = u_AliveLists[current * u_Params.Capacity + id.x];
    Particle particle = u_Particles[index];

    const float dt = u_Params.DeltaTime;
    particle.Age += dt;

    if (particle.Age >= particle.Lifetime)
    {
        uint free;
        InterlockedAdd(u_Counters[CounterDead], 1, free);
        u_DeadList[free] = index;
        return;
    }

    particle.Velocity += u_Params.Gravity * dt;
    particle.Velocity *= exp(-u_Params.Drag * dt);
    particle.Position += particle.Velocity * dt;
    particle.Rotation += particle.RotationSpeed * dt;
    u_Particles[index] = particle;

    uint slot;
    InterlockedAdd(u_Counters[CounterAlive0 + NextList()], 1, slot);
    u_AliveLists[NextList() * u_Params.Capacity + slot] = index;
}

#elif defined(FINISH)

[numthreads(1, 1, 1)]
void CSMain()
{
    u_Arguments[6] = 6;
    u_Arguments[7] = u_Counters[CounterAlive0 + NextList()];
    u_Arguments[8] = 0;
    u_Arguments[9] = 0;
}

#endif
