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
    src/core/GameWrite.cpp
    src/game/GameWriteGame.cpp
    src/game/AudioProbe.cpp
    src/game/GameSound.cpp
    src/game/CameraProbe.cpp
    src/feature/Registry.cpp
    src/feature/Features.cpp
    src/game/CutsceneSkipGame.cpp
    src/game/PromptStopGame.cpp
    src/game/GameMenuGame.cpp
    src/game/HudHideGame.cpp
    src/game/HudStyleGame.cpp
    src/game/ProgressionXpGame.cpp
    src/game/FlatFastForwardGame.cpp
    src/game/SkipSeekProbe.cpp
    src/game/SkipProbeGame.cpp
    src/game/MainMenuGame.cpp
    src/game/ModSaveGame.cpp
    src/game/SplashSkipGame.cpp
    src/game/SeamlessBootGame.cpp
    src/game/SeamlessArrivalGame.cpp
    src/game/OccupationGame.cpp
    src/game/FastTravelUnlockGame.cpp
    src/game/RidgeDrawGame.cpp
    src/game/TaskGraphGateGame.cpp
    src/game/FortressGame.cpp
    src/game/RaidsGame.cpp
    src/game/OverrunGame.cpp
    src/game/TerritoryGame.cpp
    src/game/FortressReactGame.cpp
    src/game/QuestsGame.cpp
    src/game/GearGame.cpp
    src/game/KiLevelGame.cpp
    src/game/GameInventoryGame.cpp
    src/game/EquipmentGame.cpp
    src/game/TitleBackgroundGame.cpp
    src/game/TitleSceneGame.cpp
    src/game/GamePiecesGame.cpp
    src/game/SystemicDumpGame.cpp
    src/game/StoryProbeGame.cpp
    src/game/StoryStampGame.cpp
    src/game/StoryHideGame.cpp
    src/game/TutorialsGame.cpp
    src/game/GameFadeGame.cpp
    src/game/GamePauseGame.cpp
    src/game/PlaceJinGame.cpp
    src/game/BattlefieldDeadGame.cpp
    src/game/SpawnZonesGame.cpp
    src/game/HeapNetGame.cpp
    src/game/HeapWatchGame.cpp
    src/game/CombatFxProbeGame.cpp
    src/game/JinBuffsGame.cpp
    src/game/BigJumpGame.cpp
    src/game/WarTableGame.cpp
    src/game/SamuraiCreatorGame.cpp
    src/game/ClassesGame.cpp
    src/game/SpiritCreatorGame.cpp
    src/game/DeadSamuraiGame.cpp
    src/game/ReinforceGame.cpp
    src/game/VillagesGame.cpp
    src/game/VillagesCaptureGame.cpp
    src/game/CraftBank.cpp
    src/game/FollowerProbe.cpp
    src/game/CampaignGame.cpp
    src/game/DialogueGame.cpp
    src/game/EconomyGame.cpp
    src/game/RigMapGame.cpp
    src/game/HeroVoiceGame.cpp
    src/game/ClassBankGame.cpp
    src/game/ItemModelGame.cpp
    src/game/ItemBannerGame.cpp
    src/game/ItemGrantsGame.cpp
    src/game/HudNoticesGame.cpp
    src/game/SpiritGame.cpp
    src/game/SpiritFxGame.cpp
    src/game/LungeGame.cpp
    src/game/AppearanceGame.cpp
    src/game/AutoCalibration.cpp
    src/game/GroundRay.cpp
    src/game/RealHit.cpp
    src/game/DamagePowerGame.cpp
    src/game/HitsToKillGame.cpp
    src/game/DismemberGame.cpp
    src/game/DecapGame.cpp
    src/game/DecapFragmentGame.cpp
    src/game/SliceDrawGame.cpp
    src/game/SliceKillGame.cpp
    src/game/DeathProbeGame.cpp
    src/game/CorpseProbeGame.cpp
    src/game/HandInteractGame.cpp
    src/game/WalkupGame.cpp
    src/game/BambooCutGame.cpp
    src/game/EnemyWeaponProbeGame.cpp
    src/game/ForeignWeaponGame.cpp
    src/game/RagdollGame.cpp
    src/game/SufferingGame.cpp
    src/game/HitReactGame.cpp
    src/game/HitReactBodyGame.cpp
    src/game/ShieldStopGame.cpp
    src/game/BladeBodyGame.cpp
    src/game/BloodGame.cpp
    src/game/PadInjectGame.cpp
    src/game/GashGame.cpp
    src/game/BladeCleaningGame.cpp
    src/game/HeadwearGame.cpp
    src/game/BodyViewGame.cpp
    src/game/BowViewGame.cpp
    src/game/CombatArbiter.cpp
    src/game/EnemyDodge.cpp
    src/game/DodgeWindowGame.cpp
    src/game/EnemyDefend.cpp
    src/game/EnemyReactionGame.cpp
    src/game/KnockDownGame.cpp
    src/game/FakeAttack.cpp
    src/game/StandoffProbe.cpp
    src/game/Mushin.cpp
    src/game/MushinLayers.cpp
    src/game/MoveSolveGame.cpp
    src/game/MushinLocoGame.cpp
    src/game/MushinStormGame.cpp
    src/game/SunshineGame.cpp
    src/game/LegendsWorldGame.cpp
    src/game/WorldLookGame.cpp
    src/game/FightBlurGame.cpp
    src/game/InfiniteResolveGame.cpp
    src/game/NoGlintsGame.cpp
    src/game/KageKubiGame.cpp
    src/game/IaiGame.cpp
    src/game/IaiFxGame.cpp
    src/game/ChiHomuraGame.cpp
    src/game/GrassTouchGame.cpp
    src/game/RaikenGame.cpp
    src/game/IbukiGame.cpp
    src/game/PsysLookupGame.cpp
    src/game/PsysIndexGame.cpp
    src/game/LegendsEnemiesGame.cpp
    src/game/SmokeAtPointGame.cpp
    src/game/SyncStereoGame.cpp
    src/game/StereoBuffersGame.cpp
    src/game/StereoGeometryGame.cpp
    src/game/LodFlickerGame.cpp
    src/game/StereoHistoryGame.cpp
    src/game/StereoFinishGame.cpp
    src/game/StereoPerfGame.cpp
    src/game/StereoProfileGame.cpp
    src/game/StereoArtifactsGame.cpp
    src/game/StereoPassCutGame.cpp
    src/game/StereoAsyncGame.cpp
    src/game/StereoShadowProbeGame.cpp
    src/game/ShadowMaskProbeGame.cpp
    src/game/StereoSharedShadowsGame.cpp
    src/game/ChallengeGame.cpp
    src/game/MoreAttackers.cpp
    src/game/RescueGame.cpp
    src/game/BrutePressGame.cpp
    src/game/WaveTrace.cpp
    src/game/MoreEnemies.cpp
    src/game/SpawnSystem.cpp
    src/game/OniGroupsGame.cpp
    src/game/OniMasksGame.cpp
    src/game/OniAbilitiesGame.cpp
    src/game/LegendsBridgeGame.cpp
    src/game/PracticeYardGame.cpp
    src/game/InstructionHook.cpp
    src/game/TrainingYardGame.cpp
    src/game/GhostClones.cpp
    src/game/JutsuGame.cpp
    src/game/ArtFlightGame.cpp
    src/game/OnibiGame.cpp
    src/game/EnemyAIGame.cpp
    src/game/EnemyAIReactGame.cpp
    src/game/CombatStatesGame.cpp
    src/game/TsukumoGame.cpp
    src/game/JutsuLoadoutGame.cpp
    src/game/SkillTreeGame.cpp
    src/game/GenjutsuGame.cpp
    src/game/KanashibariGame.cpp
    src/game/UramiGame.cpp
    src/game/SumigakureGame.cpp
    src/game/jutsu/GofuGame.cpp
    src/game/jutsu/ShadowDoubleGame.cpp
    src/game/jutsu/HitodamaGame.cpp
    src/game/IkazuchiGame.cpp
    src/game/KiGame.cpp
    src/game/GadgetKiGame.cpp
    src/game/SneakNotice.cpp
    src/game/ThreatCues.cpp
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
    src/xr/HeadTracking.cpp
    src/xr/Fade.cpp
    src/xr/FadeSpinnerLayer.cpp
    src/xr/UiWindowLayer.cpp
    src/xr/HudLayer.cpp
    src/xr/HudSnapshot.cpp
    src/xr/XrCapture.cpp
    src/render/XrCaptureDraw.cpp
    src/xr/DebugPanelLayer.cpp
    src/xr/VrUiFile.cpp
    src/xr/IntentLayer.cpp
    src/xr/MenuRealmLayer.cpp
    src/xr/MenuPanelLayer.cpp
    src/game/VrMainMenuGame.cpp
    src/game/InGameMenuGame.cpp
    src/xr/MainMenuXr.cpp
    src/xr/ViGEmGamepad.cpp
    src/platform/Probe.cpp
    src/debug/DebugTools.cpp
    src/debug/WideGlyphs.cpp
    src/platform/CrashGuard.cpp
    src/platform/StartupWatch.cpp
    src/platform/ExitGuard.cpp
    src/platform/DriverStack.cpp
    src/platform/DrawTrace.cpp
    src/platform/SliceProbe.cpp
    src/render/SliceVariant.cpp
    src/render/HudSplit.cpp
    src/render/UiCapture.cpp
    src/render/FrameCapture.cpp
    src/render/Highlight.cpp
    src/render/CalibrationPanel.cpp
    src/render/SkipRing.cpp
    src/render/VrMenuPanel.cpp
    src/render/GadgetMesh.cpp
    src/render/GameDepthCopy.cpp
    src/render/MainDepth.cpp
    src/render/UpscaleGame.cpp
    src/render/PerEyeUpscaleGame.cpp
    src/render/FsrFrameGenGame.cpp
    src/render/GameFrameGenGame.cpp
    src/render/HeadsetResolutionGame.cpp
    src/render/StereoReproject.cpp
    src/render/Sparks.cpp
    src/render/Flame.cpp
    src/render/Bolt.cpp
    src/render/FxDepth.cpp
    src/render/Realm.cpp
    src/render/Paper.cpp
    src/game/JutsuSound.cpp
    src/game/ShieldSoundGame.cpp
    src/game/HurtReactGame.cpp
    src/render/Vignette.cpp
    src/render/TitleGrade.cpp
    src/render/ControllerPainter.cpp
    src/render/ShaderSet.cpp
    src/render/PoseTrace.cpp
    src/platform/MemoryScan.cpp
    src/platform/PageGuard.cpp
    src/platform/FocusGuard.cpp
    src/platform/FrameTimeMeter.cpp
    src/platform/PatternScan.cpp
    externals/safetyhook/safetyhook.cpp
    externals/safetyhook/Zydis.c
)

target_include_directories(tsushimavr PRIVATE
    src
    externals/safetyhook
    externals/ViGEmClient/include
)

# --- The mod's shaders --------------------------------------------------------------------
# shaders/*.hlsl are built here to DXIL (shader model 6.0) with the Windows SDK's dxc, the way
# the game's own shaders reach the drivers, and kept as HLSL for a DXBC compile at run time
# (render/ShaderSet.h). A tester's NVIDIA driver overflowed its compiler's stack on the DXBC,
# and then on the DXIL: the shaders are now straight code (no loops, dynamic indexing or
# discard), and the debug lines have a blit of their own (xr_blit_debug).
set(TSV_SHADERS xr_blit xr_blit_debug xr_panel highlight sparks flame bolt realm paper gadget_mesh hud hud_mip calibration_panel vignette skip_ring controller_overlay vr_menu stereo_reproject title_grade xr_blit_sharp menu_realm menu_lobby ui_window fg_shadow_hold fg_body_hold xr_capture)
set(TSV_SHADER_GEN "${CMAKE_BINARY_DIR}/generated/shaders")
file(MAKE_DIRECTORY "${TSV_SHADER_GEN}")
file(GLOB TSV_DXC_FOUND "C:/Program Files (x86)/Windows Kits/10/bin/10.*/x64/dxc.exe")
set(TSV_DXC "")
if(TSV_DXC_FOUND)
    list(SORT TSV_DXC_FOUND COMPARE NATURAL ORDER DESCENDING)
    list(GET TSV_DXC_FOUND 0 TSV_DXC)
    message(STATUS "Shaders: DXIL with ${TSV_DXC}")
else()
    message(WARNING "Shaders: no dxc.exe in the Windows SDK; the mod's shaders are DXBC only")
endif()
set(TSV_SHADER_OUTPUTS "")
set(TSV_TABLE "// Generated by CMakeLists.txt from shaders/*.hlsl. Do not edit.\n#pragma once\n#include <cstddef>\nstruct ShaderEntry {\n    const char* name;\n    const char* hlsl;\n    const unsigned char* vs;\n    size_t vsSize;\n    const unsigned char* ps;\n    size_t psSize;\n};\n")
set(TSV_TABLE_ROWS "")
foreach(shader IN LISTS TSV_SHADERS)
    set(source "${CMAKE_SOURCE_DIR}/shaders/${shader}.hlsl")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${source}")
    file(READ "${source}" text)
    file(WRITE "${TSV_SHADER_GEN}/${shader}_hlsl.h"
         "static const char kHlsl_${shader}[] = R\"tsvhlsl(${text})tsvhlsl\";\n")
    string(APPEND TSV_TABLE "#include \"${shader}_hlsl.h\"\n")
    if(TSV_DXC)
        foreach(stage vs ps)
            if(stage STREQUAL "vs")
                set(entry VSMain)
            else()
                set(entry PSMain)
            endif()
            set(out "${TSV_SHADER_GEN}/${shader}_${stage}.h")
            add_custom_command(OUTPUT "${out}"
                COMMAND "${TSV_DXC}" -nologo -T ${stage}_6_0 -E ${entry} -O3
                        -Vn kDxil_${shader}_${stage} -Fh "${out}" "${source}"
                DEPENDS "${source}"
                COMMENT "dxc ${shader} ${stage}_6_0"
                VERBATIM)
            list(APPEND TSV_SHADER_OUTPUTS "${out}")
            string(APPEND TSV_TABLE "#include \"${shader}_${stage}.h\"\n")
        endforeach()
        string(APPEND TSV_TABLE_ROWS "    {\"${shader}\", kHlsl_${shader}, kDxil_${shader}_vs, sizeof(kDxil_${shader}_vs), kDxil_${shader}_ps, sizeof(kDxil_${shader}_ps)},\n")
    else()
        string(APPEND TSV_TABLE_ROWS "    {\"${shader}\", kHlsl_${shader}, nullptr, 0, nullptr, 0},\n")
    endif()
endforeach()
string(APPEND TSV_TABLE "static const ShaderEntry kShaders[] = {\n${TSV_TABLE_ROWS}};\n")
file(WRITE "${TSV_SHADER_GEN}/ShaderTable.inc" "${TSV_TABLE}")
add_custom_target(tsv_shaders DEPENDS ${TSV_SHADER_OUTPUTS})
set_source_files_properties(src/render/ShaderSet.cpp PROPERTIES OBJECT_DEPENDS "${TSV_SHADER_OUTPUTS}")
add_dependencies(tsushimavr tsv_shaders)
target_include_directories(tsushimavr PRIVATE "${TSV_SHADER_GEN}")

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
    ole32
    shell32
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

