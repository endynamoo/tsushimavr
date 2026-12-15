#pragma once

#include <string>

#include "xr/VrUi.h"

// vr_ui.txt as last read, for the parts of the VR UI rework outside the HUD's and the banners'
// own readers (xr/HudLayer.cpp, xr/DebugPanelLayer.cpp): the wrist (R7), the controls guide's
// distance (R8), the in-game menu's glide (R9), the prompt line's words (R11). Any thread; the
// file is looked at once a second at most, and each change is logged with one line.
namespace tsv::vrui {

Settings Current(const std::wstring& dir);

}  // namespace tsv::vrui
