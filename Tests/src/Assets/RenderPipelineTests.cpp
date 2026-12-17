#include "TestUtilities.h"

#include <Engine/Assets/RenderPipeline.h>

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

using namespace ByteForge;

TEST_CASE("A render pipeline survives the round trip through JSON", "[assets][renderer]")
{
    RenderPipelineData data;
    data.Shadows.Sun = false;
    data.Shadows.Quality.CascadeCount = 2;
    data.Shadows.Quality.LocalResolution = 4096;
    data.AmbientOcclusion.HalfResolution = false;
    data.Reflections.Resolution = 512;
    data.OpaqueTexture = false;
    data.PostProcessing.Bloom = false;
    data.PostProcessing.MaxAntiAliasing = AntiAliasingMode::FXAA;

    const Result<RenderPipelineData> parsed = ParseRenderPipeline(SerializeRenderPipeline(data));

    Tests::RequireSuccess(parsed);
    CHECK(*parsed == data);
}

TEST_CASE("Missing values in a render pipeline fall back to the defaults", "[assets][renderer]")
{
    const Result<RenderPipelineData> parsed = ParseRenderPipeline(nlohmann::json::object());

    Tests::RequireSuccess(parsed);
    CHECK(*parsed == RenderPipelineData{});
}

TEST_CASE("A render pipeline clamps values it cannot use", "[assets][renderer]")
{
    const nlohmann::json json{
        { "shadows",        { { "cascades", 99 }, { "resolution", 3000 } } },
        { "reflections",    { { "resolution", 100000 } } },
        { "postProcessing", { { "maxAntiAliasing", "SuperSampling" } } }
    };

    const Result<RenderPipelineData> parsed = ParseRenderPipeline(json);

    Tests::RequireSuccess(parsed);
    CHECK(parsed->Shadows.Quality.CascadeCount == ShadowSettings::MaxCascades);
    CHECK(parsed->Shadows.Quality.Resolution == 2048);
    CHECK(parsed->Reflections.Resolution == RenderPipelineReflections::MaxResolution);
    CHECK(parsed->PostProcessing.MaxAntiAliasing == RenderPipelinePostProcessing{}.MaxAntiAliasing);
}

TEST_CASE("A render pipeline limits what a camera asks for", "[assets][renderer]")
{
    RenderPipelineData pipeline;
    pipeline.PostProcessing.Bloom = false;
    pipeline.PostProcessing.MaxAntiAliasing = AntiAliasingMode::FXAA;

    TonemapSettings camera;
    camera.Bloom.Enabled = true;
    camera.AntiAliasing = AntiAliasingMode::TAA;

    const TonemapSettings limited = pipeline.Limit(camera);
    CHECK_FALSE(limited.Bloom.Enabled);
    CHECK(limited.AntiAliasing == AntiAliasingMode::FXAA);

    camera.AntiAliasing = AntiAliasingMode::None;
    CHECK(pipeline.Limit(camera).AntiAliasing == AntiAliasingMode::None);
}

TEST_CASE("Without a render pipeline asset the project's old shadow settings apply", "[assets][renderer]")
{
    ShadowSettings shadows;
    shadows.CascadeCount = 2;
    shadows.Resolution = 4096;

    const RenderPipelineData resolved = ResolveRenderPipeline(UUID{ 0 }, shadows);

    CHECK(resolved.Shadows.Quality == shadows);
    CHECK(resolved.AmbientOcclusion == RenderPipelineAmbientOcclusion{});
}
