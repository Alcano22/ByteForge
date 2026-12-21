find_package(Catch2 3 CONFIG REQUIRED)
find_package(LibArchive REQUIRED)

add_executable(ByteForgeTests
        src/Main.cpp
        src/TestUtilities.cpp
        src/Core/ErrorTests.cpp
        src/Core/SemanticVersionTests.cpp
        src/Core/Utf8Tests.cpp
        src/Core/RandomTests.cpp
        src/Core/DotNetLocatorTests.cpp
        src/Core/StringUtilsTests.cpp
        src/Core/GameWindowTests.cpp
        src/Math/FrustumTests.cpp
        src/Math/KeyframeTests.cpp
        src/Scene/UUIDTests.cpp
        src/Scene/TransformTests.cpp
        src/Scene/SceneTests.cpp
        src/Scene/SceneRuntimeTests.cpp
        src/Scene/SpriteRendererTests.cpp
        src/Scene/Light2DTests.cpp
        src/Scene/Light3DTests.cpp
        src/Scene/TilemapTests.cpp
        src/Scene/TilemapEditingTests.cpp
        src/Scene/TilemapCollisionTests.cpp
        src/Scene/SceneCameraTests.cpp
        src/Scene/MeshRendererTests.cpp
        src/Scene/ParticleEmitterComponentTests.cpp
        src/Scene/ParticleEmissionTests.cpp
        src/Scene/PhysicsInterpolationTests.cpp
        src/Audio/AudioSpatialTests.cpp
        src/Audio/AudioWaveformTests.cpp
        src/Renderer/Light2DPreparationTests.cpp
        src/Renderer/Light3DPreparationTests.cpp
        src/Renderer/MeshTangentsTests.cpp
        src/Renderer/EnvironmentTests.cpp
        src/Renderer/ShadowCascadesTests.cpp
        src/Renderer/ShadowAtlasTests.cpp
        src/Renderer/ImageEncoderTests.cpp
        src/Renderer/MaterialSetTests.cpp
        src/Renderer/ShaderStageTests.cpp
        src/Renderer/DispatchSizeTests.cpp
        src/Renderer/StorageAccessTests.cpp
        src/Renderer/ComputeGpuTests.cpp
        src/Renderer/BuiltInShaderTests.cpp
        src/Scripting/InputAPITests.cpp
        src/Scripting/MathAPITests.cpp
        src/Scripting/LogicAPITests.cpp
        src/Scripting/VectorAPITests.cpp
        src/Scripting/StringAPITests.cpp
        src/Scripting/TimeAPITests.cpp
        src/Scripting/RandomAPITests.cpp
        src/Scripting/TilemapAPITests.cpp
        src/Scripting/Physics3DAPITests.cpp
        src/Scripting/ScriptAPICompatibilityTests.cpp
        src/Scripting/ScriptGraphTests.cpp
        src/Scripting/ScriptGraphFlowTests.cpp
        src/Scripting/ScriptGraphVariableTests.cpp
        src/Scripting/ScriptGraphDebugTests.cpp
        src/Scripting/ScriptGraphClipboardTests.cpp
        src/Scripting/ScriptGraphCommentTests.cpp
        src/Scripting/ScriptGraphWildcardTests.cpp
        src/Scripting/ScriptGraphEventTests.cpp
        src/Scripting/ScriptGraphFunctionTests.cpp
        src/Scripting/ScriptGraphWatchTests.cpp
        src/Scripting/ScriptEnumTests.cpp
        src/Scripting/ScriptFieldOverrideTests.cpp
        src/Scripting/ParticleAPITests.cpp
        src/Scripting/EntityAPITests.cpp
        src/Scripting/SpriteRendererAPITests.cpp
        src/Scripting/UIAPITests.cpp
        src/Scripting/CameraLightAPITests.cpp
        src/Scripting/MeshAPITests.cpp
        src/Scripting/ColliderAPITests.cpp
        src/Scripting/ManagedMenuPathTests.cpp
        src/Input/InputGamepadTests.cpp
        src/Input/InputControlTests.cpp
        src/Input/InputActionSystemTests.cpp
        src/Input/DualSenseTriggerEffectTests.cpp
        src/UI/GameUITests.cpp
        src/Text/FontAtlasTests.cpp
        src/Text/FontAtlasFileTests.cpp
        src/Text/TextLayoutTests.cpp
        src/Text/TextLayoutCacheTests.cpp
        src/Text/RichTextTests.cpp
        src/Assets/PakTests.cpp
        src/Assets/PrefabTests.cpp
        src/Assets/InputActionsTests.cpp
        src/Assets/MaterialAssetTests.cpp
        src/Assets/SpriteSheetTests.cpp
        src/Assets/SpriteTests.cpp
        src/Assets/TilesetTests.cpp
        src/Assets/ModelTests.cpp
        src/Assets/ShaderAssetTests.cpp
        src/Assets/DirectoryWatcherTests.cpp
        src/Assets/AssetSyncTests.cpp
        src/Assets/AnimationClipAssetTests.cpp
        src/Assets/PhysicsMaterialTests.cpp
        src/Assets/AsyncStoreTests.cpp
        src/Assets/ModelCacheTests.cpp
        src/Assets/ParticleSystemTests.cpp
        src/Assets/RenderPipelineTests.cpp
        src/Project/ProjectTests.cpp
        src/Project/ProjectSettingsTests.cpp
        src/Project/RecentProjectsTests.cpp
        src/Hub/TestArchives.cpp
        src/Hub/ArchiveTests.cpp
        src/Hub/EditorChoiceTests.cpp
        src/Hub/EditorInstallsTests.cpp
        src/Hub/EditorManifestTests.cpp
        src/Hub/EditorReleasesTests.cpp
        src/Hub/DotNetPackageTests.cpp
)

target_include_directories(ByteForgeTests PRIVATE src ${CMAKE_SOURCE_DIR}/Engine/src)

target_compile_definitions(ByteForgeTests PRIVATE
        BYTEFORGE_TEST_FONT="${CMAKE_SOURCE_DIR}/Engine/resources/fonts/inter_regular.ttf"
        BYTEFORGE_SHADER_DIR="${CMAKE_SOURCE_DIR}/Engine/resources/shaders"
)

target_link_libraries(ByteForgeTests PRIVATE
        Engine
        HubCore
        LibArchive::LibArchive
        Catch2::Catch2
        ByteForgeWarnings
)

set_target_properties(ByteForgeTests PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${BYTEFORGE_TESTS_DIR})

byteforge_add_engine_shaders(ByteForgeTests ${BYTEFORGE_TESTS_DIR})

byteforge_deploy_runtime(ByteForgeTests)

include(Catch)
catch_discover_tests(ByteForgeTests DISCOVERY_MODE PRE_TEST PROPERTIES SKIP_RETURN_CODE 4)
