struct LutParams
{
    uint Size;
    uint SampleCount;
};

[[vk::push_constant]] LutParams u_Params;

[[vk::binding(0, 1)]] [[vk::image_format("rg16f")]] RWTexture2D<float2> u_Lut;

static const float LutPI = 3.14159265358979;

float RadicalInverse(uint bits)
{
    return float(reversebits(bits)) * 2.3283064365386963e-10;
}

float3 ImportanceSampleGGX(float2 xi, float alpha)
{
    const float phi = 2.0 * LutPI * xi.x;
    const float a2 = alpha * alpha;
    const float cosTheta = sqrt((1.0 - xi.y) / (1.0 + (a2 - 1.0) * xi.y));
    const float sinTheta = sqrt(max(0.0, 1.0 - cosTheta * cosTheta));
    return float3(sinTheta * cos(phi), sinTheta * sin(phi), cosTheta);
}

float SmithGGXCorrelated(float NoV, float NoL, float alpha)
{
    const float a2 = alpha * alpha;
    const float lambdaV = NoL * sqrt(NoV * NoV * (1.0 - a2) + a2);
    const float lambdaL = NoV * sqrt(NoL * NoL * (1.0 - a2) + a2);
    return 0.5 / (lambdaV + lambdaL);
}

[numthreads(8, 8, 1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
    if (id.x >= u_Params.Size || id.y >= u_Params.Size) return;

    const float size = float(u_Params.Size);
    const float roughness = (float(id.y) + 0.5) / size;
    const float alpha = roughness * roughness;
    const float NoV = max((float(id.x) + 0.5) / size, 1e-4);
    const float3 V = float3(sqrt(1.0 - NoV * NoV), 0.0, NoV);

    float2 sum = 0.0;
    for (uint i = 0; i < u_Params.SampleCount; ++i)
    {
        const float2 xi = float2(float(i) / float(u_Params.SampleCount), RadicalInverse(i));
        const float3 H = ImportanceSampleGGX(xi, alpha);
        const float VoH = dot(V, H);
        const float3 L = 2.0 * VoH * H - V;

        const float NoL = L.z;
        const float NoH = H.z;
        if (NoL <= 0.0 || VoH <= 0.0 || NoH <= 0.0) continue;

        const float weight = SmithGGXCorrelated(NoV, NoL, alpha) * 4.0 * NoL * VoH / NoH;
        const float fresnel = pow(1.0 - VoH, 5.0);
        sum += float2((1.0 - fresnel) * weight, fresnel * weight);
    }

    u_Lut[id.xy] = sum / float(max(u_Params.SampleCount, 1u));
}
