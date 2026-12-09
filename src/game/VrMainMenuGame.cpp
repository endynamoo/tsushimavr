#include "game/VrMainMenuGame.h"

#include <windows.h>

#include <cmath>
#include <mutex>
#include <string>
#include <vector>

#include "common/Log.h"
#include "game/VrMainMenu.h"
#include "game/VrMainMenuPanel.h"

namespace tsv::vrmainmenu {
namespace {

namespace dp = tsv::debugpanel;

std::mutex g_mutex;  // the machine and what the game's thread tells the panel

// The XR thread's.
Machine g_machine;
bool g_open = false;
bool g_placed = false;  // the panel stands somewhere (placed at the first frame with the head)
bool g_panelFailed = false;
prompt::Panel g_panel;
Follow g_follow;
dp::Canvas g_canvas;
bool g_dirty = true;
bool g_bgra = false;
Hand g_hands[2];
int g_dotKey[2] = {-1, -1};  // where each dot was drawn (to redraw only when it moves)
vrmenu::Ray g_rays[2];
float g_rayLength[2] = {0.0f, 0.0f};
float g_eye[3] = {};

const char* HandName(int hand) {
    return hand == 0 ? "the left hand's laser" : hand == 1 ? "the right hand's laser" : "the stick and A";
}

// The game's thread and the control thread tell the panel something (under g_mutex).
std::string g_pendingStatus;
bool g_pendingRefuse = false;

void Open(const char* why) {
    g_machine.Open(false, false, {});
    g_open = true;
    g_placed = false;
    g_dirty = true;
    g_dotKey[0] = g_dotKey[1] = -1;
    Log("vr main menu: SHOWN (%s): the panel 1.2 m ahead; the lasers on both hands (trigger clicks), the sticks "
        "move the highlight, A clicks, B goes back",
        why);
}

}  // namespace

XrOut XrUpdate(const XrIn& in) {
    XrOut out;
    std::lock_guard lock(g_mutex);
    if (!in.realm || g_panelFailed) {
        if (g_open) {
            g_open = false;
            Log("vr main menu: hidden (%s)", g_panelFailed ? "its panel could not be made" : "the realm lifted");
        }
        return out;
    }
    if (!g_open) Open("the realm is up");
    if (!g_pendingStatus.empty()) {
        if (g_pendingRefuse) {
            g_machine.Refuse(g_pendingStatus);
        } else {
            g_machine.SetStatus(g_pendingStatus);
        }
        g_pendingStatus.clear();
        g_pendingRefuse = false;
        g_dirty = true;
    }
    // Where it stands: placed at the first frame with the head, and brought round when the
    // player has looked away for a second.
    if (in.headValid) {
        float fx = 0.0f, fz = -1.0f;
        LevelForward(in.headQ, &fx, &fz);
        float px = 0.0f, pz = -1.0f;
        PanelForward(g_panel, &px, &pz);
        if (!g_placed || g_follow.Update(fx, fz, px, pz, in.dt)) {
            g_panel = Place(in.head, fx, fz);
            Log("vr main menu: the panel %s at (%.2f, %.2f, %.2f)", g_placed ? "comes round" : "is placed",
                g_panel.centre[0], g_panel.centre[1], g_panel.centre[2]);
            g_placed = true;
        }
        for (int i = 0; i < 3; ++i) g_eye[i] = in.head[i];
    }
    if (!g_placed) return out;
    out.shown = true;

    Input input;
    for (int h = 0; h < 2; ++h) {
        float distance = 0.0f;
        input.hand[h] = Aim(g_panel, in.ray[h], in.trigger[h], &distance);
        g_rays[h] = in.ray[h];
        g_rayLength[h] = input.hand[h].onPanel ? distance : kLaserFree;
        g_hands[h] = input.hand[h];
        const int key = input.hand[h].onPanel ? static_cast<int>(input.hand[h].u * 480.0f) * 1000 +
                                                     static_cast<int>(input.hand[h].v * 320.0f)
                                               : -1;
        if (key != g_dotKey[h]) {
            g_dotKey[h] = key;
            g_dirty = true;
        }
    }
    input.stickY = in.stickY;
    input.a = in.a;
    input.b = in.b;
    const Page before = g_machine.page();
    const Output o = g_machine.Update(input);
    if (o.changed) g_dirty = true;
    for (int h = 0; h < 2; ++h) {
        if (o.hoverTick[h]) {
            out.pulse[h] = 0.15f;
            out.pulseNs[h] = 10000000;
        }
    }
    if (o.clicked != Item::None) {
        const int hand = o.clickHand >= 0 && o.clickHand < 2 ? o.clickHand : 1;
        out.pulse[hand] = o.refused ? 0.3f : 0.6f;
        out.pulseNs[hand] = o.refused ? 15000000 : 30000000;
        Log("vr main menu: %s clicked with %s%s", ItemName(o.clicked), HandName(o.clickHand),
            o.refused ? " (greyed: nothing)" : "");
    }
    if (g_machine.page() != before) {
        Log("vr main menu: page %s -> %s", PageName(before), PageName(g_machine.page()));
    }
    if (o.action != Action::None) {
        Log("vr main menu: pick: %s%s", ActionName(o.action),
            o.slot >= 0 ? (" (slot " + std::to_string(o.slot) + ")").c_str() : "");
    }
    // The picture.
    if (g_bgra != in.bgra || g_canvas.width != kWidth) {
        g_bgra = in.bgra;
        g_canvas = dp::Canvas(kWidth, kHeight, g_bgra);
        g_dirty = true;
    }
    if (g_dirty) Draw(&g_canvas, g_machine, g_hands);
    return out;
}

const uint32_t* Pixels(bool* changed) {
    std::lock_guard lock(g_mutex);
    if (changed) *changed = g_dirty;
    return g_open && g_canvas.width == kWidth ? g_canvas.pixels.data() : nullptr;
}

void PixelsSent() {
    std::lock_guard lock(g_mutex);
    g_dirty = false;
}

bool PanelPose(float position[3], float orientation[4], float size[2]) {
    std::lock_guard lock(g_mutex);
    if (!g_open) return false;
    QuadPose(g_panel, position, orientation, size);
    return true;
}

int Lasers(float position[2][3], float orientation[2][4], float size[2][2]) {
    std::lock_guard lock(g_mutex);
    if (!g_open) return 0;
    int n = 0;
    for (int h = 0; h < 2; ++h) {
        prompt::Panel strip;
        if (!vrmenu::RayStrip(g_rays[h], g_rayLength[h], g_eye, &strip)) continue;
        QuadPose(strip, position[n], orientation[n], size[n]);
        ++n;
    }
    return n;
}

void PanelFailed() {
    std::lock_guard lock(g_mutex);
    if (!g_panelFailed) Log("vr main menu: its panel could not be made: no menu this launch");
    g_panelFailed = true;
}

}  // namespace tsv::vrmainmenu