# One selftest: tsv_selftest(<name> [SOURCES extra.cpp ...] [SOURCE_DIR]). Builds
# tests/<name>.cpp (plus any extra sources) into build/bin/<name>.exe with the usual flags;
# SOURCE_DIR passes TSUSHIMAVR_SOURCE_DIR for tests that read the repository.
function(tsv_selftest name)
    cmake_parse_arguments(TSV "SOURCE_DIR" "" "SOURCES" ${ARGN})
    add_executable(${name} tests/${name}.cpp ${TSV_SOURCES})
    target_include_directories(${name} PRIVATE src)
    target_compile_options(${name} PRIVATE /permissive- /utf-8 /W3)
    if(TSV_SOURCE_DIR)
        target_compile_definitions(${name} PRIVATE _CRT_SECURE_NO_WARNINGS
            TSUSHIMAVR_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
    endif()
    set_target_properties(${name} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
        RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
        RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
    )
endfunction()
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

# Offline checks for the NVIDIA driver thread stack rule (header only). Run:
#   build\bin\driver_stack_selftest.exe
add_executable(driver_stack_selftest tests/driver_stack_selftest.cpp)
target_include_directories(driver_stack_selftest PRIVATE src)
target_compile_options(driver_stack_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(driver_stack_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# The CreateThread hook end to end, with a fake NVIDIA driver DLL (nvwgf2umx_fake.dll, which
# the hook's rule takes for the driver). Run:
#   build\bin\driver_stack_hook_selftest.exe
add_library(driver_stack_fake_nv SHARED tests/driver_stack_fake_nv.cpp)
set_target_properties(driver_stack_fake_nv PROPERTIES
    OUTPUT_NAME "nvwgf2umx_fake"
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)
add_executable(driver_stack_hook_selftest
    tests/driver_stack_hook_selftest.cpp
    src/platform/DriverStack.cpp
    src/common/Log.cpp
    externals/safetyhook/safetyhook.cpp
    externals/safetyhook/Zydis.c
)
target_include_directories(driver_stack_hook_selftest PRIVATE src externals/safetyhook)
target_compile_definitions(driver_stack_hook_selftest PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX=
    _CRT_SECURE_NO_WARNINGS
    UNICODE
    _UNICODE
)
target_compile_options(driver_stack_hook_selftest PRIVATE
    $<$<COMPILE_LANGUAGE:CXX>:/permissive- /utf-8 /W3>
)
add_dependencies(driver_stack_hook_selftest driver_stack_fake_nv)
set_target_properties(driver_stack_hook_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# safetyhook's mid hooks made while other threads run the hooked code (the vendored
# externals/safetyhook, patched: bout 264's crash at start, 2026-12-09). Run:
#   build\bin\mid_hook_race_selftest.exe
add_executable(mid_hook_race_selftest
    tests/mid_hook_race_selftest.cpp
    externals/safetyhook/safetyhook.cpp
    externals/safetyhook/Zydis.c
)
target_include_directories(mid_hook_race_selftest PRIVATE externals/safetyhook)
target_compile_definitions(mid_hook_race_selftest PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX=)
target_compile_options(mid_hook_race_selftest PRIVATE
    $<$<COMPILE_LANGUAGE:CXX>:/permissive- /utf-8 /W3>
)
set_target_properties(mid_hook_race_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# safetyhook's thread freeze from several threads at once and while threads come and go (the
# vendored externals/safetyhook, patched: the start-up hang, docs/STARTUP-HANG.md). Run:
#   build\bin\freeze_race_selftest.exe
add_executable(freeze_race_selftest
    tests/freeze_race_selftest.cpp
    externals/safetyhook/safetyhook.cpp
    externals/safetyhook/Zydis.c
)
target_include_directories(freeze_race_selftest PRIVATE externals/safetyhook)
target_compile_definitions(freeze_race_selftest PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX=)
target_compile_options(freeze_race_selftest PRIVATE
    $<$<COMPILE_LANGUAGE:CXX>:/permissive- /utf-8 /W3>
)
set_target_properties(freeze_race_selftest PROPERTIES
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

# Offline checks for the floating UI's screen and its switch (src/xr/FloatingUi.h, header
# only). Run:
#   build\bin\floating_ui_selftest.exe
add_executable(floating_ui_selftest tests/floating_ui_selftest.cpp)
target_include_directories(floating_ui_selftest PRIVATE src)
target_compile_options(floating_ui_selftest PRIVATE /permissive- /utf-8 /W3)
target_compile_definitions(floating_ui_selftest PRIVATE _CRT_SECURE_NO_WARNINGS)
set_target_properties(floating_ui_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the game menu probe's parsing and its lit-row rule (src/game/GameMenu.h,
# header only; game_menu.txt, docs/GAME-MENU.md). Run:
#   build\bin\game_menu_selftest.exe
add_executable(game_menu_selftest tests/game_menu_selftest.cpp)
target_include_directories(game_menu_selftest PRIVATE src)
target_compile_options(game_menu_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(game_menu_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the game's time stops for a prompt in play: the new-item cards confirmed with
# A, else taken off the game's list (src/game/PromptStop.h, header only; prompt_stop.txt,
# docs/ITEMS-AND-INVENTORY.md). Run:
#   build\bin\prompt_stop_selftest.exe
add_executable(prompt_stop_selftest tests/prompt_stop_selftest.cpp)
target_include_directories(prompt_stop_selftest PRIVATE src)
target_compile_options(prompt_stop_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(prompt_stop_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for tutorials.txt: the game's tutorial pop-ups (its trainers) asked complete
# before they show (src/game/Tutorials.h, header only). Run:
#   build\bin\tutorials_selftest.exe
add_executable(tutorials_selftest tests/tutorials_selftest.cpp)
target_include_directories(tutorials_selftest PRIVATE src)
target_compile_options(tutorials_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(tutorials_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for Jin's appearance (src/game/Appearance.h, header only;
# docs/JIN-APPEARANCE.md): the VR body's joints by name on Jin's and the Legends heroine's rigs,
# appearance.txt's words. Run:
#   build\bin\appearance_selftest.exe
add_executable(appearance_selftest tests/appearance_selftest.cpp)
target_include_directories(appearance_selftest PRIVATE src)
target_compile_options(appearance_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(appearance_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for young Jin's rig and the game's stopped time in play (src/game/HeroRig.h,
# src/xr/FreezePrompt.h, header only; docs/FLASHBACK.md). Run:
#   build\bin\hero_rig_selftest.exe
add_executable(hero_rig_selftest tests/hero_rig_selftest.cpp)
target_include_directories(hero_rig_selftest PRIVATE src)
target_compile_options(hero_rig_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(hero_rig_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the HUD split's rules (src/render/HudSplitRules.h, header only). Run:
#   build\bin\hud_split_selftest.exe
add_executable(hud_split_selftest tests/hud_split_selftest.cpp)
target_include_directories(hud_split_selftest PRIVATE src)
target_compile_options(hud_split_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(hud_split_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# vr-ui-capture: offline checks for the UI capture's rules (src/render/UiCaptureRules.h, header
# only): ui_window.txt, the matte against the game's two UI blends, the ring, one capture a tick
# with native stereo, and scale 2. Run:
#   build\bin\ui_capture_selftest.exe
add_executable(ui_capture_selftest tests/ui_capture_selftest.cpp)
target_include_directories(ui_capture_selftest PRIVATE src)
target_compile_options(ui_capture_selftest PRIVATE /permissive- /utf-8 /W3)
target_compile_definitions(ui_capture_selftest PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX=)
target_link_libraries(ui_capture_selftest PRIVATE d3d12 d3dcompiler dxgi)
set_target_properties(ui_capture_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the hit tint guard (src/render/HudTint.h, header only; its pixels in
# src/xr/HudLayout.h TintKeep and shaders/hud.hlsl). Run:
#   build\bin\hud_tint_selftest.exe
add_executable(hud_tint_selftest tests/hud_tint_selftest.cpp)
target_include_directories(hud_tint_selftest PRIVATE src)
target_compile_options(hud_tint_selftest PRIVATE /permissive- /utf-8 /W3)
target_compile_definitions(hud_tint_selftest PRIVATE _CRT_SECURE_NO_WARNINGS
    TSUSHIMAVR_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
set_target_properties(hud_tint_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the headset's frame pick and the XR thread's timing (src/render/PairPick.h,
# src/xr/LoopTiming.h, header only). Run:
#   build\bin\xr_timing_selftest.exe
add_executable(xr_timing_selftest tests/xr_timing_selftest.cpp)
target_include_directories(xr_timing_selftest PRIVATE src)
target_compile_options(xr_timing_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(xr_timing_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the debug panel in the headset (src/debug/DebugPanel.h, header only): the
# switch, the lines it shows, the font, the frame-time ring and the graph's scale. Run:
#   build\bin\debug_panel_selftest.exe
add_executable(debug_panel_selftest tests/debug_panel_selftest.cpp)
target_include_directories(debug_panel_selftest PRIVATE src)
target_compile_options(debug_panel_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(debug_panel_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for POV cutscenes (src/game/CutscenePov.h, header only). Run:
#   build\bin\cutscene_pov_selftest.exe
add_executable(cutscene_pov_selftest tests/cutscene_pov_selftest.cpp)
target_include_directories(cutscene_pov_selftest PRIVATE src)
target_compile_options(cutscene_pov_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(cutscene_pov_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the cutscene skip (src/game/CutsceneSkip.h, header only): the held A,
# its run and the ring's place. Run:
#   build\bin\cutscene_skip_selftest.exe
add_executable(cutscene_skip_selftest tests/cutscene_skip_selftest.cpp)
target_include_directories(cutscene_skip_selftest PRIVATE src)
target_compile_options(cutscene_skip_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(cutscene_skip_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the flat cutscene fast-forward (src/game/FlatFastForward.h, header only):
# flat_ff.txt, the camera's kinds and the auto start. Run:
#   build\bin\flat_ff_selftest.exe
add_executable(flat_ff_selftest tests/flat_ff_selftest.cpp)
target_include_directories(flat_ff_selftest PRIVATE src)
target_compile_options(flat_ff_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(flat_ff_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the skip probe (src/game/SkipProbe.h, header only): skip_probe.txt, where a
# native's function is in the script's code, the descriptor check, the table of calls and the
# windows. Run:
#   build\bin\skip_probe_selftest.exe
add_executable(skip_probe_selftest tests/skip_probe_selftest.cpp)
target_include_directories(skip_probe_selftest PRIVATE src)
target_compile_options(skip_probe_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(skip_probe_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the title menu (src/game/MainMenu.h, header only): main_menu.txt, the
# label rules and what is done to each label. Run:
#   build\bin\main_menu_selftest.exe
add_executable(main_menu_selftest tests/main_menu_selftest.cpp)
target_include_directories(main_menu_selftest PRIVATE src)
target_compile_options(main_menu_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(main_menu_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for straight to the title (src/game/SplashSkip.h, header only): skip_splash.txt,
# the boot states' names and the redirect past the boot movie. Run:
#   build\bin\splash_skip_selftest.exe
add_executable(splash_skip_selftest tests/splash_skip_selftest.cpp)
target_include_directories(splash_skip_selftest PRIVATE src)
target_compile_options(splash_skip_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(splash_skip_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the seamless boot (src/game/SeamlessBoot.h, header only): seamless_boot.txt,
# the stages from the boot to Jin, the fallbacks and the fade-in curve. Run:
#   build\bin\seamless_boot_selftest.exe
add_executable(seamless_boot_selftest tests/seamless_boot_selftest.cpp)
target_include_directories(seamless_boot_selftest PRIVATE src)
target_compile_options(seamless_boot_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(seamless_boot_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# fix/ui-window-handoff: a failed capture slot costs one image, never the session
# (src/render/CaptureRecovery.h), the UI capture stands down, the window hides, and the seamless
# boot's hand-off needs the projection. Run:
#   build\bin\capture_recovery_selftest.exe
add_executable(capture_recovery_selftest tests/capture_recovery_selftest.cpp)
target_include_directories(capture_recovery_selftest PRIVATE src)
target_compile_options(capture_recovery_selftest PRIVATE /permissive- /utf-8 /W3)
target_compile_definitions(capture_recovery_selftest PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX= _CRT_SECURE_NO_WARNINGS)
set_target_properties(capture_recovery_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the VR main menu (src/game/VrMainMenu.h, VrMainMenuPanel.h,
# src/render/MenuRealm.h, header only): the realm, the switch, Auto load, the boot's decision,
# the laser's hit and the menu's states. Run:
#   build\bin\vr_main_menu_selftest.exe
add_executable(vr_main_menu_selftest tests/vr_main_menu_selftest.cpp)
target_include_directories(vr_main_menu_selftest PRIVATE src "${TSV_SHADER_GEN}")
target_compile_options(vr_main_menu_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(vr_main_menu_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the in-game VR menu on the menu button (src/game/InGameMenu.h,
# InGameMenuPanel.h, InGameMenuEquipment.h, header only): menu_button.txt, the button's routing,
# the let-go, the game menu watch, the pages and the state machine, and the one-word rule (it
# reads src/game and src/xr for every literal page name and row label). Run:
#   build\bin\in_game_menu_selftest.exe [repo root]
add_executable(in_game_menu_selftest tests/in_game_menu_selftest.cpp)
target_include_directories(in_game_menu_selftest PRIVATE src)
target_compile_options(in_game_menu_selftest PRIVATE /permissive- /utf-8 /W3)
target_compile_definitions(in_game_menu_selftest PRIVATE _CRT_SECURE_NO_WARNINGS
    TSUSHIMAVR_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
set_target_properties(in_game_menu_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the Big Crunch's occupation (src/game/Occupation.h, header only):
# crunch_occupy.txt, which tasks are requested, the dump's CSV and the load watch. Run:
#   build\bin\occupation_selftest.exe
add_executable(occupation_selftest tests/occupation_selftest.cpp)
target_include_directories(occupation_selftest PRIVATE src)
target_compile_options(occupation_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(occupation_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for Legends gear in single player (src/game/Gear.h, header only): gear.txt,
# the drop rolls, the perk ranges, the save's round trip and recovery, the slots, the satchel,
# the unlock refusal, the pouch's count clamp and the katana's floor multiplier. Run:
#   build\bin\gear_selftest.exe
add_executable(gear_selftest tests/gear_selftest.cpp)
target_include_directories(gear_selftest PRIVATE src)
target_compile_options(gear_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(gear_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the loot table v1 (src/game/Loot.h, header only; docs/EQUIPMENT-LOOT.md):
# the drop chance and fortress level, the kind weights per class, the rarity bonus, a kept
# weapon's type, the charms, every roll in its range, the kept item of a first take. Run:
#   build\bin\loot_selftest.exe
add_executable(loot_selftest tests/loot_selftest.cpp)
target_include_directories(loot_selftest PRIVATE src)
target_compile_options(loot_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(loot_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for equipment persistence (src/game/Equipment.h, header only; equipment.txt,
# docs/EQUIPMENT-PERSISTENCE.md): the record's round trip and refusals, the atomic write, the
# slot mapping by the save's bytes, the decisions on a load. Run:
#   build\bin\equipment_selftest.exe
add_executable(equipment_selftest tests/equipment_selftest.cpp)
target_include_directories(equipment_selftest PRIVATE src)
target_compile_options(equipment_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(equipment_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the mod's own save folder (src/game/ModSave.h, header only): save.txt,
# the save root's move, the first run's choice and the copy (never over a file). Run:
#   build\bin\mod_save_selftest.exe
add_executable(mod_save_selftest tests/mod_save_selftest.cpp)
target_include_directories(mod_save_selftest PRIVATE src)
target_compile_options(mod_save_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(mod_save_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the fortress loop's first slice (src/game/Fortress.h, header only):
# fortress.txt, the location kinds, the tracker's events and the counter-attack's steps. Run:
#   build\bin\fortress_selftest.exe
add_executable(fortress_selftest tests/fortress_selftest.cpp)
target_include_directories(fortress_selftest PRIVATE src)
target_compile_options(fortress_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(fortress_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for overrun.txt (src/game/Overrun.h, header only): its words and parts, the
# save-safety gate, which camps flip, which pools and archetypes are friendly, the garrisons. Run:
#   build\bin\overrun_selftest.exe
add_executable(overrun_selftest tests/overrun_selftest.cpp)
target_include_directories(overrun_selftest PRIVATE src)
target_compile_options(overrun_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(overrun_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the title's background in the Legends red (src/game/TitleBackground.h:
# title_background.txt, the hashes behind the research, the grade, when it is drawn), and the
# grade drawn on the software device (render/TitleGrade.cpp, shaders/title_grade.hlsl, DXIL and
# DXBC) against the CPU's. Run:
#   build\bin\title_background_selftest.exe
add_executable(title_background_selftest tests/title_background_selftest.cpp
               src/render/TitleGrade.cpp src/render/ShaderSet.cpp)
target_include_directories(title_background_selftest PRIVATE src "${TSV_SHADER_GEN}")
add_dependencies(title_background_selftest tsv_shaders)
target_compile_definitions(title_background_selftest PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX=)
target_compile_options(title_background_selftest PRIVATE /permissive- /utf-8 /W3)
target_link_libraries(title_background_selftest PRIVATE d3d12 d3dcompiler dxgi)
set_target_properties(title_background_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for Legends' real scene behind the title (src/game/TitleScene.h:
# title_scene.txt, the names behind the hashes, the request's layout, what is done with each
# warp, the hash stored for the island, when it gets its own back). Run:
#   build\bin\title_scene_selftest.exe
add_executable(title_scene_selftest tests/title_scene_selftest.cpp)
target_include_directories(title_scene_selftest PRIVATE src)
target_compile_options(title_scene_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(title_scene_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for Big Crunch 0.2's probe and Jin's buffs (src/game/SystemicDump.h,
# src/game/JinBuffs.h, src/game/GamePieces.h: the files, the names, the arithmetic, the
# pieces of the game's code). Run:
#   build\bin\systemic_dump_selftest.exe
#   build\bin\jin_buffs_selftest.exe
#   build\bin\story_probe_selftest.exe (story.txt's probe, src/game/StoryProbe.h)
#   build\bin\story_stamp_selftest.exe (story.txt's stamp, src/game/StoryStamp.h)
#   build\bin\place_jin_selftest.exe (place.txt and the stamp's shore, src/game/PlaceJin.h)
#   build\bin\battlefield_selftest.exe (battlefield.txt's probe, src/game/BattlefieldDead.h)
#   build\bin\spawn_zones_selftest.exe (zones.txt: the zones, the wake rule, the book, src/game/SpawnZones.h)
#   build\bin\spirit_start_selftest.exe (story.txt's at_grant, src/game/SpiritStart.h)
#   build\bin\fade_selftest.exe (the fade to black as a call, src/xr/Fade.h)
#   build\bin\fade_spinner_selftest.exe (the loading circle over the mod's black, src/xr/FadeSpinner.h)
#   build\bin\big_jump_selftest.exe (jump.txt: the big jump, the double jump, src/game/BigJump.h)
#   build\bin\menu_grip_selftest.exe (a menu keeps the held weapons, src/xr/MenuGrip.h)
#   build\bin\fast_travel_unlock_selftest.exe (unlock_fast_travel.txt, src/game/FastTravelUnlock.h)
foreach(crunch_test systemic_dump_selftest jin_buffs_selftest story_probe_selftest story_stamp_selftest
                    battlefield_selftest spawn_zones_selftest place_jin_selftest spirit_start_selftest fade_selftest fade_spinner_selftest
                    big_jump_selftest menu_grip_selftest fast_travel_unlock_selftest)
    add_executable(${crunch_test} tests/${crunch_test}.cpp)
    target_include_directories(${crunch_test} PRIVATE src)
    target_compile_options(${crunch_test} PRIVATE /permissive- /utf-8 /W3)
    set_target_properties(${crunch_test} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
        RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
        RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
    )
endforeach()

# Offline checks for the game's own sounds (src/game/GameSoundLogic.h, header only): the
# settings in mushin_sound.txt, the sound probe's window and the focus's steps. Run:
#   build\bin\game_sound_selftest.exe
add_executable(game_sound_selftest tests/game_sound_selftest.cpp)
target_include_directories(game_sound_selftest PRIVATE src)
target_compile_options(game_sound_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(game_sound_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for hud.txt snapshot (src/xr/HudSnapMath.h, src/render/PngWrite.h). Run:
#   build\bin\hud_snapshot_selftest.exe
add_executable(hud_snapshot_selftest tests/hud_snapshot_selftest.cpp)
target_include_directories(hud_snapshot_selftest PRIVATE src)
target_compile_options(hud_snapshot_selftest PRIVATE /permissive- /utf-8 /W3)
target_compile_definitions(hud_snapshot_selftest PRIVATE _CRT_SECURE_NO_WARNINGS)
set_target_properties(hud_snapshot_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the HUD in VR (src/xr/HudLayout.h, header only). Run:
#   build\bin\hud_layout_selftest.exe
add_executable(hud_layout_selftest tests/hud_layout_selftest.cpp)
target_include_directories(hud_layout_selftest PRIVATE src)
target_compile_options(hud_layout_selftest PRIVATE /permissive- /utf-8 /W3)
target_compile_definitions(hud_layout_selftest PRIVATE _CRT_SECURE_NO_WARNINGS
    TSUSHIMAVR_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
set_target_properties(hud_layout_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for game_hud.txt: the game's HUD in the headset on, minimal or off
# (src/xr/GameHud.h). Run:
#   build\bin\game_hud_selftest.exe
add_executable(game_hud_selftest tests/game_hud_selftest.cpp)
target_include_directories(game_hud_selftest PRIVATE src)
target_compile_options(game_hud_selftest PRIVATE /permissive- /utf-8 /W3)
target_compile_definitions(game_hud_selftest PRIVATE _CRT_SECURE_NO_WARNINGS)
set_target_properties(game_hud_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for flat_ui.txt: the game's flat image in the headset while the game waits
# for the player (src/xr/FlatUi.h). Run:
#   build\bin\flat_ui_selftest.exe
add_executable(flat_ui_selftest tests/flat_ui_selftest.cpp)
target_include_directories(flat_ui_selftest PRIVATE src)
target_compile_options(flat_ui_selftest PRIVATE /permissive- /utf-8 /W3)
target_compile_definitions(flat_ui_selftest PRIVATE _CRT_SECURE_NO_WARNINGS)
set_target_properties(flat_ui_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the game's UI in the eyes out of a fight (src/xr/WorldUi.h). Run:
#   build\bin\world_ui_selftest.exe
add_executable(world_ui_selftest tests/world_ui_selftest.cpp)
target_include_directories(world_ui_selftest PRIVATE src)
target_compile_options(world_ui_selftest PRIVATE /permissive- /utf-8 /W3)
target_compile_definitions(world_ui_selftest PRIVATE _CRT_SECURE_NO_WARNINGS
    TSUSHIMAVR_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
set_target_properties(world_ui_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the crouch's one decision: the player's own crouch, the tap, the game's
# stand-ups, the blocks and the press at a run (src/game/Crouch.h). Run:
#   build\bin\crouch_selftest.exe
add_executable(crouch_selftest tests/crouch_selftest.cpp)
target_include_directories(crouch_selftest PRIVATE src)
target_compile_options(crouch_selftest PRIVATE /permissive- /utf-8 /W3)
target_compile_definitions(crouch_selftest PRIVATE _CRT_SECURE_NO_WARNINGS)
set_target_properties(crouch_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for sneaking: the crouch read from his hips, sneak.txt and the noticing (src/game/Sneak.h).
# Run:
#   build\bin\sneak_selftest.exe
add_executable(sneak_selftest tests/sneak_selftest.cpp)
target_include_directories(sneak_selftest PRIVATE src)
target_compile_options(sneak_selftest PRIVATE /permissive- /utf-8 /W3)
target_compile_definitions(sneak_selftest PRIVATE _CRT_SECURE_NO_WARNINGS)
set_target_properties(sneak_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the spine lean's limit, fade and ease and the eye's guard
# (src/game/LeanBody.h, docs/LEAN-AND-BODY.md). Run:
#   build\bin\lean_body_selftest.exe
add_executable(lean_body_selftest tests/lean_body_selftest.cpp)
target_include_directories(lean_body_selftest PRIVATE src)
target_compile_options(lean_body_selftest PRIVATE /permissive- /utf-8 /W3)
target_compile_definitions(lean_body_selftest PRIVATE _CRT_SECURE_NO_WARNINGS)
set_target_properties(lean_body_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the anchor bubble: the view on Jin's neck base, the player's neck held in
# a bubble round it (src/game/AnchorBubble.h, docs/CAMERA-ANCHOR.md). Run:
#   build/bin/anchor_bubble_selftest.exe
add_executable(anchor_bubble_selftest tests/anchor_bubble_selftest.cpp)
target_include_directories(anchor_bubble_selftest PRIVATE src)
target_compile_options(anchor_bubble_selftest PRIVATE /permissive- /utf-8 /W3)
target_compile_definitions(anchor_bubble_selftest PRIVATE _CRT_SECURE_NO_WARNINGS)
set_target_properties(anchor_bubble_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the view cone cull of Jin's own body (src/game/BodyCull.h,
# docs/BODY-CULL-PLAN.md). Run:
#   build\bin\body_cull_selftest.exe
add_executable(body_cull_selftest tests/body_cull_selftest.cpp)
target_include_directories(body_cull_selftest PRIVATE src)
target_compile_options(body_cull_selftest PRIVATE /permissive- /utf-8 /W3)
target_compile_definitions(body_cull_selftest PRIVATE _CRT_SECURE_NO_WARNINGS)
set_target_properties(body_cull_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the cap over Jin's neck opening (src/game/CollarCap.h,
# docs/LEAN-AND-BODY.md). Run:
#   build\bin\collar_cap_selftest.exe
add_executable(collar_cap_selftest tests/collar_cap_selftest.cpp)
target_include_directories(collar_cap_selftest PRIVATE src)
target_compile_options(collar_cap_selftest PRIVATE /permissive- /utf-8 /W3)
target_compile_definitions(collar_cap_selftest PRIVATE _CRT_SECURE_NO_WARNINGS)
set_target_properties(collar_cap_selftest PROPERTIES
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

# Offline checks for the forearm twist (header only, forearm-twist). Run:
#   build\bin\forearm_twist_selftest.exe
add_executable(forearm_twist_selftest tests/forearm_twist_selftest.cpp)
target_include_directories(forearm_twist_selftest PRIVATE src)
target_compile_options(forearm_twist_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(forearm_twist_selftest PROPERTIES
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
add_executable(draw_trace_selftest tests/draw_trace_selftest.cpp tests/draw_trace_vtable.cpp)
target_include_directories(draw_trace_selftest PRIVATE src)
target_compile_options(draw_trace_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(draw_trace_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for mesh slicing's pure part: slice.txt, shader containers, root signatures,
# matrices (src/render/Slice.h, header only). Run:
#   build\bin\slice_selftest.exe
add_executable(slice_selftest tests/slice_selftest.cpp tests/slice_vtable.cpp)
target_include_directories(slice_selftest PRIVATE src)
target_compile_options(slice_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(slice_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Mesh slicing's stage 1 on the software device (WARP): the GS written from a VS's outputs links
# to it (fxc, and dxc from the SDK when it is there), the cut's root constants append, a captured
# pipeline plus the GS draws only what is below the plane (src/render/SliceCut.h,
# src/render/SliceVariant.cpp). Run:
#   build\bin\slice_gs_selftest.exe
add_executable(slice_gs_selftest tests/slice_gs_selftest.cpp src/render/SliceVariant.cpp)
target_include_directories(slice_gs_selftest PRIVATE src)
target_compile_definitions(slice_gs_selftest PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX=)
if(TSV_DXC)
    get_filename_component(TSV_DXC_DIR "${TSV_DXC}" DIRECTORY)
    file(TO_NATIVE_PATH "${TSV_DXC_DIR}" TSV_DXC_DIR_NATIVE)
    string(REPLACE "\\" "\\\\" TSV_DXC_DIR_ESCAPED "${TSV_DXC_DIR_NATIVE}")
    target_compile_definitions(slice_gs_selftest PRIVATE "TSV_DXC_DIR=L\"${TSV_DXC_DIR_ESCAPED}\"")
endif()
target_compile_options(slice_gs_selftest PRIVATE /permissive- /utf-8 /W3)
target_link_libraries(slice_gs_selftest PRIVATE d3d12 d3dcompiler dxgi)
set_target_properties(slice_gs_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Whole-body slicing's draw: the pure part (src/render/SlicePieces.h, SliceHalve.h, src/game/SliceDraw.h's
# rules): the game's vertex layouts in and out, the palette of pieces, repeated cuts. With the game's exe as an
# argument it checks the maker's bytes too. Run:
#   build\bin\slice_pieces_selftest.exe
# and on the software device (WARP): a body in the game's layout cut 6 times, its pieces in one draw a part,
# with a shadow pass, two eyes and motion vectors:
#   build\bin\slice_pieces_gpu_selftest.exe [folder for pictures]
add_executable(slice_pieces_selftest tests/slice_pieces_selftest.cpp)
add_executable(slice_pieces_gpu_selftest tests/slice_pieces_gpu_selftest.cpp)
target_link_libraries(slice_pieces_gpu_selftest PRIVATE d3d12 d3dcompiler dxgi)
foreach(t slice_pieces_selftest slice_pieces_gpu_selftest)
    target_include_directories(${t} PRIVATE src tests)
    target_compile_definitions(${t} PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX=)
    target_compile_options(${t} PRIVATE /permissive- /utf-8 /W3)
    set_target_properties(${t} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
        RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
        RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
    )
endforeach()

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

# Offline checks for choosing what a grip takes by nearness and the palm's way (header only).
# Run: build/bin/grab_choice_selftest.exe
add_executable(grab_choice_selftest tests/grab_choice_selftest.cpp)
target_include_directories(grab_choice_selftest PRIVATE src)
target_compile_options(grab_choice_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(grab_choice_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for what the right grip takes at his waist (src/game/BeltChoice.h) and for the air
# assassination and the tanto in the saddle (src/game/AirAssassin.h, Tanto.h). Header only. Run:
#   build/bin/belt_choice_selftest.exe, build/bin/air_assassin_selftest.exe
tsv_selftest(belt_choice_selftest)
tsv_selftest(air_assassin_selftest)
# The air dash (src/game/AirDash.h). Header only. Run: build/bin/air_dash_selftest.exe
tsv_selftest(air_dash_selftest)

# Offline checks for the grab system's core (src/game/Grab.h, docs/GRAB-SYSTEM.md): the hover
# and its hysteresis, the take, the mirror between the hands, and the recorded presses of the
# logs (tests/grab_fixtures.inc, tools/grab_fixtures.py). Header only. Run:
#   build/bin/grab_selftest.exe
add_executable(grab_selftest tests/grab_selftest.cpp)
target_include_directories(grab_selftest PRIVATE src tests)
target_compile_options(grab_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(grab_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the tanto: tanto.txt, which blade a grip takes, its draw and put-away,
# its hits and the assassination's trigger (header only). Run:
#   build/bin/tanto_selftest.exe
add_executable(tanto_selftest tests/tanto_selftest.cpp)
target_include_directories(tanto_selftest PRIVATE src)
target_compile_options(tanto_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(tanto_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the defense events (DefenseEvents.h, docs/DEFENSE-EVENTS.md): the bus, the
# per-weapon rules, the fallback decision, the mod's own counter window and the perfect dodge's
# window shared by the dodge counter and the tanto impale (header only). Run:
#   build/bin/defense_events_selftest.exe
add_executable(defense_events_selftest tests/defense_events_selftest.cpp)
target_include_directories(defense_events_selftest PRIVATE src)
target_compile_options(defense_events_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(defense_events_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for Jin's arms (src/game/JinArms.h, docs/NO-KATANA.md): what each hand holds,
# what he owns, their events, the no_katana mode and each decoupled decision (header only). Run:
#   build/bin/jin_arms_selftest.exe
add_executable(jin_arms_selftest tests/jin_arms_selftest.cpp)
target_include_directories(jin_arms_selftest PRIVATE src)
target_compile_options(jin_arms_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(jin_arms_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the tanto's backstab: tanto.txt's backstab words, the back-cone and
# neck-reach gates, and what it does (header only). Run:
#   build/bin/backstab_selftest.exe
add_executable(backstab_selftest tests/backstab_selftest.cpp)
target_include_directories(backstab_selftest PRIVATE src)
target_compile_options(backstab_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(backstab_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the stab's own animation (StabAnim.h): the kind of stab, the kill reason,
# the game's move asked and tanto.txt's `anim` words (header only). Run:
#   build/bin/stab_anim_selftest.exe
add_executable(stab_anim_selftest tests/stab_anim_selftest.cpp)
target_include_directories(stab_anim_selftest PRIVATE src)
target_compile_options(stab_anim_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(stab_anim_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for how many enemies get a finisher (FinisherShare.h, header only). Run:
#   build/bin/finisher_share_selftest.exe
add_executable(finisher_share_selftest tests/finisher_share_selftest.cpp)
target_include_directories(finisher_share_selftest PRIVATE src)
target_compile_options(finisher_share_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(finisher_share_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the two-hand finishers and the catalogue of the game's paired kills
# (KatanaFinish.h, header only). Run:
#   build/bin/katana_finish_selftest.exe
add_executable(katana_finish_selftest tests/katana_finish_selftest.cpp)
target_include_directories(katana_finish_selftest PRIVATE src)
target_compile_options(katana_finish_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(katana_finish_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for Mushin, the focus (header only). Run:
#   build\bin\mushin_selftest.exe
add_executable(mushin_selftest tests/mushin_selftest.cpp)
target_include_directories(mushin_selftest PRIVATE src)
target_compile_options(mushin_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(mushin_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for Mushin's stance (MushinStance.h, header only, 2026-12-18): Raiken's chamber
# with a weapon held, what never counts (a guard in front, no weapon, a thumb up), the hold and
# the toggle, the try log, mushin.txt's stance words and the Focus's stance. Run:
#   build\bin\mushin_stance_selftest.exe
add_executable(mushin_stance_selftest tests/mushin_stance_selftest.cpp)
target_include_directories(mushin_stance_selftest PRIVATE src)
target_compile_options(mushin_stance_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(mushin_stance_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the arm-swing sprint (ArmSprint.h, header only): the detector on made-up
# arms, the speed mapping, the stick merge, the L3 clicker and the step past the sprint. Run:
#   build\bin\arm_sprint_selftest.exe
add_executable(arm_sprint_selftest tests/arm_sprint_selftest.cpp)
target_include_directories(arm_sprint_selftest PRIVATE src)
target_compile_options(arm_sprint_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(arm_sprint_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for Mushin's Resolve drain and its speed (header only). Run:
#   build\bin\mushin_drain_selftest.exe
add_executable(mushin_drain_selftest tests/mushin_drain_selftest.cpp)
target_include_directories(mushin_drain_selftest PRIVATE src)
target_compile_options(mushin_drain_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(mushin_drain_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for Mushin's gust of the game's wind and the breath (header only). Run:
#   build\bin\mushin_wind_selftest.exe
add_executable(mushin_wind_selftest tests/mushin_wind_selftest.cpp)
target_include_directories(mushin_wind_selftest PRIVATE src)
target_compile_options(mushin_wind_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(mushin_wind_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for Mushin's native locomotion (mushin.txt "locomotion native"): the dt sites'
# bytes against their hooks, the scope's dt, the state machine, the snapshot's restore check and
# the words (header only). Run:
#   build\bin\mushin_loco_selftest.exe
add_executable(mushin_loco_selftest tests/mushin_loco_selftest.cpp)
target_include_directories(mushin_loco_selftest PRIVATE src)
target_compile_options(mushin_loco_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(mushin_loco_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for Mushin's footing in the focus: grip, turn, stop, top, the momentum under
# the top, and mushin.txt's words (header only). Run:
#   build\bin\mushin_grip_selftest.exe
add_executable(mushin_grip_selftest tests/mushin_grip_selftest.cpp)
target_include_directories(mushin_grip_selftest PRIVATE src)
target_compile_options(mushin_grip_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(mushin_grip_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for Mushin and the hand on the hilt: a resting hand never draws or cuts, the
# draw-cut's speed against his body, the rest's log, "hilt escape" (header only).
# Run:
#   build\bin\mushin_hilt_selftest.exe
add_executable(mushin_hilt_selftest tests/mushin_hilt_selftest.cpp)
target_include_directories(mushin_hilt_selftest PRIVATE src)
target_compile_options(mushin_hilt_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(mushin_hilt_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for Mushin's first dash: its longer reach, a group's edge, the stop short of a
# group beyond reach, the long dash's time (header only).
# Run:
#   build\bin\mushin_dash_selftest.exe
add_executable(mushin_dash_selftest tests/mushin_dash_selftest.cpp)
target_include_directories(mushin_dash_selftest PRIVATE src)
target_compile_options(mushin_dash_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(mushin_dash_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the kill effects of Mushin's own dash hit: routed to dismember, gash and the
# death's owner as a firm cut along the dash (header only).
# Run:
#   build\bin\mushin_kill_selftest.exe
add_executable(mushin_kill_selftest tests/mushin_kill_selftest.cpp)
target_include_directories(mushin_kill_selftest PRIVATE src)
target_compile_options(mushin_kill_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(mushin_kill_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for Mushin's chain pace: the first entry, the settle after each strike, a new
# slice from rest, the next target by gaze (header only).
# Run:
#   build\bin\mushin_chain_selftest.exe
add_executable(mushin_chain_selftest tests/mushin_chain_selftest.cpp)
target_include_directories(mushin_chain_selftest PRIVATE src)
target_compile_options(mushin_chain_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(mushin_chain_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for Mushin's storm: mushin.txt's storm and bolts words, the sky's ramps, the
# look and its exact restore, the flashes and the strikes' places (header only). Run:
#   build\bin\mushin_storm_selftest.exe
add_executable(mushin_storm_selftest tests/mushin_storm_selftest.cpp)
target_include_directories(mushin_storm_selftest PRIVATE src)
target_compile_options(mushin_storm_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(mushin_storm_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for sunshine.txt (the Eternal Sunshine switch): its words, the held clock and
# its window, the weather request's steps and the sun override's (header only). Run:
#   build/bin/sunshine_selftest.exe
add_executable(sunshine_selftest tests/sunshine_selftest.cpp)
target_include_directories(sunshine_selftest PRIVATE src)
target_compile_options(sunshine_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(sunshine_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for a long menu press (MenuHold.h: its watch and one line) and the focus guard's
# window messages (FocusKeep.h: what the game never reads in VR) (header only). Run:
#   build/bin/menu_hold_selftest.exe
add_executable(menu_hold_selftest tests/menu_hold_selftest.cpp)
target_include_directories(menu_hold_selftest PRIVATE src)
target_compile_options(menu_hold_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(menu_hold_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the practice yard (PracticeYard.h: the posts, the hold, who may be a dummy,
# the yard's state machine) (header only). Run:
#   build/bin/practice_yard_selftest.exe
add_executable(practice_yard_selftest tests/practice_yard_selftest.cpp)
target_include_directories(practice_yard_selftest PRIVATE src)
target_compile_options(practice_yard_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(practice_yard_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the training yard's lessons and coach (TrainingYard.h: the lessons, their
# wording from the Controls page, the strip's cards, the coach's counts and ticks) (header only). Run:
#   build/bin/training_yard_selftest.exe
add_executable(training_yard_selftest tests/training_yard_selftest.cpp)
target_include_directories(training_yard_selftest PRIVATE src)
target_compile_options(training_yard_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(training_yard_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the spawn system (SpawnSystem.h: factions, admission, the budget, the
# registry's steps, the notes, the death feed) and the Oni groups (OniGroups.h: oni.txt, the
# cadence, the host, the fill) (header only). Run:
#   build/bin/spawn_system_selftest.exe
add_executable(spawn_system_selftest tests/spawn_system_selftest.cpp)
target_include_directories(spawn_system_selftest PRIVATE src)
target_compile_options(spawn_system_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(spawn_system_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the world look's gate (WorldLook.h: closed in the prologue, the title, a
# cutscene and a load, for sunshine.txt and legends_world.txt) (header only). Run:
#   build/bin/world_look_selftest.exe
add_executable(world_look_selftest tests/world_look_selftest.cpp)
target_include_directories(world_look_selftest PRIVATE src)
target_compile_options(world_look_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(world_look_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for legends_world.txt (Legends' world look, docs/LEGENDS-WORLD.md): its words,
# the look's parameter list and how an entry is written to the log (header only). Run:
#   build/bin/legends_world_selftest.exe
add_executable(legends_world_selftest tests/legends_world_selftest.cpp)
target_include_directories(legends_world_selftest PRIVATE src)
target_compile_options(legends_world_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(legends_world_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for Mushin's night: mushin.txt's night words, the sun's ramp round the clock,
# the game's sun override taken and given back exactly, "night dark"'s values (header only). Run:
#   build\bin\mushin_night_selftest.exe
add_executable(mushin_night_selftest tests/mushin_night_selftest.cpp)
target_include_directories(mushin_night_selftest PRIVATE src)
target_compile_options(mushin_night_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(mushin_night_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for Mushin's layers: mushin_layers.txt's table and what each layer does in the
# focus (header only). Run:
#   build\bin\mushin_layers_selftest.exe
add_executable(mushin_layers_selftest tests/mushin_layers_selftest.cpp)
target_include_directories(mushin_layers_selftest PRIVATE src)
target_compile_options(mushin_layers_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(mushin_layers_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the move solve on Jin's clock (MoveSolve.h): its sites' bytes, the callers'
# calls, the decisions (his clock, the gravity branch, the turns, what the old stretch keeps)
# and the probe's sieve. Run:
#   build\bin\move_solve_selftest.exe
add_executable(move_solve_selftest tests/move_solve_selftest.cpp)
target_include_directories(move_solve_selftest PRIVATE src)
target_compile_options(move_solve_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(move_solve_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for Jin's jump on his clock in Mushin's focus (JumpClock.h): its sites' bytes,
# his dt, the jump's clocks moved back, and the jump's height against normal time. Run:
#   build\bin\jump_clock_selftest.exe
add_executable(jump_clock_selftest tests/jump_clock_selftest.cpp)
target_include_directories(jump_clock_selftest PRIVATE src)
target_compile_options(jump_clock_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(jump_clock_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for Kage-Kubi, the tanto's blink and cut (header only). Run:
#   build\bin\kage_kubi_selftest.exe
add_executable(kage_kubi_selftest tests/kage_kubi_selftest.cpp)
target_include_directories(kage_kubi_selftest PRIVATE src)
target_compile_options(kage_kubi_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(kage_kubi_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the right stick click's tap: Chi-Homura, Kage-Kubi or the crouch (header
# only). Run:
#   build\bin\r3_tap_selftest.exe
add_executable(r3_tap_selftest tests/r3_tap_selftest.cpp)
target_include_directories(r3_tap_selftest PRIVATE src)
target_compile_options(r3_tap_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(r3_tap_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the Iai Flash, the draw that is a cut (header only). Run:
#   build\bin\iai_selftest.exe
add_executable(iai_selftest tests/iai_selftest.cpp)
target_include_directories(iai_selftest PRIVATE src)
target_compile_options(iai_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(iai_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the Iai Flash's own look and sound (src/game/IaiFx.h, IaiSynth.h; iai.txt's
# fx, sound, fx_strength, sound_volume): the arc's path over time, the dash's line, the cut and
# its glint, the edge pulse, the keys, the scene's room, the two synthesized sounds.
# Run: build\bin\iai_fx_selftest.exe [--write-wavs <dir>]
tsv_selftest(iai_fx_selftest)

# Offline checks for Chi-Homura, the blade's life-stealing fire (header only). Run:
#   build\bin\chi_homura_selftest.exe
add_executable(chi_homura_selftest tests/chi_homura_selftest.cpp)
target_include_directories(chi_homura_selftest PRIVATE src)
target_compile_options(chi_homura_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(chi_homura_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the effect catalogue, the game's particle systems by name (header only;
# build/housekeeping/captures/EFFECT-CATALOGUE-2026-12-08.md). Run:
#   build\bin\effect_catalogue_selftest.exe
add_executable(effect_catalogue_selftest tests/effect_catalogue_selftest.cpp)
target_include_directories(effect_catalogue_selftest PRIVATE src)
target_compile_options(effect_catalogue_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(effect_catalogue_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the global particle-system index (header only; docs/CHI-HOMURA.md "The
# global scan"). Run:
#   build\bin\psys_index_selftest.exe
add_executable(psys_index_selftest tests/psys_index_selftest.cpp)
target_include_directories(psys_index_selftest PRIVATE src)
target_compile_options(psys_index_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(psys_index_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for Legends enemies in single player (header only; docs/LEGENDS-ENEMIES.md):
# legends_enemies.txt, every swap on the real flags, the chance, the killing blow, the book. Run:
#   build\bin\legends_enemies_selftest.exe
add_executable(legends_enemies_selftest tests/legends_enemies_selftest.cpp)
target_include_directories(legends_enemies_selftest PRIVATE src)
target_compile_options(legends_enemies_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(legends_enemies_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the Legends bridge's probe (src/game/LegendsBridge.h, header only;
# docs/LEGENDS-BRIDGE.md): the name hash, the pack table's search, the patterns, oni.txt's word. Run:
#   build\bin\legends_bridge_selftest.exe
add_executable(legends_bridge_selftest tests/legends_bridge_selftest.cpp)
target_include_directories(legends_bridge_selftest PRIVATE src)
target_compile_options(legends_bridge_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(legends_bridge_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for who is an elite or a boss (src/game/EliteBoss.h, header only): every
# archetype on its real flags, and the charge punch's health cap. Run:
#   build\bin\elite_boss_selftest.exe
add_executable(elite_boss_selftest tests/elite_boss_selftest.cpp)
target_include_directories(elite_boss_selftest PRIVATE src)
target_compile_options(elite_boss_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(elite_boss_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for native stereo by rendering twice per tick (src/game/SyncStereo.h,
# docs/NATIVE-STEREO.md part B; header only): the switch's words, every place's bytes on a made
# image and on the game's exe when it is there, and the camera math (slot 43's product, the
# right eye's offset folded at the left's origin, each eye's off-axis projection). Run:
#   build\bin\sync_stereo_selftest.exe
add_executable(sync_stereo_selftest tests/sync_stereo_selftest.cpp)
target_include_directories(sync_stereo_selftest PRIVATE src)
target_compile_options(sync_stereo_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(sync_stereo_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for native stereo's own buffers and banked values (B12-A; header only): the
# words, the streams' and light buffers' swaps, the view windows, and the places on the pinned
# exe (a moved call or global refused). Run:
#   build\bin\stereo_buffers_selftest.exe
# The frame-aware pose freshness (game/PoseFresh.h), with bout 356's death and respawn replayed.
tsv_selftest(pose_fresh_selftest)
tsv_selftest(stereo_buffers_selftest)

# Offline checks for native stereo's last open items (src/game/StereoFinish.h,
# docs/NATIVE-STEREO.md B12-D; header only): its words, the fog's per-eye ping-pong, the unfolded
# inverse VP for the right eye's fog rays, and the places on the game's exe when it is there
# (refused on a copy with a byte changed). Run:
#   build\bin\stereo_finish_selftest.exe
tsv_selftest(stereo_finish_selftest)
# Offline checks for native stereo's per-tick state the two renders share (src/game/StereoArtifacts.h,
# docs/NATIVE-STEREO.md B13; header only): its words, the frame noise's model and hold rule, and
# the places on the game's exe when it is there (refused on a copy with a byte changed). Run:
#   build\bin\stereo_artifacts_selftest.exe
tsv_selftest(stereo_artifacts_selftest)
# Offline checks for native stereo's narrowed camera cut (src/game/StereoPassCut.h,
# docs/NATIVE-STEREO.md B13-cut; header only): cut_pass='s parsing, the flags and registers a
# hidden reader gets, and every reader's bytes on the game's exe when it is there. Run:
#   build\bin\stereo_pass_cut_selftest.exe
tsv_selftest(stereo_pass_cut_selftest)
# Offline checks for native stereo's right-eye shadow probe (src/game/StereoShadowProbe.h,
# docs/NATIVE-STEREO.md B13-right-radius; header only): shadow_probe=, the comparison of two
# renders' cascades, casters, matrices and proxy items, and the places on the game's exe. Run:
#   build\bin\stereo_shadow_probe_selftest.exe
tsv_selftest(stereo_shadow_probe_selftest)
# The sun's shadow mask probe (src/game/ShadowMaskProbe.h; game_fg.txt mask_probe=1): the places, the
# read-only walk to its resource, the 10 s numbers. With the exe's path, its bytes too.
#   build\bin\shadow_mask_probe_selftest.exe [GhostOfTsushima.exe]
tsv_selftest(shadow_mask_probe_selftest)
# Offline checks for native stereo's shared shadow work (src/game/StereoSharedShadows.h,
# docs/NATIVE-STEREO.md B13-shared-shadows; header only): tile_left=, the skip rule, and the
# shadow tile cache's places on the game's exe when it is there (refused with a byte changed). Run:
#   build\bin\stereo_shared_shadows_selftest.exe
tsv_selftest(stereo_shared_shadows_selftest)
# Offline checks for Ki levels (src/game/KiLevel.h, KiSense.h, docs/KI-LEVELS.md; header only):
# ki_levels.txt, the onryo's level from the gear, an enemy's from his place and class, the
# delta's scales and the perfect-play exemptions, Ki sense and its marks, the drops. Run:
#   build\bin\ki_level_selftest.exe
tsv_selftest(ki_level_selftest)
# Offline checks for LOD flicker (src/game/LodFlicker.h, docs/LOD-FLICKER.md; header only):
# lod_hold= and lod_probe=, the lazy origin, the flip table, the sway tally, and the places on a
# made image and on the game's exe when it is there. Run:
#   build\bin\lod_flicker_selftest.exe
add_executable(lod_flicker_selftest tests/lod_flicker_selftest.cpp)
target_include_directories(lod_flicker_selftest PRIVATE src)
target_compile_options(lod_flicker_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(lod_flicker_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)
# Offline checks for native stereo's workstream B (src/game/StereoGeometry.h, docs/NATIVE-STEREO.md
# B12-B; header only): its words, the sky query's places on a made image and on the game's exe
# when it is there, the fold given back to the sun's quad, each eye's off-axis frustum made from
# slot 43's product, and the tangents an image is shown with. Run:
#   build\bin\stereo_geometry_selftest.exe
add_executable(stereo_geometry_selftest tests/stereo_geometry_selftest.cpp)
target_include_directories(stereo_geometry_selftest PRIVATE src)
target_compile_options(stereo_geometry_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(stereo_geometry_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the game's quick-fire ammo made at a point (Kage-Kubi's smoke bomb; header
# only): the spawn and the fuse followed on this build's bytes and on a moved copy, the plan's
# words, the fuse's time, and the log's verdicts. Run:
#   build\bin\smoke_at_point_selftest.exe
add_executable(smoke_at_point_selftest tests/smoke_at_point_selftest.cpp)
target_include_directories(smoke_at_point_selftest PRIVATE src)
target_compile_options(smoke_at_point_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(smoke_at_point_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for every enemy near Jin, aware or not, and one stab one body (header only). Run:
#   build\bin\all_foes_selftest.exe
add_executable(all_foes_selftest tests/all_foes_selftest.cpp)
target_include_directories(all_foes_selftest PRIVATE src)
target_compile_options(all_foes_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(all_foes_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for enemy sidesteps against VR swings, the pure part (header only). Run:
#   build\bin\enemy_sidestep_selftest.exe
add_executable(enemy_sidestep_selftest tests/enemy_sidestep_selftest.cpp)
target_include_directories(enemy_sidestep_selftest PRIVATE src)
target_compile_options(enemy_sidestep_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(enemy_sidestep_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the challenge, which replaced the scripted standoff (header only). Run:
#   build\bin\challenge_selftest.exe
add_executable(challenge_selftest tests/challenge_selftest.cpp)
target_include_directories(challenge_selftest PRIVATE src)
target_compile_options(challenge_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(challenge_selftest PROPERTIES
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

# Offline checks for the near plane of the mod's views (header only). Run:
#   build\bin\view_near_selftest.exe
add_executable(view_near_selftest tests/view_near_selftest.cpp)
target_include_directories(view_near_selftest PRIVATE src)
target_compile_options(view_near_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(view_near_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the eye anchor: the camera's one resolver (header only). Run:
#   build\bin\eye_anchor_selftest.exe
add_executable(eye_anchor_selftest tests/eye_anchor_selftest.cpp)
target_include_directories(eye_anchor_selftest PRIVATE src)
target_compile_options(eye_anchor_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(eye_anchor_selftest PROPERTIES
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

# Offline checks for the sword on a roof's ridge (ridge_draw.txt, header only). Run:
#   build\bin\ridge_draw_selftest.exe
add_executable(ridge_draw_selftest tests/ridge_draw_selftest.cpp)
target_include_directories(ridge_draw_selftest PRIVATE src)
target_compile_options(ridge_draw_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(ridge_draw_selftest PROPERTIES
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

# Offline checks for a weapon let go of as a rigid body (weapon_physics.txt). Run:
#   build\bin\weapon_physics_selftest.exe
add_executable(weapon_physics_selftest tests/weapon_physics_selftest.cpp)
target_include_directories(weapon_physics_selftest PRIVATE src)
target_compile_options(weapon_physics_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(weapon_physics_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for room scale. Run:
#   build\bin\room_follow_selftest.exe
add_executable(room_follow_selftest tests/room_follow_selftest.cpp)
target_include_directories(room_follow_selftest PRIVATE src)
target_compile_options(room_follow_selftest PRIVATE /permissive- /utf-8 /W3)
target_compile_definitions(room_follow_selftest PRIVATE _CRT_SECURE_NO_WARNINGS)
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

# Offline checks for what the drawn katana's rays stop at (blade_layers.txt). Run:
#   build\bin\blade_layers_selftest.exe
add_executable(blade_layers_selftest tests/blade_layers_selftest.cpp)
target_include_directories(blade_layers_selftest PRIVATE src)
target_compile_options(blade_layers_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(blade_layers_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the drawn katana that stops at Jin's own body (no_sword_body.txt). Run:
#   build\bin\sword_body_selftest.exe
add_executable(sword_body_selftest tests/sword_body_selftest.cpp)
target_include_directories(sword_body_selftest PRIVATE src)
target_compile_options(sword_body_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(sword_body_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the scabbard and the tanto's sheath as physical things and weapons
# (Scabbard.h, scabbard.txt). Run:
#   build\bin\scabbard_selftest.exe
add_executable(scabbard_selftest tests/scabbard_selftest.cpp)
target_include_directories(scabbard_selftest PRIVATE src)
target_compile_options(scabbard_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(scabbard_selftest PROPERTIES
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

# Offline checks for wiping the blade with the left hand (blade_wipe.txt). Run:
#   build\bin\blade_wipe_selftest.exe
add_executable(blade_wipe_selftest tests/blade_wipe_selftest.cpp)
target_include_directories(blade_wipe_selftest PRIVATE src)
target_compile_options(blade_wipe_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(blade_wipe_selftest PROPERTIES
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
tsv_selftest(swing_selftest)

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

# Offline checks for the combat arbiter: what is in the hands, who has Jin's body (a pair's
# limit, the break-out, the cooldown), each swing's line and the 'body:' trace (header only).
# Run:
#   build\bin\combat_arbiter_selftest.exe
add_executable(combat_arbiter_selftest tests/combat_arbiter_selftest.cpp)
target_include_directories(combat_arbiter_selftest PRIVATE src)
target_compile_options(combat_arbiter_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(combat_arbiter_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for an enemy playing his own reaction (src/game/EnemyReaction.h): the first
# segment of the timing sequence, who may play, the switches and the gap per enemy. Run:
#   build\bin\enemy_reaction_selftest.exe
add_executable(enemy_reaction_selftest tests/enemy_reaction_selftest.cpp)
target_include_directories(enemy_reaction_selftest PRIVATE src)
target_compile_options(enemy_reaction_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(enemy_reaction_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the sparks of a block, drawn on the software device. Run:
#   build\bin\sparks_selftest.exe
add_executable(sparks_selftest tests/sparks_selftest.cpp src/render/Sparks.cpp src/render/FxDepth.cpp src/render/ShaderSet.cpp)
target_include_directories(sparks_selftest PRIVATE src "${TSV_SHADER_GEN}")
add_dependencies(sparks_selftest tsv_shaders)
target_compile_definitions(sparks_selftest PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX=)
target_compile_options(sparks_selftest PRIVATE /permissive- /utf-8 /W3)
target_link_libraries(sparks_selftest PRIVATE d3d12 d3dcompiler dxgi)
set_target_properties(sparks_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for Chi-Homura's own fire (FlameMath.h), drawn on the software device. Run:
#   build\bin\flame_selftest.exe
add_executable(flame_selftest tests/flame_selftest.cpp src/render/Flame.cpp src/render/FxDepth.cpp src/render/ShaderSet.cpp)
target_include_directories(flame_selftest PRIVATE src "${TSV_SHADER_GEN}")
add_dependencies(flame_selftest tsv_shaders)
target_compile_definitions(flame_selftest PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX=)
target_compile_options(flame_selftest PRIVATE /permissive- /utf-8 /W3)
target_link_libraries(flame_selftest PRIVATE d3d12 d3dcompiler dxgi)
set_target_properties(flame_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks that Kanashibari's Shura realm draws (src/render/Realm.cpp, shaders/realm.hlsl) on
# the software device: the ink, the red, the dimmed forearm, a crow, the depth's cut. Run:
#   build\bin\realm_selftest.exe
add_executable(realm_selftest tests/realm_selftest.cpp src/render/Realm.cpp src/render/ShaderSet.cpp)
target_include_directories(realm_selftest PRIVATE src "${TSV_SHADER_GEN}")
add_dependencies(realm_selftest tsv_shaders)
target_compile_definitions(realm_selftest PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX=)
target_compile_options(realm_selftest PRIVATE /permissive- /utf-8 /W3)
target_link_libraries(realm_selftest PRIVATE d3d12 d3dcompiler dxgi)
set_target_properties(realm_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the comfort options (src/xr/Comfort.h: turn_mode.txt's snap turn and
# comfort_vignette.txt's vignette), and the vignette drawn on the software device. Run:
#   build\bin\comfort_selftest.exe
add_executable(comfort_selftest tests/comfort_selftest.cpp src/render/Vignette.cpp src/render/ShaderSet.cpp)
target_include_directories(comfort_selftest PRIVATE src "${TSV_SHADER_GEN}")
add_dependencies(comfort_selftest tsv_shaders)
target_compile_definitions(comfort_selftest PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX=)
target_compile_options(comfort_selftest PRIVATE /permissive- /utf-8 /W3)
target_link_libraries(comfort_selftest PRIVATE d3d12 d3dcompiler dxgi)
set_target_properties(comfort_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the peripheral cues (src/xr/PeripheralCues.h, docs/HUD-PERIPHERAL-CUES.md:
# peripheral_cues.txt, the way to turn, each kind's timings, the hit from the health's drop, the
# merge), and the vignette's shader drawing them on the software device. --write-previews <dir>
# draws a PNG of each cue. Run:
#   build\bin\peripheral_cues_selftest.exe
add_executable(peripheral_cues_selftest tests/peripheral_cues_selftest.cpp src/render/Vignette.cpp src/render/ShaderSet.cpp)
target_include_directories(peripheral_cues_selftest PRIVATE src "${TSV_SHADER_GEN}")
add_dependencies(peripheral_cues_selftest tsv_shaders)
target_compile_definitions(peripheral_cues_selftest PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX=)
target_compile_options(peripheral_cues_selftest PRIVATE /permissive- /utf-8 /W3)
target_link_libraries(peripheral_cues_selftest PRIVATE d3d12 d3dcompiler dxgi)
set_target_properties(peripheral_cues_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the "entered combat" rework (docs/COMBAT-ENTRY-FX.md), header only: the
# combat sting (src/xr/CombatFx.h: combat_fx.txt, the pulse's course, one pulse per fight, the
# bow's flag, its ring) and the probe's pure part (src/game/CombatFxProbe.h). Run:
#   build\bin\combat_fx_selftest.exe
add_executable(combat_fx_selftest tests/combat_fx_selftest.cpp)
target_include_directories(combat_fx_selftest PRIVATE src)
target_compile_options(combat_fx_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(combat_fx_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the game's fight-start blur held at 0 (src/game/FightBlur.h, header only:
# when it is held, the write, the runs' log, the watch around a fight's start). Run:
#   build\bin\fight_blur_selftest.exe
add_executable(fight_blur_selftest tests/fight_blur_selftest.cpp)
target_include_directories(fight_blur_selftest PRIVATE src)
target_compile_options(fight_blur_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(fight_blur_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the controller overlay (src/render/ControllerOverlay.h, header only: its
# packing, layout and fills), and the overlay drawn on the software device as the shader draws
# it. With a path, it also writes the drawn 1920 x 1080 image there as a .bmp. Run:
#   build\bin\controller_overlay_selftest.exe [preview.bmp]
add_executable(controller_overlay_selftest tests/controller_overlay_selftest.cpp
               src/render/ControllerPainter.cpp src/render/ShaderSet.cpp)
target_include_directories(controller_overlay_selftest PRIVATE src "${TSV_SHADER_GEN}")
add_dependencies(controller_overlay_selftest tsv_shaders)
target_compile_definitions(controller_overlay_selftest PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX=)
target_compile_options(controller_overlay_selftest PRIVATE /permissive- /utf-8 /W3)
target_link_libraries(controller_overlay_selftest PRIVATE d3d12 d3dcompiler dxgi)
set_target_properties(controller_overlay_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the close latch (src/platform/ExitGuard.h). Run:
#   build\bin\exit_guard_selftest.exe
add_executable(exit_guard_selftest tests/exit_guard_selftest.cpp)
target_include_directories(exit_guard_selftest PRIVATE src)
target_compile_options(exit_guard_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(exit_guard_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for physical blocks. Run:
#   build\bin\block_selftest.exe
tsv_selftest(block_selftest)

# Offline checks for magnetic blocks (src/game/MagneticBlock.h: the capture test, the pull, the
# push, the chip, physical_blocks.txt's words). Run: build\bin\magnetic_block_selftest.exe
tsv_selftest(magnetic_block_selftest)

# Offline checks for the attack cooldown after a block (src/game/BlockCooldown.h, real_hits.txt
# block_cooldown). Run: build\bin\block_cooldown_selftest.exe
tsv_selftest(block_cooldown_selftest)

# Offline checks for the shield bash (src/game/ShieldBash.h, enemy_weapons.txt shield_bash_*): the
# grade by speed, the face-toward-target test, the stroke, the launch, the counter and the block
# cooldown. Run: build\bin\shield_bash_selftest.exe
tsv_selftest(shield_bash_selftest)

# Offline checks for a held shield's sounds (src/game/ShieldSound.h, shield_sounds.txt; ShieldSynth.h):
# the cues' hashes, which of the katana's are dropped and when, the words and the synthesized thuds.
# Run: build\bin\shield_sound_selftest.exe [--write-wavs <dir>]
tsv_selftest(shield_sound_selftest)

# Offline checks for the perfect dodge's window, widened (src/game/DodgeWindow.h,
# docs/DODGE-WINDOW.md). Run: build\bin\dodge_window_selftest.exe
tsv_selftest(dodge_window_selftest)

# Offline checks for the katana's own counter after a perfect parry the game did not honour
# (src/game/ParryCounter.h). Run: build\bin\parry_counter_selftest.exe
tsv_selftest(parry_counter_selftest)

# Offline checks for Jin's down (src/game/JinDown.h): downed lets go of his weapons and stops the
# mod's guard, as his death. Run: build\bin\jin_down_selftest.exe
tsv_selftest(jin_down_selftest)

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
#   build\bin\recoil_selftest.exe
add_executable(recoil_selftest tests/recoil_selftest.cpp)
target_include_directories(recoil_selftest PRIVATE src)
target_compile_options(recoil_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(recoil_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the one haptics policy (src/xr/Haptics.h, docs/HAPTICS.md). Run:
#   build\bin\haptics_selftest.exe
add_executable(haptics_selftest tests/haptics_selftest.cpp)
target_include_directories(haptics_selftest PRIVATE src)
target_compile_options(haptics_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(haptics_selftest PROPERTIES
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

# Offline checks for no_glints.txt and attack_tell.txt (NoGlints.h): the switches, the
# refused fire, the red/blue choice and the tell's patterns. Run:
#   build\bin\no_glints_selftest.exe
add_executable(no_glints_selftest tests/no_glints_selftest.cpp)
target_include_directories(no_glints_selftest PRIVATE src)
target_compile_options(no_glints_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(no_glints_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for infinite_resolve.txt: what the Resolve setter's hook stores, the top-up,
# and the checked bytes. Run:
#   build\bin\infinite_resolve_selftest.exe
add_executable(infinite_resolve_selftest tests/infinite_resolve_selftest.cpp)
target_include_directories(infinite_resolve_selftest PRIVATE src)
target_compile_options(infinite_resolve_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(infinite_resolve_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for Jin's gadget counts: the path from the game's own count getter on this
# build's bytes and a moved copy, unknown means shown, and when the counts are logged. Run:
#   build\bin\gadget_counts_selftest.exe
add_executable(gadget_counts_selftest tests/gadget_counts_selftest.cpp)
target_include_directories(gadget_counts_selftest PRIVATE src)
target_compile_options(gadget_counts_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(gadget_counts_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the scabbard's highlight, drawn on the software device. Run:
#   build\bin\highlight_selftest.exe
add_executable(highlight_selftest tests/highlight_selftest.cpp src/render/Highlight.cpp src/render/ShaderSet.cpp)
target_include_directories(highlight_selftest PRIVATE src "${TSV_SHADER_GEN}")
add_dependencies(highlight_selftest tsv_shaders)
# The highlight's earlier form (tests/shaders/highlight_loop.hlsl), only for this test: the
# straight form the mod draws with has to draw the same pixels, as DXIL and as DXBC.
set(TSV_LOOP_SOURCE "${CMAKE_SOURCE_DIR}/tests/shaders/highlight_loop.hlsl")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${TSV_LOOP_SOURCE}")
file(READ "${TSV_LOOP_SOURCE}" TSV_LOOP_TEXT)
file(WRITE "${TSV_SHADER_GEN}/highlight_loop_hlsl.h"
     "static const char kHlsl_highlight_loop[] = R\"tsvhlsl(${TSV_LOOP_TEXT})tsvhlsl\";\n")
if(TSV_DXC)
    set(TSV_LOOP_OUTPUTS "")
    foreach(stage vs ps)
        if(stage STREQUAL "vs")
            set(entry VSMain)
        else()
            set(entry PSMain)
        endif()
        set(out "${TSV_SHADER_GEN}/highlight_loop_${stage}.h")
        add_custom_command(OUTPUT "${out}"
            COMMAND "${TSV_DXC}" -nologo -T ${stage}_6_0 -E ${entry} -O3
                    -Vn kDxil_highlight_loop_${stage} -Fh "${out}" "${TSV_LOOP_SOURCE}"
            DEPENDS "${TSV_LOOP_SOURCE}"
            COMMENT "dxc highlight_loop ${stage}_6_0 (highlight_selftest)"
            VERBATIM)
        list(APPEND TSV_LOOP_OUTPUTS "${out}")
    endforeach()
    add_custom_target(tsv_test_shaders DEPENDS ${TSV_LOOP_OUTPUTS})
    add_dependencies(highlight_selftest tsv_test_shaders)
    set_source_files_properties(tests/highlight_selftest.cpp PROPERTIES OBJECT_DEPENDS "${TSV_LOOP_OUTPUTS}")
    target_compile_definitions(highlight_selftest PRIVATE TSV_LOOP_DXIL=1)
endif()
target_compile_definitions(highlight_selftest PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX=)
target_compile_options(highlight_selftest PRIVATE /permissive- /utf-8 /W3)
target_link_libraries(highlight_selftest PRIVATE d3d12 d3dcompiler dxgi)
set_target_properties(highlight_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the torso gadgets' meshes, drawn on the software device. Run:
#   build\bin\gadget_mesh_selftest.exe
# With --render <gadget_models.bin> <out.png> it draws a models file to a PNG (WIC).
add_executable(gadget_mesh_selftest tests/gadget_mesh_selftest.cpp src/render/GadgetMesh.cpp src/render/ShaderSet.cpp)
target_include_directories(gadget_mesh_selftest PRIVATE src "${TSV_SHADER_GEN}")
add_dependencies(gadget_mesh_selftest tsv_shaders)
target_compile_definitions(gadget_mesh_selftest PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX=)
target_compile_options(gadget_mesh_selftest PRIVATE /permissive- /utf-8 /W3)
target_link_libraries(gadget_mesh_selftest PRIVATE d3d12 d3dcompiler dxgi ole32 windowscodecs)
set_target_properties(gadget_mesh_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the game's depth (render/GameDepth.h, render/GameDepthCopy.h,
# docs/GAME-DEPTH-PLAN.md): the projection's math, the copy of a depth plane of the game's format,
# and the gadget meshes hidden behind it, on the software device. Run:
#   build\bin\game_depth_selftest.exe          (TSV_D3D12_DEBUG=1: with the debug layer)
add_executable(game_depth_selftest tests/game_depth_selftest.cpp src/render/GameDepthCopy.cpp
               src/render/GadgetMesh.cpp src/render/ShaderSet.cpp)
target_include_directories(game_depth_selftest PRIVATE src "${TSV_SHADER_GEN}")
add_dependencies(game_depth_selftest tsv_shaders)
target_compile_definitions(game_depth_selftest PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX=)
target_compile_options(game_depth_selftest PRIVATE /permissive- /utf-8 /W3)
target_link_libraries(game_depth_selftest PRIVATE d3d12 d3dcompiler dxgi ole32)
set_target_properties(game_depth_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for native stereo by depth reprojection (render/NativeStereo.h,
# render/StereoReproject.h, shaders/stereo_reproject.hlsl, docs/NATIVE-STEREO.md): the switch's text,
# the warp's math, and both eyes drawn from a middle view and its depth on the software device. Run:
#   build\bin\stereo_reproject_selftest.exe          (TSV_D3D12_DEBUG=1: with the debug layer)
add_executable(stereo_reproject_selftest tests/stereo_reproject_selftest.cpp
               src/render/StereoReproject.cpp src/render/ShaderSet.cpp)
target_include_directories(stereo_reproject_selftest PRIVATE src "${TSV_SHADER_GEN}")
add_dependencies(stereo_reproject_selftest tsv_shaders)
target_compile_definitions(stereo_reproject_selftest PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX=)
target_compile_options(stereo_reproject_selftest PRIVATE /permissive- /utf-8 /W3)
target_link_libraries(stereo_reproject_selftest PRIVATE d3d12 d3dcompiler dxgi)
set_target_properties(stereo_reproject_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for dismemberment (header only; with the game's exe, its code). Run:
#   build\bin\dismember_selftest.exe
add_executable(dismember_selftest tests/dismember_selftest.cpp)
target_include_directories(dismember_selftest PRIVATE src)
target_compile_options(dismember_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(dismember_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the severed head (header only: the flight, the block, the words). Run:
#   build\bin\decap_selftest.exe
add_executable(decap_selftest tests/decap_selftest.cpp)
target_include_directories(decap_selftest PRIVATE src)
target_compile_options(decap_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(decap_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for deaths before a ragdoll (header only; with the game's exe, DROP_GADGET's
# bytes). Run: build/bin/death_probe_selftest.exe [the game exe]
add_executable(death_probe_selftest tests/death_probe_selftest.cpp)
target_include_directories(death_probe_selftest PRIVATE src)
target_compile_options(death_probe_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(death_probe_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# What takes a dead person out of the game's world (src/game/CorpseProbe.h, docs/CORPSE-LIFETIME.md):
# the words, why he stays, what changed first, who took him, when a line is due; with the game's exe,
# the bytes the offsets were read from.
#   build\bin\corpse_probe_selftest.exe [the game exe]
tsv_selftest(corpse_probe_selftest)
target_compile_definitions(corpse_probe_selftest PRIVATE _CRT_SECURE_NO_WARNINGS)

# Offline checks for the ragdoll's core (header only: the XPBD solver, the rig maps, the pose
# reader; docs/RAGDOLL.md B2). Run: build/bin/ragdoll_selftest.exe
add_executable(ragdoll_selftest tests/ragdoll_selftest.cpp)
target_include_directories(ragdoll_selftest PRIVATE src)
target_compile_options(ragdoll_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(ragdoll_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the ragdoll's game side (header only: ragdoll.txt, the gates, the rig's
# tree and owners, the write's role moves, the clock, the ground grid, the write check;
# docs/RAGDOLL.md B3). Run: build/bin/ragdoll_drive_selftest.exe
add_executable(ragdoll_drive_selftest tests/ragdoll_drive_selftest.cpp)
target_include_directories(ragdoll_drive_selftest PRIVATE src)
target_compile_options(ragdoll_drive_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(ragdoll_drive_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the ragdoll after death (header only: the dramatic death's kick, the live corpses'
# budget and waits, the touches, the wake rule, the corpse's cut; docs/RAGDOLL.md "Alive after death").
# Run: build/bin/ragdoll_alive_selftest.exe
add_executable(ragdoll_alive_selftest tests/ragdoll_alive_selftest.cpp)
target_include_directories(ragdoll_alive_selftest PRIVATE src)
target_compile_options(ragdoll_alive_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(ragdoll_alive_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the shaped deaths (header only: the blow read, the act chosen, every act through the
# ragdoll's solver; docs/OWN-KILLS.md stage 1, not wired in). Run: build/bin/kill_shape_selftest.exe
add_executable(kill_shape_selftest tests/kill_shape_selftest.cpp)
target_include_directories(kill_shape_selftest PRIVATE src)
target_compile_options(kill_shape_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(kill_shape_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for a body cut into pieces (header only: the solids, the cut, the pieces' motion and rest, the
# stroke read from the blade's images; docs/BODY-PIECES.md, not wired in). Run: build/bin/body_pieces_selftest.exe
tsv_selftest(body_pieces_selftest)

# A killed man sliced again and again: the rules that join the pieces, the mesh cutter and the draw
# (src/game/SliceKill.h, docs/MESH-SLICING.md stage R2). Run: build/bin/slice_kill_selftest.exe
tsv_selftest(slice_kill_selftest)

# Offline checks for a hit on a corpse (header only: corpse_hits.txt, the slash and strike test, the
# kick, the hand's pulse, the game's cues; src/game/CorpseHit.h). Run: build/bin/corpse_hit_selftest.exe
add_executable(corpse_hit_selftest tests/corpse_hit_selftest.cpp)
target_include_directories(corpse_hit_selftest PRIVATE src)
target_compile_options(corpse_hit_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(corpse_hit_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for hit reactions, stage 1 (header only: hit_react.txt, the strength's soft knee,
# the spring on the world clock, the head block's turn and guards, the by-name block check, the
# stacking cap, the write check; docs/HIT-REACTIONS.md). Run: build/bin/hit_react_selftest.exe
add_executable(hit_react_selftest tests/hit_react_selftest.cpp)
target_include_directories(hit_react_selftest PRIVATE src)
target_compile_options(hit_react_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(hit_react_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the downed and the suffering (header only: Suffering.h; docs/RAGDOLL.md "Downed
# is not dead"). Run: build/bin/suffering_selftest.exe
add_executable(suffering_selftest tests/suffering_selftest.cpp)
target_include_directories(suffering_selftest PRIVATE src)
target_compile_options(suffering_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(suffering_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the live ragdoll (header only: LiveRagdoll.h's envelope, tuning, punch
# impulse and start; a living man punched in the head; the solver's local frame; the parent
# table from raw bytes; ragdoll.txt `live`; docs/LIVE-RAGDOLL.md). Run:
#   build/bin/live_ragdoll_selftest.exe
add_executable(live_ragdoll_selftest tests/live_ragdoll_selftest.cpp)
target_include_directories(live_ragdoll_selftest PRIVATE src)
target_compile_options(live_ragdoll_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(live_ragdoll_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for taking a dead enemy's sword (header only: ForeignWeapon.h, enemy weapons
# E3: the def from its type and box, the grips, the take's states, the rules while it is held,
# the writes' maths). Run: build/bin/foreign_weapon_selftest.exe
add_executable(foreign_weapon_selftest tests/foreign_weapon_selftest.cpp)
target_include_directories(foreign_weapon_selftest PRIVATE src)
target_compile_options(foreign_weapon_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(foreign_weapon_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the game's types of carried things (header only: WeaponTypes.h, the one
# table of the exe's 80 names, and everyone who asks it; docs/MORE-WEAPONS.md P0).
# Run: build/bin/weapon_types_selftest.exe
add_executable(weapon_types_selftest tests/weapon_types_selftest.cpp)
target_include_directories(weapon_types_selftest PRIVATE src)
target_compile_options(weapon_types_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(weapon_types_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the enemy weapons' probe (header only: enemy_weapons.txt, the types and
# classes, the game's grip maths, a weapon's life, the pull's item; ENEMY-WEAPONS research E0).
# Run: build/bin/enemy_weapon_probe_selftest.exe
add_executable(enemy_weapon_probe_selftest tests/enemy_weapon_probe_selftest.cpp)
target_include_directories(enemy_weapon_probe_selftest PRIVATE src)
target_compile_options(enemy_weapon_probe_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(enemy_weapon_probe_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for more blood (header only; with the game's exe, its code). Run:
#   build\bin\blood_selftest.exe
add_executable(blood_selftest tests/blood_selftest.cpp)
target_include_directories(blood_selftest PRIVATE src)
target_compile_options(blood_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(blood_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for Jin's hair, mask and helmet in the view only (header only; with the
# game's exe, its code). Run:
#   build\bin\headwear_selftest.exe
add_executable(headwear_selftest tests/headwear_selftest.cpp)
target_include_directories(headwear_selftest PRIVATE src)
target_compile_options(headwear_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(headwear_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for other people's bodies against the view (head_view.txt bodies; header only:
# src/game/BodyView.h). Run:
#   build\bin\body_view_selftest.exe
add_executable(body_view_selftest tests/body_view_selftest.cpp)
target_include_directories(body_view_selftest PRIVATE src)
target_compile_options(body_view_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(body_view_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the bow on the back, out of the view with the head (head_view.txt bow; header
# only: src/game/BowView.h). Run:
#   build\bin\bow_view_selftest.exe
add_executable(bow_view_selftest tests/bow_view_selftest.cpp)
target_include_directories(bow_view_selftest PRIVATE src)
target_compile_options(bow_view_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(bow_view_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the view's follow of Jin's turn in the game's kill moves (head_view.txt
# move_follow; header only: src/game/MoveFollow.h). Run:
#   build\bin\move_follow_selftest.exe
add_executable(move_follow_selftest tests/move_follow_selftest.cpp)
target_include_directories(move_follow_selftest PRIVATE src)
target_compile_options(move_follow_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(move_follow_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for Jin's head on the camera (head_view.txt follow; header only). Run:
#   build\bin\head_follow_selftest.exe
add_executable(head_follow_selftest tests/head_follow_selftest.cpp)
target_include_directories(head_follow_selftest PRIVATE src)
target_compile_options(head_follow_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(head_follow_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for sword gashes (header only; with the game's exe, its code). Run:
#   build\bin\gash_selftest.exe
add_executable(gash_selftest tests/gash_selftest.cpp)
target_include_directories(gash_selftest PRIVATE src)
target_compile_options(gash_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(gash_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for hits to kill (header only). Run:
#   build\bin\hits_to_kill_selftest.exe
add_executable(hits_to_kill_selftest tests/hits_to_kill_selftest.cpp)
target_include_directories(hits_to_kill_selftest PRIVATE src)
target_compile_options(hits_to_kill_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(hits_to_kill_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for damage by power and body part (header only). Run:
#   build\bin\damage_power_selftest.exe
add_executable(damage_power_selftest tests/damage_power_selftest.cpp)
target_include_directories(damage_power_selftest PRIVATE src)
target_compile_options(damage_power_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(damage_power_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for heavy swings (header only). Run:
#   build\bin\heavy_swing_selftest.exe
add_executable(heavy_swing_selftest tests/heavy_swing_selftest.cpp)
target_include_directories(heavy_swing_selftest PRIVATE src)
target_compile_options(heavy_swing_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(heavy_swing_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the give: the enemy's struck bone goes with the blow (header only: whose joint is
# it, each zone, the still feet, the bones' lengths; docs/HIT-REACTIONS.md). Run:
#   build\bin\bone_give_selftest.exe
add_executable(bone_give_selftest tests/bone_give_selftest.cpp)
target_include_directories(bone_give_selftest PRIVATE src)
target_compile_options(bone_give_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(bone_give_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the drawn blade in an enemy's body (header only: BladeBody.h, docs/BLADE-IN-BODY.md):
# swings across a standing man, stabs, presses, the limits. Run: build/bin/blade_body_selftest.exe
add_executable(blade_body_selftest tests/blade_body_selftest.cpp)
target_include_directories(blade_body_selftest PRIVATE src)
target_compile_options(blade_body_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(blade_body_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for guards that wear, react and break (header only). Run:
#   build\bin\guard_stagger_selftest.exe
add_executable(guard_stagger_selftest tests/guard_stagger_selftest.cpp)
target_include_directories(guard_stagger_selftest PRIVATE src)
target_compile_options(guard_stagger_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(guard_stagger_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for enemies deciding to defend against real hits (header only). Run:
#   build\bin\enemy_defend_selftest.exe
add_executable(enemy_defend_selftest tests/enemy_defend_selftest.cpp)
target_include_directories(enemy_defend_selftest PRIVATE src)
target_compile_options(enemy_defend_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(enemy_defend_selftest PROPERTIES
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

# Offline checks for grass touch's shapes and their packing (header only). Run:
#   build\bin\grass_touch_selftest.exe
add_executable(grass_touch_selftest tests/grass_touch_selftest.cpp)
target_include_directories(grass_touch_selftest PRIVATE src)
target_compile_options(grass_touch_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(grass_touch_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for Raiken's stance, its settings and its dash target (header only). Run:
#   build\bin\raiken_selftest.exe
add_executable(raiken_selftest tests/raiken_selftest.cpp)
target_include_directories(raiken_selftest PRIVATE src)
target_compile_options(raiken_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(raiken_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for Ibuki's pose, its settings, its breath's rule and its wind pulse (header
# only). Run:
#   build\bin\ibuki_selftest.exe
add_executable(ibuki_selftest tests/ibuki_selftest.cpp)
target_include_directories(ibuki_selftest PRIVATE src)
target_compile_options(ibuki_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(ibuki_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the foliage layers (header only). Run:
#   build\bin\foliage_layers_selftest.exe
add_executable(foliage_layers_selftest tests/foliage_layers_selftest.cpp)
target_include_directories(foliage_layers_selftest PRIVATE src)
target_compile_options(foliage_layers_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(foliage_layers_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the riding tune and the grass tile census (header only). Run:
#   build\bin\ride_foliage_selftest.exe
add_executable(ride_foliage_selftest tests/ride_foliage_selftest.cpp)
target_include_directories(ride_foliage_selftest PRIVATE src)
target_compile_options(ride_foliage_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(ride_foliage_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for steady render (header only). Run:
#   build\bin\steady_render_selftest.exe
add_executable(steady_render_selftest tests/steady_render_selftest.cpp)
target_include_directories(steady_render_selftest PRIVATE src)
target_compile_options(steady_render_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(steady_render_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for upscale.txt (render/Upscale.h, render/FfxApi.h, shaders/xr_blit_sharp.hlsl,
# docs/UPSCALE.md): the words, RCAS, the advice, the FidelityFX layouts, and the sharpened blit
# drawn on the software device (DXIL and DXBC) against the CPU. Run:
#   build\bin\upscale_selftest.exe
add_executable(upscale_selftest tests/upscale_selftest.cpp src/render/ShaderSet.cpp)
target_include_directories(upscale_selftest PRIVATE src "${TSV_SHADER_GEN}")
add_dependencies(upscale_selftest tsv_shaders)
target_compile_definitions(upscale_selftest PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX=)
target_compile_options(upscale_selftest PRIVATE /permissive- /utf-8 /W3)
target_link_libraries(upscale_selftest PRIVATE d3d12 d3dcompiler dxgi)
set_target_properties(upscale_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# XeSS and DLSS per eye: the pure parts (src/render/PerEyeUpscale.h; docs/XESS-DLSS-RESEARCH.md):
#   build\bin\pereye_upscale_selftest.exe
add_executable(pereye_upscale_selftest tests/pereye_upscale_selftest.cpp)
target_include_directories(pereye_upscale_selftest PRIVATE src)
target_compile_options(pereye_upscale_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(pereye_upscale_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the VR UI window (ui_window.txt, src/xr/UiWindow.h, src/render/UiTexture.h,
# shaders/ui_window.hlsl): the modes, the placement, the recenter, and the shader on the software
# device (DXIL and DXBC). Run:
#   build\bin\ui_window_selftest.exe
add_executable(ui_window_selftest tests/ui_window_selftest.cpp src/render/ShaderSet.cpp)
target_include_directories(ui_window_selftest PRIVATE src "${TSV_SHADER_GEN}")
add_dependencies(ui_window_selftest tsv_shaders)
target_compile_definitions(ui_window_selftest PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX= _CRT_SECURE_NO_WARNINGS)
target_compile_options(ui_window_selftest PRIVATE /permissive- /utf-8 /W3)
target_link_libraries(ui_window_selftest PRIVATE d3d12 d3dcompiler dxgi)
set_target_properties(ui_window_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for resolution.txt (render/HeadsetResolution.h, docs/HEADSET-RESOLUTION.md):
# the words, the eyes' frustum, the share of each eye's pixels, the sizes, the headset table.
# Header only. Run:
#   build/bin/headset_resolution_selftest.exe
add_executable(headset_resolution_selftest tests/headset_resolution_selftest.cpp)
target_include_directories(headset_resolution_selftest PRIVATE src)
target_compile_options(headset_resolution_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(headset_resolution_selftest PROPERTIES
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

# Offline checks for the rescue during Jin's kills, more_attackers.txt words (header only). Run:
#   build\bin\rescue_selftest.exe
add_executable(rescue_selftest tests/rescue_selftest.cpp)
target_include_directories(rescue_selftest PRIVATE src)
target_compile_options(rescue_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(rescue_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the brutes' press and the dodge shares by kind (header only, BrutePress.h). Run:
#   build\bin\brute_press_selftest.exe
add_executable(brute_press_selftest tests/brute_press_selftest.cpp)
target_include_directories(brute_press_selftest PRIVATE src)
target_compile_options(brute_press_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(brute_press_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the lock break: a strike on the samurai in a kill move breaks it (header
# only, LockBreak.h). Run:
#   build\bin\lock_break_selftest.exe
add_executable(lock_break_selftest tests/lock_break_selftest.cpp)
target_include_directories(lock_break_selftest PRIVATE src)
target_compile_options(lock_break_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(lock_break_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for more enemies in story battles, intro_horde.txt (header only). Run:
#   build\bin\intro_horde_selftest.exe
add_executable(intro_horde_selftest tests/intro_horde_selftest.cpp)
target_include_directories(intro_horde_selftest PRIVATE src)
target_compile_options(intro_horde_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(intro_horde_selftest PROPERTIES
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

# Offline checks for the intent layer and the crouch end to end (header only). Run:
#   build\bin\intents_selftest.exe
add_executable(intents_selftest tests/intents_selftest.cpp)
target_include_directories(intents_selftest PRIVATE src)
target_compile_options(intents_selftest PRIVATE /permissive- /utf-8 /W3)
target_compile_definitions(intents_selftest PRIVATE _CRT_SECURE_NO_WARNINGS)
set_target_properties(intents_selftest PROPERTIES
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

# Offline checks for quiver_mesh.txt: the file, the half bow's arrow kind through the
# equipped-ammo setter (this build's bytes and a moved copy), the arrows drawn for a count, the
# game's quiver moved onto the grab spot, and none left taking nothing (header only). Run:
#   build\bin\quiver_mesh_selftest.exe
add_executable(quiver_mesh_selftest tests/quiver_mesh_selftest.cpp)
target_include_directories(quiver_mesh_selftest PRIVATE src)
target_compile_options(quiver_mesh_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(quiver_mesh_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)
# The game's quiver across the lower back (QuiverPlace.h, back_slot.txt's quiver_* words): the
# words, the joint's axes, the place rigid on the hips, the local place and turn in the game's
# joint, +0x110's ways, the turn's watch, the waiting arrow, and a modeled saddle (header only).
# Run: build\bin\quiver_place_selftest.exe
tsv_selftest(quiver_place_selftest)

# The game's bow sitting over the left shoulder where it is taken (BowPlace.h, back_slot.txt's
# bow_* words; fix/bow-visible-spot): the words, the ease to the saddle, its axes against the game's
# own, the place in the game's joint and back, its shape against a modeled body, the view, a
# modeled saddle in the riding pose, and the grab spot on its grip (header only).
# Run: build\bin\bow_place_selftest.exe
tsv_selftest(bow_place_selftest)

# Offline checks for map_scroll.txt: the scroll's place on the right forearm (the kunai's
# mirrored), the left grip's take and let-go and the map's presses, the thumb rest at the quiver,
# and its mesh (header only). Run:
#   build\bin\map_scroll_selftest.exe
add_executable(map_scroll_selftest tests/map_scroll_selftest.cpp)
target_include_directories(map_scroll_selftest PRIVATE src)
target_compile_options(map_scroll_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(map_scroll_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the arrow's aim help (header only). Run:
#   build\bin\arrow_assist_selftest.exe
add_executable(arrow_assist_selftest tests/arrow_assist_selftest.cpp)
target_include_directories(arrow_assist_selftest PRIVATE src)
target_compile_options(arrow_assist_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(arrow_assist_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the nocked arrow: the rest between the fingers, the pivot and its limit,
# the arrow laid on its line, the aim from it, the lock-in, the draw's range and the bow posed
# by the hand (header only). Run:
#   build\bin\arrow_nock_selftest.exe
add_executable(arrow_nock_selftest tests/arrow_nock_selftest.cpp)
target_include_directories(arrow_nock_selftest PRIVATE src)
target_compile_options(arrow_nock_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(arrow_nock_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the draw hand with an arrow: the poses for each stage and their 0.1 s
# blend, the pinch and the hook as posed, the nock in the hook as the solve sees it, the arrow
# seated in the hand and the straight wrist (header only). Run:
#   build\bin\arrow_hand_selftest.exe
add_executable(arrow_hand_selftest tests/arrow_hand_selftest.cpp)
target_include_directories(arrow_hand_selftest PRIVATE src)
target_compile_options(arrow_hand_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(arrow_hand_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the easy nock (bow_nock.txt): the zone round the arrow rest, the angle
# off square to the stave, snap, and the grips' nock and draw with them (header only). Run:
#   build\bin\bow_nock_selftest.exe
add_executable(bow_nock_selftest tests/bow_nock_selftest.cpp)
target_include_directories(bow_nock_selftest PRIVATE src)
target_compile_options(bow_nock_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(bow_nock_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the game's own bow animation in the arms (bow_nock.txt's anim): the ramp,
# the game's hands turned onto the player's line and mixed in, the arrow laid by the player's
# share, and bow_nock.txt's draw words (header only). Run:
#   build\bin\bow_anim_selftest.exe
add_executable(bow_anim_selftest tests/bow_anim_selftest.cpp)
target_include_directories(bow_anim_selftest PRIVATE src)
target_compile_options(bow_anim_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(bow_anim_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the moves asked of the game by key (DirectAsk.h): the switches, the direct
# ask first and the old button on a refusal. Run: build\bin\direct_ask_selftest.exe
add_executable(direct_ask_selftest tests/direct_ask_selftest.cpp)
target_include_directories(direct_ask_selftest PRIVATE src)
target_compile_options(direct_ask_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(direct_ask_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the game's guard asked by key (DirectBlock.h, migration step 5): LB's
# reasons, the learning, the route and the mod's hold. Run: build\bin\direct_block_selftest.exe
add_executable(direct_block_selftest tests/direct_block_selftest.cpp)
target_include_directories(direct_block_selftest PRIVATE src)
target_compile_options(direct_block_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(direct_block_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the PSVR2 Sense work (game/SenseControls.h, game/ControlsCard.h). Run:
#   build\bin\psvr2_selftest.exe
add_executable(psvr2_selftest tests/psvr2_selftest.cpp)
target_include_directories(psvr2_selftest PRIVATE src)
target_compile_options(psvr2_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(psvr2_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for thumb sense (game/ThumbSense.h: the thumb rest, or the thumb on the stick
# on controllers without one). Run:
#   build\bin\thumb_sense_selftest.exe
add_executable(thumb_sense_selftest tests/thumb_sense_selftest.cpp)
target_include_directories(thumb_sense_selftest PRIVATE src)
target_compile_options(thumb_sense_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(thumb_sense_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the horse call (a thumb on the rest at the mouth). Run:
#   build\bin\horse_call_selftest.exe
add_executable(horse_call_selftest tests/horse_call_selftest.cpp)
target_include_directories(horse_call_selftest PRIVATE src)
target_compile_options(horse_call_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(horse_call_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the gesture guard: the jutsu stances that hold off the horse call, the map
# scroll, the focus grip and the belt gadgets, and the whistle that holds off the clap (header only). Run:
#   build\bin\gesture_guard_selftest.exe
add_executable(gesture_guard_selftest tests/gesture_guard_selftest.cpp)
target_include_directories(gesture_guard_selftest PRIVATE src)
target_compile_options(gesture_guard_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(gesture_guard_selftest PROPERTIES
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

# Offline checks for riding by the reins' motions (bout 234): push to go, pull to stop, turn,
# whips stepping the gait up, the decay, one hand or two, noise, and the L3 clicks (header
# only). Run:
#   build\bin\rein_gesture_selftest.exe
add_executable(rein_gesture_selftest tests/rein_gesture_selftest.cpp)
target_include_directories(rein_gesture_selftest PRIVATE src)
target_compile_options(rein_gesture_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(rein_gesture_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for getting on and off the horse with the reins: the mount press on foot,
# the grip carried into the saddle, and the dismount after letting go (header only). Run:
#   build\bin\rein_mount_selftest.exe
add_executable(rein_mount_selftest tests/rein_mount_selftest.cpp)
target_include_directories(rein_mount_selftest PRIVATE src)
target_compile_options(rein_mount_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(rein_mount_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for getting on the horse by walking or jumping to it (AutoMount.h): the file's
# words, the gate after a dismount, the zone around the saddle, and when RT is pressed. Run:
#   build\bin\auto_mount_selftest.exe
add_executable(auto_mount_selftest tests/auto_mount_selftest.cpp)
target_include_directories(auto_mount_selftest PRIVATE src)
target_compile_options(auto_mount_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(auto_mount_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the game's interacts by hand (HandInteract.h): the file's words, the grab at
# the game's current interact, the gates, the push at a door, the prayer. Run:
#   build\bin\hand_interact_selftest.exe
add_executable(hand_interact_selftest tests/hand_interact_selftest.cpp)
target_include_directories(hand_interact_selftest PRIVATE src)
target_compile_options(hand_interact_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(hand_interact_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the auto interactions (AutoInteract.h): the registry, auto_interact.txt and
# the older files' words, the gate after a dismount, the shared machine, each kind's defaults. Run:
#   build\bin\auto_interact_selftest.exe
add_executable(auto_interact_selftest tests/auto_interact_selftest.cpp)
target_include_directories(auto_interact_selftest PRIVATE src)
target_compile_options(auto_interact_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(auto_interact_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the interaction system (Interaction.h): the tune block, the right trigger,
# the new kinds and words, the call alternating with the button. Run:
#   build\bin\interaction_selftest.exe
tsv_selftest(interaction_selftest)

# Offline checks for the walk-through traversals (AutoTraverse.h): the file's words, which
# interacts are traversals, the gates, walking into it, once per approach; with the game's exe,
# the fields and functions it reads and calls. Run:
#   build\bin\auto_traverse_selftest.exe
add_executable(auto_traverse_selftest tests/auto_traverse_selftest.cpp)
target_include_directories(auto_traverse_selftest PRIVATE src)
target_compile_options(auto_traverse_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(auto_traverse_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for Jin's hands on the reins: the reins' ends from the horse's joints, the
# fist, the game's hand and the made one, and the hold's easing and letting go (header only).
# Run:
#   build\bin\rein_anchor_selftest.exe
add_executable(rein_anchor_selftest tests/rein_anchor_selftest.cpp)
target_include_directories(rein_anchor_selftest PRIVATE src)
target_compile_options(rein_anchor_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(rein_anchor_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the loose reins of bout 131: the steering curve, dead zone, recentring
# and gallop, and the reins following the hands (the soft reach, the rein ends pinned on the
# horse) (header only). Run:
#   build\bin\rein_hands_selftest.exe
add_executable(rein_hands_selftest tests/rein_hands_selftest.cpp)
target_include_directories(rein_hands_selftest PRIVATE src)
target_compile_options(rein_hands_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(rein_hands_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the rein attach probe (rein_attach_probe.txt): the file, the 4 s on and
# off, the bytes a try writes and the riding/on-foot field diff (header only). Run:
#   build\bin\rein_attach_probe_selftest.exe
add_executable(rein_attach_probe_selftest tests/rein_attach_probe_selftest.cpp)
target_include_directories(rein_attach_probe_selftest PRIVATE src)
target_compile_options(rein_attach_probe_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(rein_attach_probe_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for room scale in the saddle (SaddleLead.h): the box's numbers, the mount and
# dismount edges, the settle time, the excess past the box and the zero (header only). Run:
#   build\bin\saddle_lead_selftest.exe
add_executable(saddle_lead_selftest tests/saddle_lead_selftest.cpp)
target_include_directories(saddle_lead_selftest PRIVATE src)
target_compile_options(saddle_lead_selftest PRIVATE /permissive- /utf-8 /W3)
target_compile_definitions(saddle_lead_selftest PRIVATE _CRT_SECURE_NO_WARNINGS)
set_target_properties(saddle_lead_selftest PROPERTIES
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
add_executable(tsushimavr_launcher WIN32 src/launcher/Launcher.cpp src/launcher/PreGameCalibration.cpp src/launcher/Launcher.rc)
target_include_directories(tsushimavr_launcher PRIVATE src ${openxr_SOURCE_DIR}/include)
# Security hardening (audit 2026-12-07): the launcher's own DLL imports load from System32
# only (0x800 = LOAD_LIBRARY_SEARCH_SYSTEM32), not from the folder it was started from.
target_link_options(tsushimavr_launcher PRIVATE /DEPENDENTLOADFLAG:0x800)
# The version the launcher shows under its name ("Beta 0.3.6 · build <commit>"), and the
# commit it was built from. CMake runs again after each commit (HEAD's log is a configure
# dependency), so the hash stays current.
# The version is 0.1.x, x = the last 0.1 release tag's x plus the commits since it (the owner,
# 2026-12-05: the rolling alpha counts commits), from `git describe`. A build from a copy
# without git (tools/dev_release.ps1) passes -DTSUSHIMAVR_VERSION and -DTSUSHIMAVR_COMMIT.
if(NOT DEFINED TSUSHIMAVR_VERSION OR TSUSHIMAVR_VERSION STREQUAL "")
    set(TSUSHIMAVR_VERSION "0.1.0")
    set(TSV_VERSION_FROM_GIT ON)
endif()
if(NOT DEFINED TSUSHIMAVR_COMMIT)
    set(TSUSHIMAVR_COMMIT "")
endif()
find_package(Git QUIET)
if(GIT_FOUND)
    if(TSV_VERSION_FROM_GIT)
        # From 0.3 on (2026-12-18) the releases are numbered by hand (v0.3.6): a build shows the last
        # release's number, and its commit says how far past it it is.
        execute_process(COMMAND "${GIT_EXECUTABLE}" describe --tags --long --match "v0.*" HEAD
                        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" OUTPUT_VARIABLE TSV_DESCRIBE
                        OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
        if(TSV_DESCRIBE MATCHES "^v0\.1\.([0-9]+)-([0-9]+)-g")
            math(EXPR TSV_PATCH "${CMAKE_MATCH_1} + ${CMAKE_MATCH_2}")
            set(TSUSHIMAVR_VERSION "0.1.${TSV_PATCH}")
        elseif(TSV_DESCRIBE MATCHES "^v([0-9]+\.[0-9]+\.[0-9]+)")
            set(TSUSHIMAVR_VERSION "${CMAKE_MATCH_1}")
        endif()
    endif()
    if(TSUSHIMAVR_COMMIT STREQUAL "")
        execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse --short=7 HEAD WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
                        OUTPUT_VARIABLE TSUSHIMAVR_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    endif()
    execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse --absolute-git-dir WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
                    OUTPUT_VARIABLE TSV_GIT_DIR OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    if(TSV_GIT_DIR AND EXISTS "${TSV_GIT_DIR}/logs/HEAD")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${TSV_GIT_DIR}/logs/HEAD")
    endif()
endif()
# The numbers for the launcher's version block (Launcher.rc): 0.4.0 -> 0,4,0,0.
string(REGEX MATCHALL "[0-9]+" TSV_VERSION_PARTS "${TSUSHIMAVR_VERSION}")
list(APPEND TSV_VERSION_PARTS 0 0 0 0)
list(SUBLIST TSV_VERSION_PARTS 0 4 TSV_VERSION_PARTS)
list(JOIN TSV_VERSION_PARTS "," TSV_RC_VERSION)
target_compile_definitions(tsushimavr_launcher PRIVATE
    TSUSHIMAVR_RC_VERSION=${TSV_RC_VERSION}
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    UNICODE
    _UNICODE
    TSUSHIMAVR_VERSION="${TSUSHIMAVR_VERSION}"
    TSUSHIMAVR_COMMIT="${TSUSHIMAVR_COMMIT}"
)
target_compile_options(tsushimavr_launcher PRIVATE /permissive- /utf-8 /W3)

# The mod's own version block (src/loader/Mod.rc), from the same version. A header rather than
# a compile definition: the version changes with every commit, and only the .rc includes it.
set(TSV_MOD_VERSION_H "${CMAKE_BINARY_DIR}/generated/mod_version.h")
set(TSV_MOD_VERSION_TEXT "// Generated by CMakeLists.txt. Do not edit.\n#define TSUSHIMAVR_VERSION \"${TSUSHIMAVR_VERSION}\"\n#define TSUSHIMAVR_RC_VERSION ${TSV_RC_VERSION}\n")
if(EXISTS "${TSV_MOD_VERSION_H}")
    file(READ "${TSV_MOD_VERSION_H}" TSV_MOD_VERSION_OLD)
endif()
if(NOT TSV_MOD_VERSION_OLD STREQUAL TSV_MOD_VERSION_TEXT)
    file(WRITE "${TSV_MOD_VERSION_H}" "${TSV_MOD_VERSION_TEXT}")
endif()
target_sources(tsushimavr PRIVATE src/loader/Mod.rc)
target_include_directories(tsushimavr PRIVATE "${CMAKE_BINARY_DIR}/generated")
target_link_libraries(tsushimavr_launcher PRIVATE bcrypt comctl32 shell32 ole32 advapi32 version dxgi dwmapi uxtheme winhttp d3d11 openxr_loader)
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
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/tools/safe_mode.bat" "${OUTPUT_DIR}/TsushimaVR-safe-mode.bat"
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

# Offline checks for the debug probes' pure part: the miss marker's ring and verdict, the
# enemy census's rows, Jin's states and the sync marks' folder watch (header only). Run:
#   build\bin\debug_tools_selftest.exe
add_executable(debug_tools_selftest tests/debug_tools_selftest.cpp)
target_include_directories(debug_tools_selftest PRIVATE src)
target_compile_options(debug_tools_selftest PRIVATE /permissive- /utf-8 /W3)
target_compile_definitions(debug_tools_selftest PRIVATE _CRT_SECURE_NO_WARNINGS)
set_target_properties(debug_tools_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for auto calibration's pure part: the T-pose, holding it, the measurements,
# the reach scale, the chase camera's offset and the files (header only). Run:
#   build\bin\auto_calibrate_selftest.exe
add_executable(auto_calibrate_selftest tests/auto_calibrate_selftest.cpp)
target_include_directories(auto_calibrate_selftest PRIVATE src)
target_compile_options(auto_calibrate_selftest PRIVATE /permissive- /utf-8 /W3)
target_compile_definitions(auto_calibrate_selftest PRIVATE _CRT_SECURE_NO_WARNINGS)
set_target_properties(auto_calibrate_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the calibration prompt: its states (shown at the start, skipped by B or
# after 20 s, "Done"), where the panel goes, its corners in an eye, and its image (header
# only). Run:
#   build\bin\calibration_prompt_selftest.exe
add_executable(calibration_prompt_selftest tests/calibration_prompt_selftest.cpp)
target_include_directories(calibration_prompt_selftest PRIVATE src)
target_compile_options(calibration_prompt_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(calibration_prompt_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the launcher (header only). With the source folder, it also checks
# that the mod reads every setting the launcher writes, and that the uninstall script
# removes it. Run:
#   build\bin\launcher_selftest.exe
add_executable(launcher_selftest tests/launcher_selftest.cpp)
# Offline checks for the launcher's installer and update check (Installer.h, Archive.h,
# Json.h): hashes, DEFLATE, zips, GitHub's release list, versions, and installs into a fake
# game folder with fake network and files. With a release zip it also installs that. Run:
#   build\bin\installer_selftest.exe [path\to\TsushimaVR-*.zip]
add_executable(installer_selftest tests/installer_selftest.cpp)
target_include_directories(installer_selftest PRIVATE src)
target_compile_definitions(installer_selftest PRIVATE TSUSHIMAVR_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_compile_options(installer_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(installer_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)
target_include_directories(launcher_selftest PRIVATE src)
target_compile_definitions(launcher_selftest PRIVATE TSUSHIMAVR_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_compile_options(launcher_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(launcher_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the VR menu (src/game/VrMenu.h, docs/VR-MENU.md): the prayer clap's
# thresholds, its hold, what keeps it from firing (a sword, a two-handed grip), the menu's
# states and tabs, where the panel goes, and its pages (render/VrMenuImage.h, generated from
# ControlsTable.h by tools/vr_menu_image.py). Run:
#   build\bin\vr_menu_selftest.exe
add_executable(vr_menu_selftest tests/vr_menu_selftest.cpp)
target_include_directories(vr_menu_selftest PRIVATE src)
target_compile_options(vr_menu_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(vr_menu_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the hand signs (src/game/HandSigns.h): a sign's text, the spell table
# (hand_signs.txt), the angle about each controller's X axis, the 45-degree bins, and the seal
# stance (entering, holding, chains, casts, fizzles, cancels). Run:
#   build/bin/hand_signs_selftest.exe
add_executable(hand_signs_selftest tests/hand_signs_selftest.cpp)
target_include_directories(hand_signs_selftest PRIVATE src)
target_compile_options(hand_signs_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(hand_signs_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for Jin's hands in the seal stance (src/game/SignPose.h): the shapes, their
# mirroring, the snaps and the palms. Run:
#   build/bin/sign_pose_selftest.exe
add_executable(sign_pose_selftest tests/sign_pose_selftest.cpp)
target_include_directories(sign_pose_selftest PRIVATE src)
target_compile_options(sign_pose_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(sign_pose_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the one-hand seal (src/game/OneHandSeal.h): the point at the chest with a
# weapon in the other hand, the tips, the mapping, cancels. Run:
#   build/bin/one_hand_seal_selftest.exe
add_executable(one_hand_seal_selftest tests/one_hand_seal_selftest.cpp)
target_include_directories(one_hand_seal_selftest PRIVATE src)
target_compile_options(one_hand_seal_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(one_hand_seal_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the jutsu rules (src/game/Jutsu.h): jutsu.txt, the spells' costs, cooldowns
# and refusals, Kemuri's smoke bomb or Resolve, and the seal stance's hum and half-way tick. Run:
#   build/bin/jutsu_selftest.exe
add_executable(jutsu_selftest tests/jutsu_selftest.cpp)
target_include_directories(jutsu_selftest PRIVATE src)
target_compile_options(jutsu_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(jutsu_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for Ghost Host (src/game/GhostHost.h): ghost_host.txt, the anchors, the echo
# hit and when a swing echoes, the Resolve rules and the end. Run:
#   build/bin/ghost_host_selftest.exe
add_executable(ghost_host_selftest tests/ghost_host_selftest.cpp)
target_include_directories(ghost_host_selftest PRIVATE src)
target_compile_options(ghost_host_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(ghost_host_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the prayer pose (src/game/PrayerPose.h, docs/VR-MENU.md): its words, its
# ease in and out, where Jin's hands go while the VR menu is open, and the blend. Run:
#   build\bin\prayer_pose_selftest.exe
add_executable(prayer_pose_selftest tests/prayer_pose_selftest.cpp)
target_include_directories(prayer_pose_selftest PRIVATE src)
target_compile_options(prayer_pose_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(prayer_pose_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the launcher's Controls page (src/launcher/ControlsTable.h): no label twice,
# every row in a context and with a gesture, its setting one of the launcher's, the lines short,
# and the controls_seen flag's round trip through the State file. Run:
#   build\bin\controls_guide_selftest.exe
add_executable(controls_guide_selftest tests/controls_guide_selftest.cpp)
target_include_directories(controls_guide_selftest PRIVATE src)
target_compile_options(controls_guide_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(controls_guide_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the blade in the right hand (HeldBlade.h): the katana's numbers kept, and
# the tanto's reverse grip at walls, the ground, Jin's body, blocks and its fall. Run:
#   build/bin/held_blade_selftest.exe
add_executable(held_blade_selftest tests/held_blade_selftest.cpp)
target_include_directories(held_blade_selftest PRIVATE src)
target_compile_options(held_blade_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(held_blade_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for either blade in either hand, held either way (DualWield.h, HeldBlade.h;
# docs/DUAL-WIELD.md). Run:
#   build/bin/dual_wield_selftest.exe
add_executable(dual_wield_selftest tests/dual_wield_selftest.cpp)
target_include_directories(dual_wield_selftest PRIVATE src)
target_compile_options(dual_wield_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(dual_wield_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Weapon system: the force pull, one choice by the aim for every weapon and both hands (ForcePull.h, docs/WEAPON-SYSTEM.md). Run:
#   build/bin/force_pull_selftest.exe
add_executable(force_pull_selftest tests/force_pull_selftest.cpp)
target_include_directories(force_pull_selftest PRIVATE src)
target_compile_options(force_pull_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(force_pull_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Weapon system: every blade and scabbard is one entry in one table (WeaponObjects.h); a dropped
# scabbard or sheath is pulled by the same path as a blade, and a new entry needs no pull code
# (bout 237). Run:
#   build/bin/weapon_objects_selftest.exe
add_executable(weapon_objects_selftest tests/weapon_objects_selftest.cpp)
target_include_directories(weapon_objects_selftest PRIVATE src)
target_compile_options(weapon_objects_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(weapon_objects_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Weapon system: each blade's blood profile (WeaponBlood.h) - the katana's and the tanto's
# shape, the spots along a short blade and a long one, and the blade a hit bloodies. Run:
#   build/bin/weapon_blood_selftest.exe
add_executable(weapon_blood_selftest tests/weapon_blood_selftest.cpp)
target_include_directories(weapon_blood_selftest PRIVATE src)
target_compile_options(weapon_blood_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(weapon_blood_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Bout 234: why the world rays found nothing (RayWatch.h), and the force pull's aim at the whole
# loose thing (NativeDrop.h PartAim). Run:
#   build/bin/ray_watch_selftest.exe
add_executable(ray_watch_selftest tests/ray_watch_selftest.cpp)
target_include_directories(ray_watch_selftest PRIVATE src)
target_compile_options(ray_watch_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(ray_watch_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Bout 239: the camera's thread casts without waiting for a game ray (RayWatch.h MayCast), and a
# loose thing under the ground is put on it or at Jin's feet (LooseRescue.h). Run:
#   build/bin/loose_rescue_selftest.exe
add_executable(loose_rescue_selftest tests/loose_rescue_selftest.cpp)
target_include_directories(loose_rescue_selftest PRIVATE src)
target_compile_options(loose_rescue_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(loose_rescue_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Weapon system: the force pull as every weapon class calls it (ForcePull.h PullSpec), either
# hand, whatever the other holds, lying, stuck or thrown; the aim at any roll; where a dropped
# tanto is measured from (bout 232). Run:
#   build/bin/pull_matrix_selftest.exe
add_executable(pull_matrix_selftest tests/pull_matrix_selftest.cpp)
target_include_directories(pull_matrix_selftest PRIVATE src)
target_compile_options(pull_matrix_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(pull_matrix_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Weapon system: no sheathing in a block or a parry (SheatheGuard.h, Tanto.h; docs/WEAPON-SYSTEM.md). Run:
#   build/bin/sheathe_guard_selftest.exe
add_executable(sheathe_guard_selftest tests/sheathe_guard_selftest.cpp)
target_include_directories(sheathe_guard_selftest PRIVATE src)
target_compile_options(sheathe_guard_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(sheathe_guard_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Weapon system: L3 through one arbitration point, the katana class slide-up (ThumbPress.h; docs/WEAPON-SYSTEM.md). Run:
#   build/bin/thumb_press_selftest.exe
add_executable(thumb_press_selftest tests/thumb_press_selftest.cpp)
target_include_directories(thumb_press_selftest PRIVATE src)
target_compile_options(thumb_press_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(thumb_press_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# The koiguchi (L3 slide-up) frame by frame against tests/golden/koiguchi.txt (Koiguchi.h;
# docs/KOIGUCHI.md). Run: build/bin/koiguchi_selftest.exe (--write only for an intended change)
tsv_selftest(koiguchi_selftest SOURCE_DIR)

# The kunai's arc into the nearest enemy, its count and recovery (KunaiArc.h). Run:
#   build/bin/kunai_arc_selftest.exe
add_executable(kunai_arc_selftest tests/kunai_arc_selftest.cpp)
target_include_directories(kunai_arc_selftest PRIVATE src)
target_compile_options(kunai_arc_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(kunai_arc_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# The arrows steered in flight on the kunai's arc (ArrowAim.h, vr_bow.txt's arrow_aim words). Run:
#   build/bin/arrow_aim_selftest.exe
tsv_selftest(arrow_aim_selftest)

# Multi-hold: more kunai or arrows in one hand with the trigger, between the fingers, thrown or
# shot in a fan (MultiHold.h, multi_hold.txt). Run: build/bin/multi_hold_selftest.exe
tsv_selftest(multi_hold_selftest)

# The hand on the kunai: the reach, one to three held, the release (KunaiHand.h, kunai_pose.txt), and
# its shapes against the held kunai. Run: build/bin/kunai_hand_selftest.exe
tsv_selftest(kunai_hand_selftest)

# What the player stuck in a body follows the bone it went into: through the ragdoll, a flying head,
# a cut-off part (StuckFollow.h). Run: build/bin/stuck_follow_selftest.exe
tsv_selftest(stuck_follow_selftest)

# Weapon system: a release from the real hand motion (ThrowRelease.h; docs/WEAPON-SYSTEM.md). Run:
#   build/bin/throw_release_selftest.exe
add_executable(throw_release_selftest tests/throw_release_selftest.cpp)
target_include_directories(throw_release_selftest PRIVATE src)
target_compile_options(throw_release_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(throw_release_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Weapon system: two hands on any weapon, either hand first (TwoHand.h; docs/WEAPON-SYSTEM.md). Run:
#   build/bin/two_hand_selftest.exe
add_executable(two_hand_selftest tests/two_hand_selftest.cpp)
target_include_directories(two_hand_selftest PRIVATE src)
target_compile_options(two_hand_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(two_hand_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Weapon system: a change of main hand with both hands on a weapon keeps it where it is (Regrip.h, bout 243). Run:
#   build/bin/regrip_selftest.exe
add_executable(regrip_selftest tests/regrip_selftest.cpp)
target_include_directories(regrip_selftest PRIVATE src)
target_compile_options(regrip_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(regrip_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Weapon system: the core, WeaponDef and WeaponState, the shared hand-attach core (Weapon.h, HandAttach.h; docs/WEAPON-SYSTEM.md). Run:
#   build/bin/weapon_selftest.exe
add_executable(weapon_selftest tests/weapon_selftest.cpp)
target_include_directories(weapon_selftest PRIVATE src)
target_compile_options(weapon_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(weapon_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Weapon system: the collision layer, two held weapons meet and stay each on its side, the body stop for every WeaponDef (WeaponCollide.h; docs/WEAPON-SYSTEM.md). Run:
#   build/bin/weapon_collide_selftest.exe
add_executable(weapon_collide_selftest tests/weapon_collide_selftest.cpp)
target_include_directories(weapon_collide_selftest PRIVATE src)
target_compile_options(weapon_collide_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(weapon_collide_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# The collision layer class (src/game/CollisionLayer.h, docs/COLLISION-LAYER-AUDIT.md): one
# collider per weapon from its def; the golden check that the katana's and the tanto's shapes and
# the pair solver are today's bit for bit (tests/golden/weapon_collide_before.h), the real shapes,
# the lying capsules and the clash's materials. Run: build/bin/collision_layer_selftest.exe
add_executable(collision_layer_selftest tests/collision_layer_selftest.cpp)
target_include_directories(collision_layer_selftest PRIVATE src tests)
target_compile_options(collision_layer_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(collision_layer_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Weapon system: the dropped-weapon finder, weapon_finder.txt's words, the marker's angular size,
# lift, diamond and both eyes, its strength and the highlight's levels, and when a thing is
# marked, taken or out of the loaded scene (src/game/WeaponFinder.h). Run:
#   build/bin/weapon_finder_selftest.exe
add_executable(weapon_finder_selftest tests/weapon_finder_selftest.cpp)
target_include_directories(weapon_finder_selftest PRIVATE src)
target_compile_options(weapon_finder_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(weapon_finder_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Hand-to-hand H1 and H2: the bare hands as a weapon, the punch and the arm guards (Unarmed.h,
# hand_to_hand.txt; docs/WEAPON-SYSTEM.md). Run:
#   build/bin/unarmed_selftest.exe
add_executable(unarmed_selftest tests/unarmed_selftest.cpp)
target_include_directories(unarmed_selftest PRIVATE src)
target_compile_options(unarmed_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(unarmed_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# The fist gate (FistGate.h, hand_to_hand.txt fist_gate): the fist per hand, the hand-to-hand
# stance, punches only from a fist in it, and no grabs in it. Run:
#   build/bin/fist_gate_selftest.exe
add_executable(fist_gate_selftest tests/fist_gate_selftest.cpp)
target_include_directories(fist_gate_selftest PRIVATE src)
target_compile_options(fist_gate_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(fist_gate_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# The game's own knock-down for the head punch (KnockDown.h, HeadKnock.h AskFor): the stun
# kinds from a hit's flags, the throw's speed and way, and what each rank is asked for. Run:
#   build/bin/knockdown_selftest.exe
add_executable(knockdown_selftest tests/knockdown_selftest.cpp)
target_include_directories(knockdown_selftest PRIVATE src)
target_compile_options(knockdown_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(knockdown_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Hand-to-hand as a weapon class (HandWeapon.h): the bare hands' def behaves bit for bit as the
# fists did, and the iron claws and the gauntlet's retractable blade go through the same paths.
# Run:
#   build/bin/hand_weapon_selftest.exe
add_executable(hand_weapon_selftest tests/hand_weapon_selftest.cpp)
target_include_directories(hand_weapon_selftest PRIVATE src)
target_compile_options(hand_weapon_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(hand_weapon_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# The weapon kit (WeaponKit.h): what makes the katana feel good, as shared functions over a
# WeaponDef (the hand's place on its handle, the draw and sheathe numbers, a weapon held with its
# scabbard in the other hand), old against new on the katana, and the tanto through the same.
# Run:
#   build/bin/weapon_kit_selftest.exe
add_executable(weapon_kit_selftest tests/weapon_kit_selftest.cpp)
target_include_directories(weapon_kit_selftest PRIVATE src)
target_compile_options(weapon_kit_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(weapon_kit_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Hand-to-hand: the parry kick (ParryKick.h, parry_kick.txt): the switch, the machine (a perfect
# arm parry, the window, the swing, the target, once per parry), the rank table and the hit.
# Run:
#   build/bin/parry_kick_selftest.exe
add_executable(parry_kick_selftest tests/parry_kick_selftest.cpp)
target_include_directories(parry_kick_selftest PRIVATE src)
target_compile_options(parry_kick_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(parry_kick_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Hand-to-hand: the head punch launch (HeadLaunch.h, hand_to_hand.txt head_launch): a hard head
# punch launches him as the parry kick does (an elite half, a boss a stagger). Run:
#   build/bin/head_launch_selftest.exe
tsv_selftest(head_launch_selftest)

# Where a punch met him (PunchHead.h, hand_to_hand.txt head_joint/head_reach/head_at): his
# neck joint first, else a lower height line. Run:
#   build/bin/punch_head_selftest.exe
tsv_selftest(punch_head_selftest)

# Hand-to-hand H3 and H4: the charged launch punch (Charge.h: the gesture, the zone round the
# gourd, the buzz, the cancels, the rule for elites and bosses) and the launch (Launch.h: the
# push's path, its wall stop, four at once). Run:
#   build/bin/charge_selftest.exe
add_executable(charge_selftest tests/charge_selftest.cpp)
target_include_directories(charge_selftest PRIVATE src)
target_compile_options(charge_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(charge_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the swing rays cast on the game's own threads (RayBatch.h, bout 163). Run:
#   build/bin/ray_batch_selftest.exe
add_executable(ray_batch_selftest tests/ray_batch_selftest.cpp)
target_include_directories(ray_batch_selftest PRIVATE src)
target_compile_options(ray_batch_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(ray_batch_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# The game's own sound for the bout recordings (tools/process_audio/ProcessAudio.cpp): Windows'
# process loopback on one process tree, so music or anything else the PC plays stays out. Run:
#   build/bin/process_audio.exe --process GhostOfTsushima.exe --out bout221_game.wav
add_executable(process_audio tools/process_audio/ProcessAudio.cpp)
target_compile_options(process_audio PRIVATE /permissive- /utf-8 /W3)
target_compile_definitions(process_audio PRIVATE _CRT_SECURE_NO_WARNINGS UNICODE _UNICODE)
target_link_libraries(process_audio PRIVATE mmdevapi ole32)
set_property(TARGET process_audio PROPERTY
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set_target_properties(process_audio PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the VR controllers into the game's own pad object (header only; with the
# game's exe, its offsets and signatures too). Run:
#   build\bin\pad_inject_selftest.exe [path\to\GhostOfTsushima.exe]
add_executable(pad_inject_selftest tests/pad_inject_selftest.cpp)
target_include_directories(pad_inject_selftest PRIVATE src)
target_compile_options(pad_inject_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(pad_inject_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Offline checks for the reins on the rein's own bones (ReinRope.h, R1): reins.txt's rope
# lines, the nearest spot on a rein, FABRIK, the take, the solve and the hold over images
# (header only). Run:
#   build\bin\rein_rope_selftest.exe
add_executable(rein_rope_selftest tests/rein_rope_selftest.cpp)
target_include_directories(rein_rope_selftest PRIVATE src)
target_compile_options(rein_rope_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(rein_rope_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# The free reins (ReinFree.h, 2026-12-08): auto_grab, the drape, the rope's length, grab and
# let-go with no pop, two hands on one rein, one hand on both (header only). Run:
#   build/bin/rein_free_selftest.exe
add_executable(rein_free_selftest tests/rein_free_selftest.cpp)
target_include_directories(rein_free_selftest PRIVATE src)
target_compile_options(rein_free_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(rein_free_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# Grabbing the reins (bout 239): the closest point along a rein's curve, a grip sliding along
# the rope, the drawn joints redistributed through the fist, and which presses take the reins,
# left and right (header only). Run:
#   build/bin/rein_grab_selftest.exe
add_executable(rein_grab_selftest tests/rein_grab_selftest.cpp)
target_include_directories(rein_grab_selftest PRIVATE src)
target_compile_options(rein_grab_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(rein_grab_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# The feature base (docs/FEATURE-BASE.md): the table, the one-owner lease, and the golden order
# of the hub's calls (it reads src/game/CameraProbe.cpp).
tsv_selftest(feature_registry_selftest SOURCES src/feature/Registry.cpp)
# perf/game-thread: the perf meter (core/PerfMeter.h) and its throttles (game/PerfThrottle.h).
tsv_selftest(perf_meter_selftest)
tsv_selftest(arbiter_selftest)
tsv_selftest(territory_selftest)
# WP7: the campaign's rules (game/Campaign.h): region liberated, chapters, the gear cap proposal,
# the War page's chapter line.
#   build\bin\campaign_selftest.exe
tsv_selftest(campaign_selftest)
# FSR frame generation per eye (render/FsrFrameGen.h): AMD's layouts, the words, the pacing.
#   build\bin\fsr_framegen_selftest.exe
tsv_selftest(fsr_framegen_selftest)
# game-fg: the game's own frame generation per eye (render/GameFrameGen.h): the mode, the configure
# copies, the prepare/generation pairing, the ring, a native-stereo session.
#   build\bin\game_fg_selftest.exe
tsv_selftest(game_fg_selftest)
# The VR UI rework (src/xr/VrUi.h, src/xr/BodyFollow.h): vr_ui.txt, the HUD's base, the body-locked follow,
# the comfort box, the banners' angles, the letters' sizes, the shared panel look.
#   build\bin\vr_ui_selftest.exe
tsv_selftest(vr_ui_selftest)
# The single flat HUD quad (src/xr/HudSingle.h; vr_ui.txt hud_layout single): the headset's numbers,
# the comfort limit, the quad's size and the texture's, for Quest 3, 16:9 and 0.93:1 sources, other FOVs.
#   build\bin\hud_single_selftest.exe
tsv_selftest(hud_single_selftest)
# game_hud.txt health (src/xr/HudHealth.h): the keep and drop rectangles on 0.93:1 and 16:9 images, the
# composite's rows, the map's kept shares, the plan keeping its bottom edge (HudSingle.h keepBottom), and
# shaders/hud.hlsl's numbers against the header's.
#   build\bin\hud_health_selftest.exe
tsv_selftest(hud_health_selftest SOURCE_DIR)
# game_hud.txt top_band_down and top_right_in (src/xr/HudMoves.h): the area's name and the pick-ups drawn
# lower and further in by the eyes: the rectangles, the moves, the words, the moved draws' viewports, the
# UI's map over a rectangle, and shaders/hud.hlsl and xr/HudLayer.cpp's constants.
#   build\bin\hud_moves_selftest.exe
tsv_selftest(hud_moves_selftest SOURCE_DIR)
# hud_hide.txt and hud_style.txt (src/game/HudHide.h, src/game/HudStyle.h): the words, the defaults, the
# limits on the mod's held RT and RB (the wheels' root), the screens' openings, the getters' answers.
#   build\bin\hud_hide_selftest.exe
tsv_selftest(hud_hide_selftest)
# The mod's own text in the headset (src/xr/BannerLayout.h): a banner's text fitted to its rows, the
# queue (one-shots wait, a prompt holds the strip, readouts take it free), the bands clear of the HUD,
# the subtitles and the debug panel, the letters' sizes.
#   build\bin\banner_layout_selftest.exe
tsv_selftest(banner_layout_selftest)
# The banners' ink look (src/xr/BannerArt.h; vr_ui.txt style ink) and the war table's picked tale:
# kinds, the title/meter/detail split, the layout, the sizes as angles, the soft edges, the slide
# and fade, the chosen row and the confirmation. `--preview <dir>` writes the pictures that
# tools/banner_image.py lays over a backdrop into docs/banners/ (with the system's fonts).
#   build\bin\banner_art_selftest.exe
tsv_selftest(banner_art_selftest SOURCES src/debug/WideGlyphs.cpp)
target_compile_definitions(banner_art_selftest PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
# The VR menus in the ink look (src/game/MenuInk.h; the in-game menu and the VR main menu): the
# pages' seals, the rows' states, the soft panel, the kept picture, every button drawn, the sizes.
# `--preview <dir>` writes the pages for tools/menu_ink_image.py (docs/menus/).
#   build\bin\menu_ink_selftest.exe
tsv_selftest(menu_ink_selftest SOURCES src/debug/WideGlyphs.cpp)
target_compile_definitions(menu_ink_selftest PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
# Fortress reactions (src/game/FortressReact.h): words, the death verdict, the ladder, the restore order.
#   build\bin\fortress_react_selftest.exe
tsv_selftest(fortress_react_selftest)
# The quest book (src/game/QuestBook.h): quests.txt, the moves and levels to quests, a load's
# rebuild, the war phase, the ini, the journal's order and labels, the text-id set, the hud rows.
#   build\bin\quest_book_selftest.exe
tsv_selftest(quest_book_selftest)
# The bridge to the game's own tales (src/game/TalesBridge.h, docs/TALES-BRIDGE.md): the tales
# words, the kinds' groups, the journal's test, the census, the moves, the follow plan, the adopt rule.
#   build\bin\tales_bridge_selftest.exe
tsv_selftest(tales_bridge_selftest)
# Big Crunch 0.2d: the war table, its upgrades and loadouts (src/game/WarTable.h, WarUpgrades.h).
#   build\bin\war_table_selftest.exe
tsv_selftest(war_table_selftest)

# "Make your samurai" (src/game/SamuraiCreator.h): the meshes' parts, the rows, the plan of
# groups, creator.txt, the save per slot, the page and the preview's view, and the onryō's voice
# (src/game/HeroVoice.h: the hero's lines to a class voice or silence).
#   build\bin\samurai_creator_selftest.exe
tsv_selftest(samurai_creator_selftest)
target_compile_definitions(samurai_creator_selftest PRIVATE _CRT_SECURE_NO_WARNINGS)  # Sneak.h sscanf (Classes.h)
# The Man / Woman choice as one transaction (src/game/BodyBridge.h, docs/FEMALE-SAMURAI.md 8): one click,
# a menu over the save, two quick clicks, deaths, other saves, failures, and any order of them.
#   build\bin\body_bridge_selftest.exe
tsv_selftest(body_bridge_selftest)
# The onryō's paths, four classes on the jutsu schools (src/game/Classes.h, docs/CLASSES.md): the table,
# classes.txt, the costs, the power, the passives' Ki and sneak words.
#   build\bin\classes_selftest.exe
tsv_selftest(classes_selftest)
target_compile_definitions(classes_selftest PRIVATE _CRT_SECURE_NO_WARNINGS)  # Sneak.h sscanf
# Inventory v2, the items' own game models (src/game/ItemModel.h, ItemModelLoad.h, ItemInk.h, ItemShelf.h,
# ItemModelTable.h, docs/INVENTORY-3D.md): the mesh and record parsing, the pose, the ink picture, the
# cells, the item-to-mesh table against the index, the Equipment page's v2 views. `--install <game dir>`
# reads every indexed mesh from a real install; `--preview <dir>` writes their pictures (PPM).
#   build\bin\item_model_selftest.exe
tsv_selftest(item_model_selftest SOURCES src/debug/WideGlyphs.cpp)
target_compile_definitions(item_model_selftest PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
# The female samurai's data (src/game/HeroineLooks.h, HeroineView.h, HeroineVoice.h;
# docs/FEMALE-SAMURAI.md section 7): her groups against the package's counts, her creator rows,
# the plan of her groups, her head-hide list and eye offset, the voice pairing and the Masako probe.
# --install reads her package and her looks' meshes from an install (read only).
#   build\bin\heroine_data_selftest.exe [--install <game dir>]
tsv_selftest(heroine_data_selftest)
target_compile_definitions(heroine_data_selftest PRIVATE _CRT_SECURE_NO_WARNINGS)
# The attack lunge (src/game/Lunge.h, docs/ATTACK-LUNGE.md): words, strength, one per swing,
# the target, the push and its stops.
#   build\bin\lunge_selftest.exe
tsv_selftest(lunge_selftest)
# The punch assist (src/game/PunchAssist.h): the open hand's shares, the magnet, its words.
#   build\bin\punch_assist_selftest.exe
tsv_selftest(punch_assist_selftest)
tsv_selftest(punch_dash_selftest)
tsv_selftest(raids_selftest)
# The vengeful spirit (src/game/Spirit.h, docs/SPIRIT-RESPAWN.md): spirit.txt, the gate, the
# spawns, final death's cost, hard mode's memory.
#   build\bin\spirit_selftest.exe
tsv_selftest(spirit_selftest)
# "Create your samurai" at the spirit start (src/game/SpiritCreator.h, docs/SPIRIT-CREATOR.md):
# spirit_creator.txt, the moment's stages, the wake's hold, the page's line and Rise.
#   build\bin\spirit_creator_selftest.exe
tsv_selftest(spirit_creator_selftest)
# The dead samurai and the weapons beside it (src/game/DeadSamurai.h, docs/SPIRIT-CREATOR.md stage B):
# the words, the headings tried, the ground's checks, the layout, the body's vertices from a model.
#   build\bin\dead_samurai_selftest.exe
tsv_selftest(dead_samurai_selftest)
target_compile_definitions(dead_samurai_selftest PRIVATE _CRT_SECURE_NO_WARNINGS)
# Jin's own model as the dead samurai (src/game/HeroBody.h, docs/SPIRIT-CREATOR.md stage C): the matrices,
# the pose, the laying down, a texture's header, the index; --install reads the default look from an install.
#   build\bin\hero_body_selftest.exe [--install <game dir>]
tsv_selftest(hero_body_selftest)
target_compile_definitions(hero_body_selftest PRIVATE _CRT_SECURE_NO_WARNINGS)
# Whole-body slicing's geometry (src/game/MeshCut.h, docs/MESH-CUT.md): a skinned body split by planes, its caps and
# parts, on made-up meshes; --picture draws the made-up man cut up; --install cuts the samurai's own meshes.
#   build\bin\mesh_cut_selftest.exe [--picture <out.bmp> | --install <game dir> [--dump <prefix>] [--look <n>]]
tsv_selftest(mesh_cut_selftest)
target_compile_definitions(mesh_cut_selftest PRIVATE _CRT_SECURE_NO_WARNINGS)
# The fallen samurai's ragdoll (src/game/FallenRagdoll.h, docs/SPIRIT-CREATOR.md 6.3): flat ground, a slope,
# a step, the bones' lengths, the seeds, the ground's grid.
#   build\bin\fallen_ragdoll_selftest.exe
tsv_selftest(fallen_ragdoll_selftest)
# Heat at a contested place (src/game/Heat.h, docs/MACRO-LOOP.md 3.1): the inputs, the perks,
# the cooling and the clamp.
#   build\bin\heat_selftest.exe
tsv_selftest(heat_selftest)
# The economy (src/game/Economy.h, docs/MACRO-LOOP.md 5): trades by region, production by phase,
# the cap, Collect, the retake, a held raid and the fall cache, in the game's own craft items.
#   build\bin\economy_selftest.exe
tsv_selftest(economy_selftest)
# A village's morale and its Food (src/game/Morale.h, docs/MORALE.md): the four needs, up and down, the
# floor, a player who looks after nobody, feeding, hiring, the file, a death after a payment, the words.
# `--play` prints a few villages hour by hour.
#   build\bin\morale_selftest.exe
tsv_selftest(morale_selftest)
# The village table (src/game/Villages.h, docs/VILLAGES.md): villages.txt's village and vendor lines,
# every fallback, duplicates, the defaults (the economy's hash) and the write that reads back the same.
#   build\bin\villages_selftest.exe
tsv_selftest(villages_selftest)
# The village editor's cases (tests/data/village_cases.json): Villages.h, Economy.h, the territory book and
# the capture's lines against the same table tools/villages.html?test runs, so the two can't drift.
#   build\bin\village_cases_selftest.exe
tsv_selftest(village_cases_selftest SOURCE_DIR)
# The village capture's file (src/game/VillagesCapture.h): its lines, a second session added to a first
# with nothing lost, a drifted marker, the vendors near a place, the "here" spots.
#   build\bin\villages_capture_selftest.exe
tsv_selftest(villages_capture_selftest)
# The macro loop's two probes (docs/MACRO-PROBES.md): the craft bank's rules, its owed record and the
# fallback ledger (src/game/CraftBank.h), the one-shot ask (ProbeAsk.h), the follower probe's donors,
# order and verdicts (FollowerProbe.h).
#   build\bin\craft_bank_selftest.exe
tsv_selftest(craft_bank_selftest)
target_compile_definitions(craft_bank_selftest PRIVATE _CRT_SECURE_NO_WARNINGS)
# The people of a freed village (src/game/Dialogue.h, DialogueLines.h, InGameMenuTalk.h, docs/DIALOGUE.md):
# every node and every line reached, no dead ends, one-word answers, nothing offered that cannot be paid,
# a raid or a loss in the middle, the words' limits, no repeats while another line is true, the Talk page.
# And in play (DialoguePlay.h): dialogue.txt, who stands where and is looked at, the facts from the book,
# each request handed over once, a load, a raid or a loss in the middle, the memory over loads both ways.
# `--talk [n]` prints conversations to read.
#   build\bin\dialogue_selftest.exe
tsv_selftest(dialogue_selftest)
target_compile_definitions(dialogue_selftest PRIVATE _CRT_SECURE_NO_WARNINGS)
# The relief director (src/game/Reinforce.h, docs/MACRO-LOOP.md 3.2 and 8): reinforce.txt, no alarm
# no relief, the clock, the wave sizes, the sources, the verdicts, the Relief caller's limits.
#   build\bin\reinforce_selftest.exe
tsv_selftest(reinforce_selftest)
tsv_selftest(liberation_selftest)
# A new item without a stop (src/game/ItemBanner.h): item_banner.txt, the banner's text, and the
# pairing of a time stop, a reward screen and the HUD's card.
#   build\bin\item_banner_selftest.exe
tsv_selftest(item_banner_selftest)
# The game's own item grants blocked at the source (src/game/ItemGrants.h): items.txt, the gear
# kinds' groups and the verdict per grant.
#   build\bin\item_grants_selftest.exe
tsv_selftest(item_grants_selftest)
# The VR inventory's view of the game's inventory (src/game/GameInventory.h): inventory.txt, the
# gear bank followed from the setters' code, the snapshot's text and the Gear tab's redirect.
#   build\bin\game_inventory_selftest.exe
tsv_selftest(game_inventory_selftest)
# The camp catalogue (src/game/Camps.h, docs/CAMPS-AND-FORTRESSES.md).
tsv_selftest(camps_selftest)

# Resolve shown in real time (src/game/ResolveHud.h): mushin.txt's `resolve_hud`, when the
# mod's change is played through the game's setter, and the pips' text and time.
#   build\bin\resolve_hud_selftest.exe
tsv_selftest(resolve_hud_selftest)
# Ki, the mod's own resource in keys (src/game/Ki.h, KI-SYSTEM-DESIGN.md stage 1): the pool, the
# gains, the regen and floor, ki.txt, the refusal's texts and the readout.
#   build\bin\ki_selftest.exe
tsv_selftest(ki_selftest)
# The gadgets paid with Ki (src/game/GadgetKi.h): whose price each kind is, which changes of a count
# are a use, how many can be paid, what is shown, and the two loans.
#   build\bin\gadget_ki_selftest.exe
tsv_selftest(gadget_ki_selftest)
# Genjutsu (src/game/Genjutsu.h, docs/JUTSU.md 2.2): the spared killing hit, the trigger and its
# grace, the killer's judgement, the swap's geometry, the blink, the sign and the cost.
#   build\bin\genjutsu_selftest.exe
tsv_selftest(genjutsu_selftest)

# Shuradō: Kanashibari, the secret jutsu (src/game/Kanashibari.h): kanashibari.txt, the ring, the
# slide, the frontal parry, Ki per kill, why it closes, the Shura look, the sign and the spell row;
# who it takes (kana_targets) and the realm's look (src/render/RealmMath.h): its fade, the bodies'
# capsules, the crows, leaves and smoke, the projection and the made frame's hold.
#   build\bin\kanashibari_selftest.exe
tsv_selftest(kanashibari_selftest)

# Ikazuchi, the lightning (src/game/Ikazuchi.h) and its look (src/render/BoltMath.h): ikazuchi.txt,
# the aim's cone, II's jumps, the splash's stun (never a boss or duelist), the cost only on a strike,
# the cast's life, the registration, one bolt for both eyes, the made frame's hold.
#   build\bin\ikazuchi_selftest.exe
tsv_selftest(ikazuchi_selftest)

# Onibi, the fire thrown by hand (src/game/Onibi.h), and the thrown arts' shared helpers
# (src/game/ArtHelp.h): onibi.txt, the throw from the hand's motion, the palm, the carrier, the look.
#   build\bin\onibi_selftest.exe
tsv_selftest(onibi_selftest)
# Tsukumo, the ghost kunai (src/game/Tsukumo.h): tsukumo.txt, the ring and its strikes, who they go
# at, how the ring keeps clear of the hands and the view, the carrier.
#   build\bin\tsukumo_selftest.exe
tsv_selftest(tsukumo_selftest)

# The jutsu's synthesized sounds (src/game/JutsuSynth.h): lengths, peaks, silent ends, the ticks'
# rising pitch, the drone's seamless loop, the pan and the WAV. `--write-wavs <dir>` writes each
# (docs/jutsu-sounds/).
#   build\bin\jutsu_synth_selftest.exe
tsv_selftest(jutsu_synth_selftest)

# Urami, the blade's grudge (src/game/Urami.h; docs/JUTSU-TREE.md 2.3): urami.txt, Chi-Homura's
# fire as Urami's, the marks and the burst, Ki for a burst, hits to kill while lit, the flare, the
# hum, and the II and III upgrades' pure parts.
#   build\bin\urami_selftest.exe
tsv_selftest(urami_selftest)

# Sumigakure, the ink smoke (src/game/Sumigakure.h; docs/JUTSU-TREE.md 2.3): sumigakure.txt, how long
# it lasts and what ends it, the enemies' noticing in it, and its look (the painter's, the wisps).
#   build\bin\sumigakure_selftest.exe
tsv_selftest(sumigakure_selftest)
# Gofu, the ward (src/game/jutsu/Gofu.h, docs/JUTSU-TREE.md 2.3): gofu.txt, the talismans a cast
# raises, only a blow that lands burning one (the game's estimates of it none), the heavy blow, the
# break, the fade, the drop, Kaeshi's stagger and Kekkai's stub, who goes first of the lethal guards,
# the talismans' looks and their burst, its sounds.
#   build\bin\gofu_selftest.exe
tsv_selftest(gofu_selftest)
# Bunshin, the shadow double (src/game/jutsu/ShadowDouble.h): ghost_host.txt's words, the ranks, the
# echoes counted one a swing, the other enemy picked, the time and the end, its look. Run:
#   build\bin\shadow_double_selftest.exe
tsv_selftest(shadow_double_selftest)
# Gofu's paper talismans drawn (src/render/Paper.cpp, shaders/paper.hlsl) on the software device: the
# paper, its letter, the burn, the depth's cut, the made frame's hold. PAPER_DUMP=<file.ppm> writes the
# picture to look at.
#   build\bin\paper_selftest.exe
add_executable(paper_selftest tests/paper_selftest.cpp src/render/Paper.cpp src/render/ShaderSet.cpp)
target_include_directories(paper_selftest PRIVATE src "${TSV_SHADER_GEN}")
add_dependencies(paper_selftest tsv_shaders)
target_compile_definitions(paper_selftest PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX=)
target_compile_options(paper_selftest PRIVATE /permissive- /utf-8 /W3)
target_link_libraries(paper_selftest PRIVATE d3d12 d3dcompiler dxgi gdi32)
set_target_properties(paper_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)
# The jutsu effects' preview (tools/jutsu_fx_preview, docs/JUTSU-FX.md): Ikazuchi's lightning, the Iai
# Flash's steel, the fire of Chi-Homura, Onibi and Hitodama, Gofu's talismans and a block's sparks drawn
# by the headset's own painters over a made-up scene with a game-like depth buffer, into PNGs. Not a
# test, run by hand:
#   build\bin\jutsu_fx_preview.exe <folder> [--prefix p] [--only name] [--both] [--hw --bench 30]
add_executable(jutsu_fx_preview tools/jutsu_fx_preview/jutsu_fx_preview.cpp src/render/Bolt.cpp
    src/render/Flame.cpp src/render/Paper.cpp src/render/Sparks.cpp src/render/FxDepth.cpp src/render/ShaderSet.cpp)
target_include_directories(jutsu_fx_preview PRIVATE src "${TSV_SHADER_GEN}")
add_dependencies(jutsu_fx_preview tsv_shaders)
target_compile_definitions(jutsu_fx_preview PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX= _CRT_SECURE_NO_WARNINGS)
target_compile_options(jutsu_fx_preview PRIVATE /permissive- /utf-8 /W3)
target_link_libraries(jutsu_fx_preview PRIVATE d3d12 d3dcompiler dxgi gdi32)
set_target_properties(jutsu_fx_preview PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)
# Hitodama, the soul flame (src/game/jutsu/Hitodama.h, docs/JUTSU-TREE.md 2.3): hitodama.txt, full
# health refused, the heal over its time (never past the most, a hit taken not undone), II's slain
# near, III's slow mend, the soul flames' paths and their look, and its sound.
#   build\bin\hitodama_selftest.exe
tsv_selftest(hitodama_selftest)

# The switch-file migration (src/core/SwitchMigrate.h): an older version's shipped default brought
# up to today's, tuned values kept with today's new words added, the player's own and .off left.
#   build\bin\switch_migrate_selftest.exe
tsv_selftest(switch_migrate_selftest)

# The jutsu loadout (src/game/JutsuLoadout.h): jutsu_loadout.txt, the first-run loadout, the gate,
# equip and take off, the secret found, the record, the signs in words and the VR menu's Jutsu
# page; the panels' UTF-8 letters (src/debug/DebugPanel.h).
#   build\bin\jutsu_loadout_selftest.exe
tsv_selftest(jutsu_loadout_selftest)
# The player's own sign chains and the jutsu levels (src/game/JutsuSigns.h, docs/JUTSU-SIGNS.md): the
# defaults, reserved and unique first signs, settling a newcomer, the tables a level a row driven through
# the clap's recognizer (rank I casts at once, rank II waits), the recording, the record's lines, and
# hand_signs.txt's migration.
#   build\bin\jutsu_signs_selftest.exe
tsv_selftest(jutsu_signs_selftest)
# The skill tree (src/game/SkillTree.h, SkillTreeSave.h, SkillSynth.h): the nodes, learn and respec,
# the deeds, the save's files, the VR menu's Skills page walked through. `--preview <dir>` writes its
# pictures for tools/menu_ink_image.py, `--write-wav <file>` the "learned" chime.
#   build\bin\skill_tree_selftest.exe
tsv_selftest(skill_tree_selftest SOURCES src/debug/WideGlyphs.cpp)
target_compile_definitions(skill_tree_selftest PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
# xrEndFrame's time by the frame's layers, the swapchain ledger and the stall guard
# (src/xr/LayerStall.h, docs/XR-ENDFRAME-STALL.md).
#   build\bin\layer_stall_selftest.exe
tsv_selftest(layer_stall_selftest)
# The game's frame-rate cap on its present path and the stall backoff (src/xr/FpsCap.h,
# docs/XR-ENDFRAME-STALL.md).
#   build\bin\fps_cap_selftest.exe
tsv_selftest(fps_cap_selftest)
# The headset's refresh rate asked of the runtime (never lower) and the loop's 10 s check
# (src/xr/RefreshRate.h, headset_rate.txt).
#   build\bin\refresh_rate_selftest.exe
tsv_selftest(refresh_rate_selftest)
# When the headset's eyes are drawn again and when the images drawn before are sent
# (src/xr/EyeRedraw.h, eye_redraw.txt, docs/FRAME-TIME.md).
#   build\bin\eye_redraw_selftest.exe
tsv_selftest(eye_redraw_selftest)
# The frame-time meter: the GPU's stamps, the threads' busy shares, a pair's command lists
# (src/core/FrameTime.h, perf_meter.txt, docs/FRAME-TIME.md).
#   build\bin\frame_time_selftest.exe
tsv_selftest(frame_time_selftest)
# The meter itself (src/platform/FrameTimeMeter.cpp) on the software device: the stamps round the
# mod's lists, a pair's lists run with stamps between them and read back, the threads' line.
#   build\bin\frame_time_gpu_selftest.exe
tsv_selftest(frame_time_gpu_selftest SOURCES src/platform/FrameTimeMeter.cpp)
target_compile_definitions(frame_time_gpu_selftest PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX=)
target_link_libraries(frame_time_gpu_selftest PRIVATE d3d12 dxgi)
# The OpenXR suggested bindings for every controller profile (src/xr/ControllerBindings.h,
# docs/STEAM-FRAME.md, controller_profiles.txt).
#   build\bin\controller_bindings_selftest.exe
tsv_selftest(controller_bindings_selftest)
# Native stereo's workstream C (src/game/StereoHistory.h, docs/NATIVE-STEREO.md B12-C): its
# words, the places' bytes (and in the exe when it is there), present keying, the pace, the
# hang guard and eye_size=.
#   build\bin\stereo_history_selftest.exe
tsv_selftest(stereo_history_selftest)
# Native stereo's frame rate (src/game/StereoPerf.h, docs/NATIVE-STEREO.md B13-perf): its
# words, shadow_all's rule, the steps' clock, the tick and the GPU windows, the verdict.
#   build\bin\stereo_perf_selftest.exe
tsv_selftest(stereo_perf_selftest)
# Native stereo's eyes in parallel (src/game/StereoAsync.h, docs/NATIVE-STEREO.md B13-async):
# its words, when step 46 helps and its bounds, the gather's clock, and the places in the exe.
#   build\bin\stereo_async_selftest.exe
tsv_selftest(stereo_async_selftest)
# The native stereo profile (src/game/StereoProfile.h, docs/NATIVE-STEREO.md B13-profile): its
# words, when it is in force, the layers it replaces, the sun's near cascade splits, the bytes.
#   build\bin\stereo_profile_selftest.exe
tsv_selftest(stereo_profile_selftest)
tsv_selftest(feature_order_selftest SOURCE_DIR)
tsv_selftest(task_graph_gate_selftest SOURCE_DIR)
# P6: the fade's one owner (FadeArbiter.h with xr/Fade.h's OwnedFader) and the pad presses'
# observer (PadPressArbiter.h).
tsv_selftest(fade_arbiter_selftest)
tsv_selftest(pad_press_arbiter_selftest)
# The people section of battlefield.txt's probe (src/game/NpcTrace.h, docs/NPC-SPAWN-TRACE.md).
tsv_selftest(npc_trace_selftest)
# The blade cleaning system (BladeCleaning.h): the flick, the arm wipe's spine rule, the state.
tsv_selftest(blade_cleaning_selftest)
# The memory gate (src/core/GameWrite.h, docs/MEMORY-SAFETY.md): the guard logic, and every raw write
# into game memory in src/ classified in tests/memory_gate_allowlist.h: build\bin\memory_gate_selftest.exe
tsv_selftest(memory_gate_selftest SOURCE_DIR SOURCES src/core/GameWrite.cpp)
# The small-block heap's net (src/game/HeapNet.h): build\bin\heap_net_selftest.exe
tsv_selftest(heap_net_selftest)
# The small-block heap's tripwire (src/game/HeapWatch.h): build\bin\heap_watch_selftest.exe
tsv_selftest(heap_watch_selftest)

# Offline checks for the back slot for a taken enemy weapon (header only: BackSlot.h, back_slot.txt;
# its zone, the let-go, how each kind hangs, the record's line) and the gadget belt beside the gourd
# (TorsoGadgets.h kPlaces, ClaimBelt). Run: build/bin/backslot_selftest.exe
add_executable(backslot_selftest tests/backslot_selftest.cpp)
target_include_directories(backslot_selftest PRIVATE src)
target_compile_options(backslot_selftest PRIVATE /permissive- /utf-8 /W3)
set_target_properties(backslot_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# The two slots and the two hands: ForeignWeaponGame.cpp itself against stand-ins for the game's code
# (bout 368). Run: build\bin\two_slots_selftest.exe
tsv_selftest(two_slots_selftest SOURCES src/game/ForeignWeaponGame.cpp)
target_compile_definitions(two_slots_selftest PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)

# Offline checks for the walk-up interactions (Walkup.h): the btnk natives' bytes, the answers to
# the game's reads, the cut's direction, the text-id table, walkup.txt, bamboo repeat. Run:
#   build\bin\walkup_selftest.exe
tsv_selftest(walkup_selftest)

# Offline checks for the shared save-folder backup (src/game/SaveBackup.h): a locked file fails an
# attempt and its partial folder goes, the retries, the backup names, the pruning to the newest 10
# (the live save never touched), the empty folders removed. Run:
#   build\bin\save_backup_selftest.exe
tsv_selftest(save_backup_selftest)

# EnemyAI: who an enemy is, his slot, which thrown targets may be taken, and the kunai's pick
# (EnemyAI.h, EnemyAITargets.h; docs/ENEMY-AI.md). Run: build/bin/enemy_ai_selftest.exe
tsv_selftest(enemy_ai_selftest)

# EnemyAI's React part: one answer at a swing's start (guard, dodge, soft parry, chased into a parry)
# and one outcome at the blade's contact (EnemyAIReact.h; docs/ENEMY-REACTIONS.md). Run:
#   build\bin\enemy_react_selftest.exe
tsv_selftest(enemy_react_selftest)

# Who guards, since when and why: an enemy's guard as an episode (answered, no blade came, by itself)
# and the samurai's own (CombatStates.h; docs/COMBAT-STATES.md). Run:
#   build\bin\combat_states_selftest.exe
tsv_selftest(combat_states_selftest)

# xr_capture.txt: the headset's view for recordings (src/xr/XrCaptureMath.h, src/xr/XrCapture.cpp,
# shaders/xr_capture.hlsl, docs/XR-CAPTURE.md): the words, pacing, ring, crop and the layers' maths. Run:
#   build\bin\xr_capture_selftest.exe
tsv_selftest(xr_capture_selftest SOURCE_DIR)

# xr_capture.txt's composite drawn on the software device (src/render/XrCaptureDraw.cpp,
# shaders/xr_capture.hlsl): a projection view 1:1, a quad and a cylinder the right way round, their
# blend, against src/xr/XrCaptureMath.h. Run:
#   build\bin\xr_capture_draw_selftest.exe
add_executable(xr_capture_draw_selftest tests/xr_capture_draw_selftest.cpp src/render/XrCaptureDraw.cpp
               src/render/ShaderSet.cpp)
target_include_directories(xr_capture_draw_selftest PRIVATE src "${TSV_SHADER_GEN}")
add_dependencies(xr_capture_draw_selftest tsv_shaders)
target_compile_definitions(xr_capture_draw_selftest PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX=)
target_compile_options(xr_capture_draw_selftest PRIVATE /permissive- /utf-8 /W3)
target_link_libraries(xr_capture_draw_selftest PRIVATE d3d12 d3dcompiler dxgi)
set_target_properties(xr_capture_draw_selftest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${OUTPUT_DIR}"
)

# The start-up watch's decisions (src/platform/StartupWatch.h, docs/STARTUP-HANG.md). Run:
#   build\bin\startup_watch_selftest.exe
tsv_selftest(startup_watch_selftest)
