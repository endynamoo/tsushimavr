cmake_minimum_required(VERSION 3.25)

project(tsushimavr LANGUAGES C CXX)

if(NOT MSVC)
    message(FATAL_ERROR "TsushimaVR targets MSVC on Windows.")
endif()

# safetyhook uses std::expected (C++23).
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)

add_library(tsushimavr SHARED
    src/loader/AsiMain.cpp
    src/common/Log.cpp
    src/common/Ini.cpp
    src/core/GameBuild.cpp
    src/game/AudioProbe.cpp
    src/game/CameraProbe.cpp
    src/game/EnemyScan.cpp
    src/game/HandMount.cpp
    src/game/ProxyBody.cpp
    src/game/ProxyInput.cpp
    src/game/ProxyPose.cpp
    src/game/ProxyRenderer.cpp
    src/game/MeleePhysics.cpp
    src/game/BowPhysics.cpp
    src/game/MeshRenderer.cpp
    src/xr/HeadTracking.cpp
    src/xr/ViGEmGamepad.cpp
    src/platform/Probe.cpp
    src/render/FrameCapture.cpp
    src/render/PoseTrace.cpp
    src/platform/MemoryScan.cpp
    src/platform/PageGuard.cpp
    src/platform/FocusGuard.cpp
    src/platform/PatternScan.cpp
    externals/safetyhook/safetyhook.cpp
    externals/safetyhook/Zydis.c
)

target_include_directories(tsushimavr PRIVATE
    src
    externals/safetyhook
    externals/ViGEmClient/include
)

target_compile_definitions(tsushimavr PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _CRT_SECURE_NO_WARNINGS
    UNICODE
    _UNICODE
)

target_compile_options(tsushimavr PRIVATE
    /permissive-
    /utf-8
    /W3
    /MP
)

target_link_libraries(tsushimavr PRIVATE
    bcrypt
    d3d12
    d3dcompiler
    dxgi
    setupapi
)

add_subdirectory(externals/ViGEmClient)
target_link_libraries(tsushimavr PRIVATE ViGEmClient)

# OpenXR loader (Apache-2.0) for head tracking.
include(FetchContent)
set(BUILD_API_LAYERS OFF CACHE BOOL "" FORCE)
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(BUILD_SAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_ALL_EXTENSIONS OFF CACHE BOOL "" FORCE)
set(BUILD_LOADER ON CACHE BOOL "" FORCE)
FetchContent_Declare(
    openxr
    GIT_REPOSITORY https://github.com/KhronosGroup/OpenXR-SDK.git
    GIT_TAG release-1.0.34
)
FetchContent_MakeAvailable(openxr)
target_include_directories(tsushimavr PRIVATE ${openxr_SOURCE_DIR}/include)
target_link_libraries(tsushimavr PRIVATE openxr_loader)

set_target_properties(tsushimavr PROPERTIES
    PREFIX ""
    SUFFIX ".asi"
    OUTPUT_NAME "tsushimavr"
)

set(OUTPUT_DIR "${CMAKE_BINARY_DIR}/bin")
set_target_properties(tsushimavr PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

add_custom_command(TARGET tsushimavr POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/res/tsushimavr.ini"
        "${OUTPUT_DIR}/tsushimavr.ini"
    COMMENT "Copying default tsushimavr.ini"
)

# Standalone, deterministic self-test for the CPU pose/skinning/IK core. It
# links the production ProxyPose + ProxyBody code (no D3D12, no OpenXR) and
# validates the real LOD2310 asset when it is present. Run:
#   build\bin\proxy_pose_selftest.exe [path\to\proxy_body.bin]
add_executable(proxy_pose_selftest
    tests/proxy_pose_selftest.cpp
    src/game/ProxyPose.cpp
    src/game/ProxyBody.cpp
    src/common/Log.cpp
)
target_include_directories(proxy_pose_selftest PRIVATE src)
target_compile_definitions(proxy_pose_selftest PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _CRT_SECURE_NO_WARNINGS
    UNICODE
    _UNICODE
    TSUSHIMAVR_DEFAULT_PROXY_ASSET="${CMAKE_SOURCE_DIR}/tools/ik_prototype/out/proxy_body_lod2310.bin"
)
target_compile_options(proxy_pose_selftest PRIVATE
    /permissive-
    /utf-8
    /W3
)
set_target_properties(proxy_pose_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline self-test for the input/anchor layer: the production ProxyInput.cpp
# with stubbed XR and camera sources. Run:
#   build\bin\proxy_input_selftest.exe
add_executable(proxy_input_selftest
    tests/proxy_input_selftest.cpp
    src/game/ProxyInput.cpp
    src/game/ProxyBody.cpp
    src/game/ProxyPose.cpp
)
target_include_directories(proxy_input_selftest PRIVATE src externals/safetyhook)
target_compile_definitions(proxy_input_selftest PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _CRT_SECURE_NO_WARNINGS
    UNICODE
    _UNICODE
)
target_compile_options(proxy_input_selftest PRIVATE
    /permissive-
    /utf-8
    /W3
)
set_target_properties(proxy_input_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the VR camera math (header only, no game or headset). Run:
#   build\bin\camera_math_selftest.exe
add_executable(camera_math_selftest tests/camera_math_selftest.cpp)
target_include_directories(camera_math_selftest PRIVATE src)
target_compile_options(camera_math_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(camera_math_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the native arm solver (header only). Run:
#   build\bin\native_arms_selftest.exe
add_executable(native_arms_selftest tests/native_arms_selftest.cpp)
target_include_directories(native_arms_selftest PRIVATE src)
target_compile_options(native_arms_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(native_arms_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the upper-body follow (header only). Run:
#   build\bin\native_spine_selftest.exe
add_executable(native_spine_selftest tests/native_spine_selftest.cpp)
target_include_directories(native_spine_selftest PRIVATE src)
target_compile_options(native_spine_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(native_spine_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)
