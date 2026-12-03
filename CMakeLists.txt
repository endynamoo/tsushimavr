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
    src/game/GroundRay.cpp
    src/game/RealHit.cpp
    src/game/EnemyDodge.cpp
    src/game/FakeAttack.cpp
    src/game/StandoffProbe.cpp
    src/game/MoreAttackers.cpp
    src/game/WaveTrace.cpp
    src/game/MoreEnemies.cpp
    src/game/RoomMove.cpp
    src/game/BlockHit.cpp
    src/game/ArrowDeflect.cpp
    src/game/HitLog.cpp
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
    src/xr/HudLayer.cpp
    src/xr/ViGEmGamepad.cpp
    src/platform/Probe.cpp
    src/platform/CrashGuard.cpp
    src/platform/DrawTrace.cpp
    src/render/FrameCapture.cpp
    src/render/Highlight.cpp
    src/render/Sparks.cpp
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

# NOMINMAX is empty, not 1, to match the #define in safetyhook.cpp (C4005).
target_compile_definitions(tsushimavr PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX=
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

# ViGEm/Client.h is not UTF-8, but its non-ASCII bytes are all in comments. Only
# this file includes it, so the warning stays on everywhere else.
set_source_files_properties(src/xr/ViGEmGamepad.cpp PROPERTIES COMPILE_OPTIONS "/wd4828")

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
# OpenXR looks for Python with a module CMake has removed (CMP0148). Python is only
# needed to regenerate files that this release already includes, so skip the search.
set(CMAKE_DISABLE_FIND_PACKAGE_PythonInterp TRUE)
FetchContent_MakeAvailable(openxr)
unset(CMAKE_DISABLE_FIND_PACKAGE_PythonInterp)
target_include_directories(tsushimavr PRIVATE ${openxr_SOURCE_DIR}/include)
target_link_libraries(tsushimavr PRIVATE openxr_loader)

# The static C runtime in the ASI and the libraries it links: the mod must load on a PC
# without the Visual C++ 2015-2022 runtime (it would fail to load, with no message). No
# CRT object (FILE*, heap memory, std::string) crosses its boundary: its exports are plain.
set_property(TARGET tsushimavr ViGEmClient openxr_loader PROPERTY
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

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

# Offline checks for the HUD in VR (src/xr/HudLayout.h, header only). Run:
#   build\bin\hud_layout_selftest.exe
add_executable(hud_layout_selftest tests/hud_layout_selftest.cpp)
target_include_directories(hud_layout_selftest PRIVATE src)
target_compile_options(hud_layout_selftest PRIVATE /permissive- /utf-8 /W3)
target_compile_definitions(hud_layout_selftest PRIVATE _CRT_SECURE_NO_WARNINGS)
set_target_properties(hud_layout_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the view in the game's own moves (header only). Run:
#   build\bin\move_view_selftest.exe
add_executable(move_view_selftest tests/move_view_selftest.cpp)
target_include_directories(move_view_selftest PRIVATE src)
target_compile_options(move_view_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(move_view_selftest PROPERTIES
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

# Offline checks for the crouching (header only). Run:
#   build\bin\native_legs_selftest.exe
add_executable(native_legs_selftest tests/native_legs_selftest.cpp)
target_include_directories(native_legs_selftest PRIVATE src)
target_compile_options(native_legs_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(native_legs_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for drawing Jin in one place for both eyes (header only). Run:
#   build\bin\native_hold_selftest.exe
add_executable(native_hold_selftest tests/native_hold_selftest.cpp)
target_include_directories(native_hold_selftest PRIVATE src)
target_compile_options(native_hold_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(native_hold_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the climbing signal (header only). Run:
#   build\bin\native_climb_selftest.exe
add_executable(native_climb_selftest tests/native_climb_selftest.cpp)
target_include_directories(native_climb_selftest PRIVATE src)
target_compile_options(native_climb_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(native_climb_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for keeping Jin upright (header only). Run:
#   build\bin\native_posture_selftest.exe
add_executable(native_posture_selftest tests/native_posture_selftest.cpp)
target_include_directories(native_posture_selftest PRIVATE src)
target_compile_options(native_posture_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(native_posture_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the D3D12 draw trace's records and summary (header only). Run:
#   build\bin\draw_trace_selftest.exe
add_executable(draw_trace_selftest tests/draw_trace_selftest.cpp)
target_include_directories(draw_trace_selftest PRIVATE src)
target_compile_options(draw_trace_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(draw_trace_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the sword around the horse (header only). Run:
#   build\bin\horse_sword_selftest.exe
add_executable(horse_sword_selftest tests/horse_sword_selftest.cpp)
target_include_directories(horse_sword_selftest PRIVATE src)
target_compile_options(horse_sword_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(horse_sword_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the standoff probe's pure part (header only). Run:
#   build\bin\standoff_probe_selftest.exe
add_executable(standoff_probe_selftest tests/standoff_probe_selftest.cpp)
target_include_directories(standoff_probe_selftest PRIVATE src)
target_compile_options(standoff_probe_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(standoff_probe_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for hiding what comes close to the eye in the saddle (header only). Run:
#   build\bin\near_cull_selftest.exe
add_executable(near_cull_selftest tests/near_cull_selftest.cpp)
target_include_directories(near_cull_selftest PRIVATE src)
target_compile_options(near_cull_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(near_cull_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for drawing the horse backing up (header only). Run:
#   build\bin\native_horse_selftest.exe
add_executable(native_horse_selftest tests/native_horse_selftest.cpp)
target_include_directories(native_horse_selftest PRIVATE src)
target_compile_options(native_horse_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(native_horse_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for animals and the real sword (header only). Run:
#   build\bin\animal_selftest.exe
add_executable(animal_selftest tests/animal_selftest.cpp)
target_include_directories(animal_selftest PRIVATE src)
target_compile_options(animal_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(animal_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for what Jin holds (header only). Run:
#   build\bin\native_sword_selftest.exe
add_executable(native_sword_selftest tests/native_sword_selftest.cpp)
target_include_directories(native_sword_selftest PRIVATE src)
target_compile_options(native_sword_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(native_sword_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for drawing the sword by hand (header only). Run:
#   build\bin\native_draw_selftest.exe
add_executable(native_draw_selftest tests/native_draw_selftest.cpp)
target_include_directories(native_draw_selftest PRIVATE src)
target_compile_options(native_draw_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(native_draw_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for a dropped katana or scabbard (header only). Run:
#   build\bin\native_drop_selftest.exe
add_executable(native_drop_selftest tests/native_drop_selftest.cpp)
target_include_directories(native_drop_selftest PRIVATE src)
target_compile_options(native_drop_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(native_drop_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for room scale. Run:
#   build\bin\room_follow_selftest.exe
add_executable(room_follow_selftest tests/room_follow_selftest.cpp)
target_include_directories(room_follow_selftest PRIVATE src)
target_compile_options(room_follow_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(room_follow_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the room scale steps. Run:
#   build\bin\native_step_selftest.exe
add_executable(native_step_selftest tests/native_step_selftest.cpp)
target_include_directories(native_step_selftest PRIVATE src)
target_compile_options(native_step_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(native_step_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for hands that stop at solid things. Run:
#   build\bin\hand_touch_selftest.exe
add_executable(hand_touch_selftest tests/hand_touch_selftest.cpp)
target_include_directories(hand_touch_selftest PRIVATE src)
target_compile_options(hand_touch_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(hand_touch_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the drawn katana that stops at solid things. Run:
#   build\bin\blade_touch_selftest.exe
add_executable(blade_touch_selftest tests/blade_touch_selftest.cpp)
target_include_directories(blade_touch_selftest PRIVATE src)
target_compile_options(blade_touch_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(blade_touch_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the sparks where the blade meets solid things (sparks.txt). Run:
#   build\bin\contact_sparks_selftest.exe
add_executable(contact_sparks_selftest tests/contact_sparks_selftest.cpp)
target_include_directories(contact_sparks_selftest PRIVATE src)
target_compile_options(contact_sparks_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(contact_sparks_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for fingers that bend round things. Run:
#   build\bin\finger_pose_selftest.exe
add_executable(finger_pose_selftest tests/finger_pose_selftest.cpp)
target_include_directories(finger_pose_selftest PRIVATE src)
target_compile_options(finger_pose_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(finger_pose_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the right hand on the hilt. Run:
#   build\bin\hilt_anchor_selftest.exe
add_executable(hilt_anchor_selftest tests/hilt_anchor_selftest.cpp)
target_include_directories(hilt_anchor_selftest PRIVATE src)
target_compile_options(hilt_anchor_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(hilt_anchor_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for hands that stop at Jin's own body. Run:
#   build\bin\self_touch_selftest.exe
add_executable(self_touch_selftest tests/self_touch_selftest.cpp)
target_include_directories(self_touch_selftest PRIVATE src)
target_compile_options(self_touch_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(self_touch_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for swings of the drawn blade. Run:
#   build\bin\swing_selftest.exe
add_executable(swing_selftest tests/swing_selftest.cpp)
target_include_directories(swing_selftest PRIVATE src)
target_compile_options(swing_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(swing_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for which way a swing goes, seen from Jin. Run:
#   build\bin\swing_aim_selftest.exe
add_executable(swing_aim_selftest tests/swing_aim_selftest.cpp)
target_include_directories(swing_aim_selftest PRIVATE src)
target_compile_options(swing_aim_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(swing_aim_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the sparks of a block, drawn on the software device. Run:
#   build\bin\sparks_selftest.exe
add_executable(sparks_selftest tests/sparks_selftest.cpp src/render/Sparks.cpp)
target_include_directories(sparks_selftest PRIVATE src)
target_compile_definitions(sparks_selftest PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX=)
target_compile_options(sparks_selftest PRIVATE /permissive- /utf-8 /W3)
target_link_libraries(sparks_selftest PRIVATE d3d12 d3dcompiler dxgi)
set_target_properties(sparks_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for physical blocks. Run:
#   build\bin\block_selftest.exe
add_executable(block_selftest tests/block_selftest.cpp)
target_include_directories(block_selftest PRIVATE src)
target_compile_options(block_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(block_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for deflecting arrows with the blade (src/game/ArrowPath.h). Run:
#   build\bin\arrow_selftest.exe
add_executable(arrow_selftest tests/arrow_selftest.cpp)
target_include_directories(arrow_selftest PRIVATE src)
target_compile_options(arrow_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(arrow_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the recoil of the blade and the hand on a block or a parry. Run:
#   buildinecoil_selftest.exe
add_executable(recoil_selftest tests/recoil_selftest.cpp)
target_include_directories(recoil_selftest PRIVATE src)
target_compile_options(recoil_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(recoil_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for infinite_arrows.txt: which arrow counts are kept. Run:
#   build\bin\infinite_arrows_selftest.exe
add_executable(infinite_arrows_selftest tests/infinite_arrows_selftest.cpp)
target_include_directories(infinite_arrows_selftest PRIVATE src)
target_compile_options(infinite_arrows_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(infinite_arrows_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the scabbard's highlight, drawn on the software device. Run:
#   build\bin\highlight_selftest.exe
add_executable(highlight_selftest tests/highlight_selftest.cpp src/render/Highlight.cpp)
target_include_directories(highlight_selftest PRIVATE src)
target_compile_definitions(highlight_selftest PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX=)
target_compile_options(highlight_selftest PRIVATE /permissive- /utf-8 /W3)
target_link_libraries(highlight_selftest PRIVATE d3d12 d3dcompiler dxgi)
set_target_properties(highlight_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the weight of the blade (header only). Run:
#   build\bin\native_weight_selftest.exe
add_executable(native_weight_selftest tests/native_weight_selftest.cpp)
target_include_directories(native_weight_selftest PRIVATE src)
target_compile_options(native_weight_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(native_weight_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the sun shadow distance (header only). Run:
#   build\bin\shadow_distance_selftest.exe
add_executable(shadow_distance_selftest tests/shadow_distance_selftest.cpp)
target_include_directories(shadow_distance_selftest PRIVATE src)
target_compile_options(shadow_distance_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(shadow_distance_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for more attackers at once (header only). Run:
#   build\bin\more_attackers_selftest.exe
add_executable(more_attackers_selftest tests/more_attackers_selftest.cpp)
target_include_directories(more_attackers_selftest PRIVATE src)
target_compile_options(more_attackers_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(more_attackers_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for turning Jin's body (header only). Run:
#   build\bin\native_turn_selftest.exe
add_executable(native_turn_selftest tests/native_turn_selftest.cpp)
target_include_directories(native_turn_selftest PRIVATE src)
target_compile_options(native_turn_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(native_turn_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the stick click and D-pad (header only). Run:
#   build\bin\stick_shift_selftest.exe
add_executable(stick_shift_selftest tests/stick_shift_selftest.cpp)
target_include_directories(stick_shift_selftest PRIVATE src)
target_compile_options(stick_shift_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(stick_shift_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for VR archery: the draw, the aim and the stick that turns the camera
# (header only). Run:
#   build\bin\vr_bow_selftest.exe
add_executable(vr_bow_selftest tests/vr_bow_selftest.cpp)
target_include_directories(vr_bow_selftest PRIVATE src)
target_compile_options(vr_bow_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(vr_bow_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the bow with the grips: taking the bow and the arrows, the nock, the
# draw, the loose, the places on the body and the string (header only). Run:
#   build\bin\bow_grips_selftest.exe
add_executable(bow_grips_selftest tests/bow_grips_selftest.cpp)
target_include_directories(bow_grips_selftest PRIVATE src)
target_compile_options(bow_grips_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(bow_grips_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the horse call (a thumb on the rest at the mouth). Run:
#   buildin\horse_call_selftest.exe
add_executable(horse_call_selftest tests/horse_call_selftest.cpp)
target_include_directories(horse_call_selftest PRIVATE src)
target_compile_options(horse_call_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(horse_call_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the reins you grab to ride: taking them, who wins a grip, and the hands
# to the steer, the brake and the stick (header only). Run:
#   build\bin\reins_selftest.exe
add_executable(reins_selftest tests/reins_selftest.cpp)
target_include_directories(reins_selftest PRIVATE src)
target_compile_options(reins_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(reins_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the gadgets on Jin's body: the places, taking with the grips, what the
# sword and the bow keep, drinking at the mouth and throwing (header only). Run:
#   build\bin\torso_gadgets_selftest.exe
add_executable(torso_gadgets_selftest tests/torso_gadgets_selftest.cpp)
target_include_directories(torso_gadgets_selftest PRIVATE src)
target_compile_options(torso_gadgets_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(torso_gadgets_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# The launcher, TsushimaVR.exe: settings, the headset's runtime, VR or flat, the game's
# graphics settings, and Steam. It is installed next to the game with the uninstall
# script, which is copied here under its installed name.
add_executable(tsushimavr_launcher WIN32 src/launcher/Launcher.cpp)
target_include_directories(tsushimavr_launcher PRIVATE src)
target_compile_definitions(tsushimavr_launcher PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    UNICODE
    _UNICODE
)
target_compile_options(tsushimavr_launcher PRIVATE /permissive- /utf-8 /W3)
target_link_libraries(tsushimavr_launcher PRIVATE bcrypt comctl32 shell32 ole32 advapi32 version dxgi)
# The static runtime: the launcher has to start even when the Visual C++ runtime is
# missing, so that it can say so.
set_property(TARGET tsushimavr_launcher PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set_target_properties(tsushimavr_launcher PROPERTIES
    OUTPUT_NAME "TsushimaVR"
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)
add_custom_command(TARGET tsushimavr_launcher POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/tools/uninstall.ps1" "${OUTPUT_DIR}/TsushimaVR-uninstall.ps1"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/tools/uninstall.bat" "${OUTPUT_DIR}/TsushimaVR-uninstall.bat"
    COMMENT "Copying the uninstall script"
)

# Offline checks for the signatures that find the game's code again after an update
# (src/core/Signatures.h, made by tools/make_signatures.py). With the game's exe it checks
# every one against it. Run:
#   build\bin\signatures_selftest.exe [path\to\GhostOfTsushima.exe]
add_executable(signatures_selftest tests/signatures_selftest.cpp)
target_include_directories(signatures_selftest PRIVATE src)
target_compile_definitions(signatures_selftest PRIVATE TSUSHIMAVR_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_compile_options(signatures_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(signatures_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the crash handler's formatting, the launch progress and safe mode, and
# the launcher's system check (GPU, driver, clashing programs, the NVIDIA profile). Run:
#   build\bin\diagnostics_selftest.exe
add_executable(diagnostics_selftest tests/diagnostics_selftest.cpp)
target_include_directories(diagnostics_selftest PRIVATE src)
target_compile_options(diagnostics_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(diagnostics_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the launcher (header only). With the source folder, it also checks
# that the mod reads every setting the launcher writes, and that the uninstall script
# removes it. Run:
#   build\bin\launcher_selftest.exe
add_executable(launcher_selftest tests/launcher_selftest.cpp)
target_include_directories(launcher_selftest PRIVATE src)
target_compile_definitions(launcher_selftest PRIVATE TSUSHIMAVR_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_compile_options(launcher_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(launcher_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)
