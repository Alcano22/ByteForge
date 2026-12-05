#include "Engine/Renderer/ShadowCascades.h"

#include <glm/gtc/matrix_transform.hpp>

#include <array>
#include <cmath>

namespace ByteForge
{
    namespace
    {
        constexpr f32 DepthMargin = 1.0f;

        glm::vec3 Unproject(const glm::mat4& inverse, const glm::vec2& ndc, const f32 depth)
        {
            const glm::vec4 point = inverse * glm::vec4(ndc, depth, 1.0f);
            return glm::vec3(point) / point.w;
        }
    }

    ShadowCascadeSet ComputeShadowCascades(const ShadowCascadeInput& input)
    {
        ShadowCascadeSet result;
        const ShadowSettings settings = input.Settings.Sanitized();

        const glm::mat4 inverse = glm::inverse(input.CameraViewProjection);
        constexpr std::array<glm::vec2, 4> ndc{{ { -1.0f, -1.0f }, { 1.0f, -1.0f }, { 1.0f, 1.0f }, { -1.0f, 1.0f } }};

        std::array<glm::vec3, 4> nearCorners{};
        std::array<glm::vec3, 4> farCorners{};
        glm::vec3 nearCenter(0.0f);
        glm::vec3 farCenter(0.0f);
        for (usize i = 0; i < ndc.size(); ++i)
        {
            nearCorners[i] = Unproject(inverse, ndc[i], 0.0f);
            farCorners[i] = Unproject(inverse, ndc[i], 1.0f);
            nearCenter += nearCorners[i] * 0.25f;
            farCenter += farCorners[i] * 0.25f;
        }

        const glm::vec3 axis = farCenter - nearCenter;
        const f32 axisLength = glm::length(axis);
        const f32 lightLength = glm::length(input.LightDirection);
        if (!std::isfinite(axisLength) || axisLength <= 0.0f || !std::isfinite(lightLength) || lightLength <= 0.0f)
            return result;

        const glm::vec3 forward = axis / axisLength;
        const f32 nearDepth = glm::dot(nearCenter - input.CameraPosition, forward);
        const f32 farDepth = glm::dot(farCenter - input.CameraPosition, forward);
        const f32 distance = std::min(farDepth, settings.Distance);
        if (distance <= nearDepth)
            return result;

        result.CameraForward = forward;
        result.Distance = distance;

        const auto corner = [&](const usize index, const f32 depth)
        {
            const f32 t = (depth - nearDepth) / (farDepth - nearDepth);
            return glm::mix(nearCorners[index], farCorners[index], t);
        };

        const glm::vec3 light = input.LightDirection / lightLength;
        const glm::vec3 up = std::abs(light.y) > 0.99f ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
        const f32 resolution = static_cast<f32>(settings.Resolution);

        f32 start = nearDepth;
        for (u32 i = 0; i < settings.CascadeCount; ++i)
        {
            const f32 fraction = static_cast<f32>(i + 1) / static_cast<f32>(settings.CascadeCount);
            const f32 uniform = nearDepth + (distance - nearDepth) * fraction;
            const f32 logarithmic = nearDepth > 0.0f ? nearDepth * std::pow(distance / nearDepth, fraction) : uniform;
            const f32 end = glm::mix(uniform, logarithmic, ShadowSplitLambda);

            std::array<glm::vec3, 8> slice{};
            glm::vec3 center(0.0f);
            for (usize c = 0; c < 4; ++c)
            {
                slice[c] = corner(c, start);
                slice[c + 4] = corner(c, end);
                center += (slice[c] + slice[c + 4]) * 0.125f;
            }

            f32 radius = 0.0f;
            for (const glm::vec3& point : slice)
                radius = std::max(radius, glm::length(point - center));
            radius = std::ceil(radius * 16.0f) / 16.0f;

            const f32 back = std::max(radius, glm::dot(center, light) - input.CasterMinDepth) + DepthMargin;
            const glm::mat4 view = glm::lookAt(center - light * back, center, up);
            const f32 depthRange = back + radius;
            glm::mat4 projection = glm::ortho(-radius, radius, -radius, radius, 0.0f, depthRange);

            const glm::vec4 origin = projection * view * glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
            const glm::vec2 texel = glm::vec2(origin) * (resolution * 0.5f);
            const glm::vec2 offset = (glm::round(texel) - texel) / (resolution * 0.5f);
            projection[3][0] += offset.x;
            projection[3][1] += offset.y;

            result.Cascades.push_back({
                .ViewProjection = projection * view,
                .FarDepth       = end,
                .TexelSize      = 2.0f * radius / resolution,
                .DepthRange     = depthRange
            });

            start = end - ShadowBlendFraction * (end - start);
        }

        return result;
    }
}
