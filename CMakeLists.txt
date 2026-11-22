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
    src/game/CameraProbe.cpp
    src/game/ProxyBody.cpp
    src/game/MeleePhysics.cpp
    src/game/BowPhysics.cpp
    src/game/MeshRenderer.cpp
    src/xr/HeadTracking.cpp
    src/xr/ViGEmGamepad.cpp
    src/platform/Probe.cpp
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

