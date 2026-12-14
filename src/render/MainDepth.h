#pragma once

#include <cstdint>
#include <string>

#include "render/GameDepth.h"
#include "render/NativeStereo.h"

struct ID3D12Device;
struct ID3D12Resource;
struct IUnknown;

// The game's main depth buffer, found at run time, for native stereo (native_stereo.txt,
// docs/NATIVE-STEREO.md), and the switch's state.
//
// How it is found (draw_trace_1.log, docs/GAME-DEPTH-PLAN.md 1.1): the main view's depth is the
// 2560x1440 (the backbuffer's size) D32_FLOAT_S8X24_UINT buffer that the game clears with depth AND
// stencil once a frame; the late overlay's buffer of the same size is cleared with depth only,
// and the shadow maps are D32_FLOAT. Two read-only hooks: ID3D12Device::CreateDepthStencilView (21)
// remembers which resource each depth view handle points at (only for that format), and
// ID3D12GraphicsCommandList::ClearDepthStencilView (47) takes the resource of a clear with both
// flags. Both call the original first with the same arguments; nothing of the game's changes.
// They are installed only when native_stereo.txt or game_depth.txt (the gadget meshes behind the
// game's surfaces, render/GameDepth.h, docs/GADGET-RENDER-PLAN.md) is there when the game starts.
namespace tsv::maindepth {

// Reads native_stereo.txt and game_depth.txt once (game start).
void Init(const std::wstring& dir);
bool HooksOn();
// native_stereo.txt was there at start (its pipeline is worth making).
bool StereoAtStart();

// game_depth.txt as it is now (off unless it is there and the hooks are on).
gamedepth::FileSettings GameDepth();
// The state and the way for this present's copy: native stereo's when it wants one, else
// game_depth.txt's. False: no copy.
bool CopyState(uint32_t* state, bool* byBuffer);

void HookDevice(ID3D12Device* device);
void HookList(IUnknown* list);

// Reads the file again (deleted: off; there: its settings), at most twice a second. Any thread.
void Poll();
nativestereo::Settings Current();

// Whether the depth copy should be made at present: native_stereo.txt is there with
// depth_state=, or game_depth.txt is there.
bool CopyWanted();
// The main depth with a reference the caller releases, if one was seen in the last second that
// belongs to an image of this size (the same size, or its render size under the game's upscaler
// with game_depth.txt's scaled=1: gamedepth::DepthFitsImage); else null.
ID3D12Resource* Acquire(uint32_t width, uint32_t height);
// game_depth.txt's occluders=keep (the stand-in shapes drawn even with the game's depth).
bool OccludersKept();
// game_depth.txt's light=game (the default): the gadgets lit from the game's sun or moon.
bool GameLight();
// The capture's report after each present (render/FrameCapture.cpp).
void NoteCopy(bool copied);
// Whether the camera should render the middle view: native stereo wants copies and they are
// being made (one in the last second). The headset still checks each image for its depth.
bool Active();

}  // namespace tsv::maindepth
