# The lobby's preview tool (tools/lobby_preview/lobby_preview.cpp): NOT part of the mod's build.
# It draws the VR main menu's 3D lobby (src/render/MenuLobby.h, shaders/menu_lobby.hlsl: the very
# mesh and the very shader the headset gets) on the software device into PNGs, to judge an art
# pass without the headset or the game. Build it on its own:
#   cmake -S tools/lobby_preview -B <a scratch folder> -G "Visual Studio 18 2026" -A x64
#   cmake --build <the scratch folder> --config Release
#   <the scratch folder>/Release/lobby_preview.exe shaders <an output folder>
cmake_minimum_required(VERSION 3.20)
project(lobby_preview CXX)
set(CMAKE_CXX_STANDARD 20)
add_executable(lobby_preview lobby_preview.cpp)
target_include_directories(lobby_preview PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../../src)
target_compile_definitions(lobby_preview PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
target_compile_options(lobby_preview PRIVATE /utf-8 /W3)
target_link_libraries(lobby_preview PRIVATE d3d11 d3dcompiler dxgi windowscodecs ole32)
