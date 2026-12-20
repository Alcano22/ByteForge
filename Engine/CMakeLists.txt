find_package(SDL3 CONFIG REQUIRED)
find_package(Vulkan REQUIRED)
find_package(VulkanMemoryAllocator CONFIG REQUIRED)
find_package(glm CONFIG REQUIRED)
find_package(spdlog CONFIG REQUIRED)
find_package(directx-dxc CONFIG REQUIRED)
find_package(imgui CONFIG REQUIRED)
find_package(unofficial-spirv-reflect CONFIG REQUIRED)
find_path(STB_INCLUDE_DIRS "stb_image.h" REQUIRED)
find_package(EnTT CONFIG REQUIRED)
find_package(box2d CONFIG REQUIRED)
find_package(Jolt CONFIG REQUIRED)
find_package(fastgltf CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(magic_enum CONFIG REQUIRED)
find_package(unofficial-nethost CONFIG REQUIRED)
find_package(zstd CONFIG REQUIRED)
find_package(msdfgen CONFIG REQUIRED)
find_path(MINIAUDIO_INCLUDE_DIRS "miniaudio.h" REQUIRED)

add_library(ByteForgeCore SHARED
        src/Core/Log.cpp
        src/Core/Platform.cpp
        src/Core/FileSystem.cpp
        src/Core/Version.cpp
        src/Core/SemanticVersion.cpp
        src/Core/RuntimePaths.cpp
        src/Core/DotNetLocator.cpp
        src/Scene/UUID.cpp
        src/Project/ProjectSettings.cpp
        src/Project/Project.cpp
        src/Project/ProjectTemplate.cpp
        src/Project/RecentProjects.cpp
)

if (WIN32)
    target_sources(ByteForgeCore PRIVATE
            src/Platform/Windows/WindowsPlatform.cpp
            src/Platform/Windows/WindowsFileLock.cpp)
    target_link_libraries(ByteForgeCore PRIVATE shell32 ole32)
elseif (APPLE)
    target_sources(ByteForgeCore PRIVATE
            src/Platform/MacOS/MacOSPlatform.cpp
            src/Platform/Posix/PosixProcess.cpp
            src/Platform/Posix/PosixFileLock.cpp)
elseif (UNIX)
    target_sources(ByteForgeCore PRIVATE
            src/Platform/Linux/LinuxPlatform.cpp
            src/Platform/Posix/PosixProcess.cpp
            src/Platform/Posix/PosixFileLock.cpp)
else()
    message(FATAL_ERROR "ByteForge: unsupported platform")
endif()

target_compile_definitions(ByteForgeCore
    PRIVATE
        BYTEFORGE_BUILD_CORE
        BYTEFORGE_VERSION="${BYTEFORGE_VERSION_STRING}"
    PUBLIC
        $<$<CONFIG:Debug>:BYTEFORGE_DEBUG>
)

target_include_directories(ByteForgeCore
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(ByteForgeCore
    PUBLIC
        spdlog::spdlog
        nlohmann_json::nlohmann_json
    PRIVATE
        ByteForgeWarnings
        ${CMAKE_DL_LIBS}
)

set_target_properties(ByteForgeCore PROPERTIES
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON
)

if (UNIX AND NOT APPLE)
    set_target_properties(ByteForgeCore PROPERTIES INSTALL_RPATH "$ORIGIN")
endif()

target_precompile_headers(ByteForgeCore PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include/Engine/Core/CorePCH.h)

enable_language(C)
add_library(mikktspace STATIC vendor/mikktspace/mikktspace.c)
target_include_directories(mikktspace PUBLIC vendor/mikktspace)
set_target_properties(mikktspace PROPERTIES POSITION_INDEPENDENT_CODE ON)

add_library(Engine SHARED
        src/Core/Application.cpp
        src/Core/Window.cpp
        src/Core/GameWindow.cpp
        src/Core/LayerStack.cpp
        src/Core/JobSystem.cpp
        src/Core/Random.cpp
        src/Math/AABB.cpp
        src/Math/Frustum.cpp
        src/Math/ColorGradient.cpp
        src/Math/FloatCurve.cpp
        src/Input/Input.cpp
        src/Input/InputControl.cpp
        src/Input/InputControlSource.cpp
        src/Input/InputActionSystem.cpp
        src/Input/DualSenseTriggerEffect.cpp
        src/Scene/Scene.cpp
        src/Scene/SceneSerializer.cpp
        src/Scene/SceneRenderer.cpp
        src/Scene/ScenePhysics.cpp
        src/Scene/SceneRuntime.cpp
        src/Scene/Physics2DWorld.cpp
        src/Scene/Physics3DWorld.cpp
        src/Scene/TilemapEditing.cpp
        src/Scene/TilemapCollision.cpp
        src/Scene/ComponentRegistry.cpp
        src/Scene/SceneParticles.cpp
        src/Scene/PhysicsInterpolation.cpp
        src/Scene/Components/TransformComponent.cpp
        src/Scene/Components/SpriteRendererComponent.cpp
        src/Scene/Components/CameraComponent.cpp
        src/Scene/Components/Rigidbody2DComponent.cpp
        src/Scene/Components/BoxCollider2DComponent.cpp
        src/Scene/Components/CircleCollider2DComponent.cpp
        src/Scene/Components/AudioSourceComponent.cpp
        src/Scene/Components/AudioListenerComponent.cpp
        src/Scene/Components/AnimatorComponent.cpp
        src/Scene/Components/ScriptComponent.cpp
        src/Scene/Components/ComponentOrderComponent.cpp
        src/Scene/Components/PrefabInstanceComponent.cpp
        src/Scene/Components/RectTransformComponent.cpp
        src/Scene/Components/CanvasComponent.cpp
        src/Scene/Components/ImageComponent.cpp
        src/Scene/Components/ButtonComponent.cpp
        src/Scene/Components/TextComponent.cpp
        src/Scene/Components/Light2DComponent.cpp
        src/Scene/Components/Light3DComponent.cpp
        src/Scene/Components/TilemapComponent.cpp
        src/Scene/Components/TilemapCollider2DComponent.cpp
        src/Scene/Components/MeshRendererComponent.cpp
        src/Scene/Components/Rigidbody3DComponent.cpp
        src/Scene/Components/BoxCollider3DComponent.cpp
        src/Scene/Components/SphereCollider3DComponent.cpp
        src/Scene/Components/CapsuleCollider3DComponent.cpp
        src/Scene/Components/ConvexHullCollider3DComponent.cpp
        src/Scene/Components/MeshCollider3DComponent.cpp
        src/Scene/Components/CharacterController3DComponent.cpp
        src/Scene/Components/ParticleEmitterComponent.cpp
        src/Physics/JoltRuntime.cpp
        src/UI/GameUI.cpp
        src/Assets/AssetManager.cpp
        src/Assets/AssetType.cpp
        src/Assets/AssetRegistry.cpp
        src/Assets/AssetSettings.cpp
        src/Assets/Prefab.cpp
        src/Assets/Pak.cpp
        src/Assets/AnimationClip.cpp
        src/Assets/AnimatorController.cpp
        src/Assets/InputActions.cpp
        src/Assets/MaterialAsset.cpp
        src/Assets/SpriteReference.cpp
        src/Assets/Tileset.cpp
        src/Assets/Model.cpp
        src/Assets/ShaderAsset.cpp
        src/Assets/DirectoryWatcher.cpp
        src/Assets/AssetHotReload.cpp
        src/Assets/PhysicsMaterial.cpp
        src/Assets/AsyncAssetTraits.cpp
        src/Assets/ModelStore.cpp
        src/Assets/ModelExtraction.cpp
        src/Assets/ParticleSystem.cpp
        src/Assets/RenderPipeline.cpp
        src/Assets/SubAssets.cpp
        src/Assets/MetaFile.cpp
        src/Audio/AudioEngine.cpp
        src/Audio/AudioSystem.cpp
        src/Audio/AudioSpatial.cpp
        src/Audio/AudioWaveform.cpp
        src/Audio/MiniAudioImpl.cpp
        src/Animation/AnimationSystem.cpp
        src/Renderer/Buffer.cpp
        src/Renderer/UniformBuffer.cpp
        src/Renderer/Shader.cpp
        src/Renderer/Renderer.cpp
        src/Renderer/UIRenderer.cpp
        src/Renderer/Camera.cpp
        src/Renderer/Pipeline.cpp
        src/Renderer/Material.cpp
        src/Renderer/MaterialShaderCache.cpp
        src/Renderer/RenderTarget.cpp
        src/Renderer/Texture2D.cpp
        src/Renderer/SubTexture2D.cpp
        src/Renderer/TextureCube.cpp
        src/Renderer/TextureArray.cpp
        src/Renderer/Renderer2D.cpp
        src/Renderer/OrthographicCamera.cpp
        src/Renderer/ImageDecoder.cpp
        src/Renderer/ImageEncoder.cpp
        src/Renderer/RenderBackend.cpp
        src/Renderer/LineRenderer.cpp
        src/Renderer/PerspectiveCamera.cpp
        src/Renderer/Mesh.cpp
        src/Renderer/MeshPrimitives.cpp
        src/Renderer/MeshTangents.cpp
        src/Renderer/MeshRenderer.cpp
        src/Renderer/ShaderLibrary.cpp
        src/Renderer/ShaderCache.cpp
        src/Renderer/Light2D.cpp
        src/Renderer/Light3D.cpp
        src/Renderer/OutlineRenderer.cpp
        src/Renderer/TonemapRenderer.cpp
        src/Renderer/Environment.cpp
        src/Renderer/ShadowCascades.cpp
        src/Renderer/ShadowAtlas.cpp
        src/Renderer/TemporalJitter.cpp
        src/Renderer/TexturePreviewRenderer.cpp
        src/Renderer/ThumbnailRenderer.cpp
        src/Renderer/ComputeKernel.cpp
        src/Renderer/StorageBuffer.cpp
        src/Renderer/StorageTexture.cpp
        src/Renderer/ParticleSimulation.cpp
        src/Renderer/ParticleRenderer.cpp
        src/Renderer/Mesh/SceneColorPyramid.cpp
        src/Renderer/Mesh/EnvironmentLighting.cpp
        src/Renderer/Mesh/MeshMaterialQueries.cpp
        src/Renderer/Mesh/ShadowPass.cpp
        src/Renderer/Mesh/DepthPrepass.cpp
        src/Renderer/Mesh/AmbientOcclusionPass.cpp
        src/Text/FontAtlas.cpp
        src/Text/FontAtlasFile.cpp
        src/Text/Font.cpp
        src/Text/TextLayout.cpp
        src/Text/TextLayoutCache.cpp
        src/Text/RichText.cpp
        src/ImGui/ImGuiLayer.cpp
        src/ImGui/ImGuiRenderer.cpp
        src/ImGui/ImGuiWidgets.cpp
        src/Scripting/ScriptEngine.cpp
        src/Scripting/ScriptRuntime.cpp
        src/Scripting/NativeScripts.cpp
        src/Scripting/NativeScriptBackend.cpp
        src/Scripting/ScriptValueJson.cpp
        src/Scripting/ComponentReference.cpp
        src/Scripting/ScriptEvent.cpp
        src/Scripting/API/ScriptAPI.cpp
        src/Scripting/API/CoreAPI.cpp
        src/Scripting/API/InputAPI.cpp
        src/Scripting/API/MathAPI.cpp
        src/Scripting/API/LogicAPI.cpp
        src/Scripting/API/TimeAPI.cpp
        src/Scripting/API/RandomAPI.cpp
        src/Scripting/API/StringAPI.cpp
        src/Scripting/API/TilemapAPI.cpp
        src/Scripting/API/PhysicsAPI.cpp
        src/Scripting/API/AudioAPI.cpp
        src/Scripting/API/ParticleAPI.cpp
        src/Scripting/API/WindowAPI.cpp
        src/Scripting/API/UIAPI.cpp
        src/Scripting/API/CameraAPI.cpp
        src/Scripting/API/LightAPI.cpp
        src/Scripting/API/MeshAPI.cpp
        src/Scripting/API/ColliderAPI.cpp
        src/Scripting/CSharp/DotNetHost.cpp
        src/Scripting/CSharp/CSharpScriptBackend.cpp
        src/Scripting/CSharp/ScriptGlue.cpp
        src/Scripting/CSharp/ManagedValue.cpp
        src/Scripting/Visual/GraphSchema.cpp
        src/Scripting/Visual/ScriptGraph.cpp
        src/Scripting/Visual/ScriptGraphSerializer.cpp
        src/Scripting/Visual/GraphCompiler.cpp
        src/Scripting/Visual/GraphScriptInstance.cpp
        src/Scripting/Visual/GraphScriptBackend.cpp
        src/Scripting/Visual/GraphDebugger.cpp
        src/Scripting/Visual/GraphClipboard.cpp
        src/Scripting/Visual/GraphEvaluator.cpp
        src/Platform/GraphicsContextFactory.cpp
        src/Platform/Vulkan/VulkanContext.cpp
        src/Platform/Vulkan/VulkanInstance.cpp
        src/Platform/Vulkan/VulkanDevice.cpp
        src/Platform/Vulkan/VulkanAllocator.cpp
        src/Platform/Vulkan/VulkanBuffer.cpp
        src/Platform/Vulkan/VulkanVertexBuffer.cpp
        src/Platform/Vulkan/VulkanIndexBuffer.cpp
        src/Platform/Vulkan/VulkanUniformBuffer.cpp
        src/Platform/Vulkan/VulkanSwapchain.cpp
        src/Platform/Vulkan/VulkanHelpers.cpp
        src/Platform/Vulkan/VulkanShaderCompiler.cpp
        src/Platform/Vulkan/VulkanShader.cpp
        src/Platform/Vulkan/VulkanShaderProgram.cpp
        src/Platform/Vulkan/VulkanShaderReflection.cpp
        src/Platform/Vulkan/VulkanComputeShader.cpp
        src/Platform/Vulkan/VulkanPipeline.cpp
        src/Platform/Vulkan/VulkanCommandPool.cpp
        src/Platform/Vulkan/VulkanSyncObjects.cpp
        src/Platform/Vulkan/VulkanRenderer.cpp
        src/Platform/Vulkan/VulkanDescriptorSetLayout.cpp
        src/Platform/Vulkan/VulkanDescriptorPool.cpp
        src/Platform/Vulkan/VulkanImGuiRenderer.cpp
        src/Platform/Vulkan/VulkanFrameData.cpp
        src/Platform/Vulkan/VulkanDescriptorAllocator.cpp
        src/Platform/Vulkan/VulkanMaterial.cpp
        src/Platform/Vulkan/VulkanDeletionQueue.cpp
        src/Platform/Vulkan/VulkanUploader.cpp
        src/Platform/Vulkan/VulkanPerFrameBuffer.cpp
        src/Platform/Vulkan/VulkanImage.cpp
        src/Platform/Vulkan/VulkanRenderTarget.cpp
        src/Platform/Vulkan/VulkanTexture2D.cpp
        src/Platform/Vulkan/VulkanTextureCube.cpp
        src/Platform/Vulkan/VulkanTextureArray.cpp
        src/Platform/Vulkan/VulkanSamplerCache.cpp
        src/Platform/Vulkan/VulkanBackend.cpp
        src/Platform/Vulkan/VulkanStorageBuffer.cpp
        src/Platform/Vulkan/VulkanStorageTexture.cpp
        src/Platform/SDL/SdlGamepads.cpp
        src/Platform/SDL/SdlSubsystem.cpp
)

target_compile_definitions(Engine PRIVATE
        BYTEFORGE_BUILD_DLL
)

target_compile_definitions(Engine PUBLIC
        GLM_FORCE_DEPTH_ZERO_TO_ONE
)

target_include_directories(Engine
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(Engine PUBLIC
        ByteForgeCore
        glm::glm
        imgui::imgui
        EnTT::EnTT
        magic_enum::magic_enum
)

target_include_directories(Engine SYSTEM PRIVATE ${STB_INCLUDE_DIRS} ${MINIAUDIO_INCLUDE_DIRS})

target_link_libraries(Engine PRIVATE
        ByteForgeWarnings
        Vulkan::Vulkan
        GPUOpen::VulkanMemoryAllocator
        unofficial::spirv-reflect
        box2d::box2d
        Jolt::Jolt
        fastgltf::fastgltf
        mikktspace
        SDL3::SDL3
        msdfgen::msdfgen-core
        msdfgen::msdfgen-ext
        unofficial::nethost::nethost
        $<IF:$<TARGET_EXISTS:zstd::libzstd_shared>,zstd::libzstd_shared,zstd::libzstd_static>
        ${CMAKE_DL_LIBS}
)

target_include_directories(Engine SYSTEM PRIVATE
        $<TARGET_PROPERTY:Microsoft::DirectXShaderCompiler,INTERFACE_INCLUDE_DIRECTORIES>
)

if (UNIX AND NOT APPLE)
    add_custom_command(TARGET Engine POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E rm -f
            "$<TARGET_FILE_DIR:Microsoft::DirectXShaderCompiler>/libdxildll.so"
        COMMAND ${CMAKE_COMMAND} -E create_symlink
            "libdxil.so"
            "$<TARGET_FILE_DIR:Microsoft::DirectXShaderCompiler>/libdxildll.so"
        COMMENT "Working around broken libdxildll.so SONAME in directx-dxc"
    )
endif()

add_custom_command(TARGET Engine POST_BUILD
    COMMAND ${CMAKE_COMMAND}
        -DSOURCE_DIR=$<TARGET_FILE_DIR:Microsoft::DirectXShaderCompiler>
        -DDESTINATION=$<TARGET_FILE_DIR:Engine>
        -P ${CMAKE_SOURCE_DIR}/cmake/CopyRuntimeLibraries.cmake
    COMMENT "Copying the shader compiler next to the engine library"
    VERBATIM
)

if (UNIX AND NOT APPLE)
    set_target_properties(Engine PROPERTIES INSTALL_RPATH "$ORIGIN")
endif()

set_target_properties(Engine PROPERTIES
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON
)

set(BYTEFORGE_PCH_HEADER ${CMAKE_CURRENT_SOURCE_DIR}/include/Engine/Core/PCH.h
        CACHE INTERNAL "Precompiled header of ByteForge")
target_precompile_headers(Engine PRIVATE ${BYTEFORGE_PCH_HEADER})

set(BYTEFORGE_ENGINE_SHADER_DIR ${CMAKE_CURRENT_SOURCE_DIR}/resources/shaders
        CACHE INTERNAL "The engine's built-in shaders")

function(byteforge_add_engine_shaders target destination)
    byteforge_copy_directory(${target}
            ${BYTEFORGE_ENGINE_SHADER_DIR}
            ${destination}/shaders
    )
endfunction()

set(BYTEFORGE_ENGINE_FONT_DIR ${CMAKE_CURRENT_SOURCE_DIR}/resources/fonts
        CACHE INTERNAL "The engine's built-in fonts")

function(byteforge_add_engine_fonts target destination)
    byteforge_copy_directory(${target}
            ${BYTEFORGE_ENGINE_FONT_DIR}
            ${destination}/fonts
    )

    set(stamp "${CMAKE_CURRENT_BINARY_DIR}/${target}_baked_fonts.stamp")

    add_custom_command(
        OUTPUT "${stamp}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${BYTEFORGE_BAKED_FONT_DIR}/inter_regular.bfatlas" "${destination}/fonts/"
        COMMAND ${CMAKE_COMMAND} -E touch "${stamp}"
        DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/${target}_fonts.stamp" ${BYTEFORGE_BAKED_FONT_INPUTS}
        COMMENT "Copying the prebuilt font atlas for ${target}"
        VERBATIM
    )

    add_custom_target(${target}_baked_fonts DEPENDS "${stamp}")
    add_dependencies(${target}_baked_fonts ${target}_fonts BakeEngineFonts)
    add_dependencies(${target} ${target}_baked_fonts)
endfunction()

set(BYTEFORGE_ENGINE_INPUT_DIR ${CMAKE_CURRENT_SOURCE_DIR}/resources/input
        CACHE INTERNAL "The engine's gamepad mappings")

function(byteforge_add_engine_input target destination)
    byteforge_copy_directory(${target}
            ${BYTEFORGE_ENGINE_INPUT_DIR}
            ${destination}/input
    )
endfunction()
