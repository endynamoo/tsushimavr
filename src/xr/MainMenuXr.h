#pragma once

#ifndef XR_USE_PLATFORM_D3D12
#define XR_USE_PLATFORM_D3D12
#endif
#ifndef XR_USE_GRAPHICS_API_D3D12
#define XR_USE_GRAPHICS_API_D3D12
#endif
#include <windows.h>
#include <d3d12.h>
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

#include <cstdint>
#include <string>

// The VR main menu's headset side (docs/VR-MAIN-MENU.md): what HeadTracking.cpp sends instead
// of the seamless boot's black quad. The realm (xr/MenuRealmLayer.h) is a projection layer of
// its own; the menu's panel and lasers are quads over it (xr/MenuPanelLayer.h), with what
// game/VrMainMenuGame.h says. XR thread only.
namespace tsv::xr::mainmenuxr {

inline constexpr uint32_t kMostLayers = 4;  // the realm, the panel, two lasers

// After the swapchains: the realm's (and the panel's) device, session and sizes.
void Init(ID3D12Device* device, ID3D12CommandQueue* queue, XrSession session, DXGI_FORMAT format,
          uint32_t eyeWidth, uint32_t eyeHeight, const std::wstring& dir);

// The realm is wanted this launch (the seamless boot is on): its pipeline right after the blit.
bool RealmWanted();
// The realm's pipeline (MakePipelines, named "menu_realm").
bool MakeRealm();
// The 3D lobby in the realm (render/MenuLobby.h; main_menu.txt `lobby 3d|flat`, 3d with no line):
// its pipelines and meshes (MakePipelines, named "menu_lobby", made before the realm's).
bool LobbyWanted();
bool MakeLobby();

// Each frame while the seamless boot holds (where the black quad went): the layers to send
// instead, in `out` (`room` at most): the realm, or `black` (the caller's black quad, or null)
// when the realm is not drawn, and the menu's panel and lasers over it while the menu is up.
// 0: nothing of its own, the caller sends the black quad. `floorHeight`: the LOCAL space's
// origin above the real floor (NaN when not known).
uint32_t Layers(const XrView views[2], XrSpace space, float floorHeight, const XrCompositionLayerBaseHeader* black,
                const XrCompositionLayerBaseHeader** out, uint32_t room);

// In play, the in-game VR menu's panel and lasers (game/InGameMenuGame.h), over the projection or
// the floating screen: their quads in `out` (`room` at most, 3 used). 0 while it is not up.
uint32_t InGameLayers(XrSpace space, const XrCompositionLayerBaseHeader** out, uint32_t room);

// The boot's cover (the realm or the black) was in the headset at the last frame: the menu may
// show and take the hands.
bool BootShown();
// The panel swapchain's byte order (the canvas is drawn in it).
bool Bgra();

void Destroy();

}  // namespace tsv::xr::mainmenuxr
