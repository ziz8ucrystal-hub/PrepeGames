cmake_minimum_required(VERSION 3.22.1)
project(highway_vulkan LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Locate glslc from Android NDK shader-tools
if(CMAKE_HOST_WIN32)
    set(HOST_TAG "windows-x86_64")
    set(GLSLC_EXT ".exe")
elseif(CMAKE_HOST_APPLE)
    set(HOST_TAG "darwin-x86_64")
    set(GLSLC_EXT "")
else()
    set(HOST_TAG "linux-x86_64")
    set(GLSLC_EXT "")
endif()

find_program(GLSLC_EXECUTABLE
    NAMES glslc${GLSLC_EXT}
    HINTS "${ANDROID_NDK}/shader-tools/${HOST_TAG}"
    REQUIRED
)

set(SHADER_SRC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../shaders")
set(SHADER_OUT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../assets/shaders")
file(MAKE_DIRECTORY "${SHADER_OUT_DIR}")

file(GLOB SHADER_SOURCES CONFIGURE_DEPENDS
    "${SHADER_SRC_DIR}/*.vert"
    "${SHADER_SRC_DIR}/*.frag"
    "${SHADER_SRC_DIR}/*.comp"
)

set(SPIRV_OUTPUTS "")
foreach(SHADER_PATH ${SHADER_SOURCES})
    get_filename_component(SHADER_NAME "${SHADER_PATH}" NAME)
    set(SPV_PATH "${SHADER_OUT_DIR}/${SHADER_NAME}.spv")
    add_custom_command(
        OUTPUT "${SPV_PATH}"
        COMMAND "${GLSLC_EXECUTABLE}" -O -I "${SHADER_SRC_DIR}" "${SHADER_PATH}" -o "${SPV_PATH}"
        DEPENDS "${SHADER_PATH}" "${SHADER_SRC_DIR}/pbr_common.glsl"
        COMMENT "Compiling GLSL to SPIR-V: ${SHADER_NAME}"
    )
    list(APPEND SPIRV_OUTPUTS "${SPV_PATH}")
endforeach()

add_custom_target(compile_shaders DEPENDS ${SPIRV_OUTPUTS})

add_library(highway_vulkan SHARED
    math_utils.h
    mesh_gen.h
    mesh_gen.cpp
    vulkan_context.h
    vulkan_context.cpp
    world_manager.h
    world_manager.cpp
    physics_engine.h
    physics_engine.cpp
    animation_system.h
    animation_system.cpp
    gltf_loader.h
    gltf_loader.cpp
    ecs.h
    procedural_city.h
    procedural_city.cpp
    audio_engine.h
    audio_engine.cpp
    lighting_system.h
    vulkan_renderer.h
    vulkan_renderer.cpp
    jni_bridge.cpp
)

add_dependencies(highway_vulkan compile_shaders)

target_compile_definitions(highway_vulkan PRIVATE VK_USE_PLATFORM_ANDROID_KHR)

find_library(log-lib log)
find_library(android-lib android)
find_library(vulkan-lib vulkan)
find_library(opensles-lib OpenSLES)

target_link_libraries(highway_vulkan
    ${vulkan-lib}
    ${android-lib}
    ${log-lib}
    ${opensles-lib}
)
