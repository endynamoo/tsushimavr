// Offline checks for the controller binding tables (src/xr/ControllerBindings.h,
// docs/STEAM-FRAME.md): every path is a component the profile has (the Khronos registry's
// xr.xml; the Steam Frame's from Valve's input page), every action sits on the hand the mod reads
// it on, and every action is bound on every profile, with and without dpad binding, or has a
// written fallback.
//
//   build\bin\controller_bindings_selftest.exe

#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "xr/ControllerBindings.h"

using namespace tsv::bindings;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const std::string& name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s\n", name.c_str());
    }
}

// A component: "L:" left only, "R:" right only, else both hands.
struct Components {
    const char* profile;
    std::vector<const char*> list;
};

const std::vector<Components>& Registry() {
    static const std::vector<Components> r = {
        {"/interaction_profiles/oculus/touch_controller",
         {"L:/input/x/click", "L:/input/x/touch", "L:/input/y/click", "L:/input/y/touch",
          "L:/input/menu/click", "R:/input/a/click", "R:/input/a/touch", "R:/input/b/click",
          "R:/input/b/touch", "R:/input/system/click", "/input/squeeze/value",
          "/input/trigger/value", "/input/trigger/touch", "/input/thumbstick",
          "/input/thumbstick/x", "/input/thumbstick/y", "/input/thumbstick/click",
          "/input/thumbstick/touch", "/input/thumbrest/touch", "/input/grip/pose",
          "/input/aim/pose", "/output/haptic"}},
        {"/interaction_profiles/valve/index_controller",
         {"/input/system/click", "/input/system/touch", "/input/a/click", "/input/a/touch",
          "/input/b/click", "/input/b/touch", "/input/squeeze/value", "/input/squeeze/force",
          "/input/trigger/click", "/input/trigger/value", "/input/trigger/touch",
          "/input/thumbstick", "/input/thumbstick/x", "/input/thumbstick/y",
          "/input/thumbstick/click", "/input/thumbstick/touch", "/input/trackpad",
          "/input/trackpad/x", "/input/trackpad/y", "/input/trackpad/force",
          "/input/trackpad/touch", "/input/grip/pose", "/input/aim/pose", "/output/haptic"}},
        {"/interaction_profiles/htc/vive_controller",
         {"/input/system/click", "/input/squeeze/click", "/input/menu/click",
          "/input/trigger/click", "/input/trigger/value", "/input/trackpad", "/input/trackpad/x",
          "/input/trackpad/y", "/input/trackpad/click", "/input/trackpad/touch",
          "/input/grip/pose", "/input/aim/pose", "/output/haptic"}},
        {"/interaction_profiles/microsoft/motion_controller",
         {"/input/menu/click", "/input/squeeze/click", "/input/trigger/value",
          "/input/thumbstick", "/input/thumbstick/x", "/input/thumbstick/y",
          "/input/thumbstick/click", "/input/trackpad", "/input/trackpad/x", "/input/trackpad/y",
          "/input/trackpad/click", "/input/trackpad/touch", "/input/grip/pose", "/input/aim/pose",
          "/output/haptic"}},
        {"/interaction_profiles/hp/mixed_reality_controller",
         {"L:/input/x/click", "L:/input/y/click", "R:/input/a/click", "R:/input/b/click",
          "/input/menu/click", "/input/squeeze/value", "/input/trigger/value",
          "/input/thumbstick", "/input/thumbstick/x", "/input/thumbstick/y",
          "/input/thumbstick/click", "/input/grip/pose", "/input/aim/pose", "/output/haptic"}},
        {"/interaction_profiles/bytedance/pico4_controller",
         {"L:/input/x/click", "L:/input/x/touch", "L:/input/y/click", "L:/input/menu/click",
          "L:/input/y/touch", "R:/input/a/click", "R:/input/a/touch", "R:/input/b/click",
          "R:/input/b/touch", "/input/system/click", "/input/squeeze/click",
          "/input/squeeze/value", "/input/trigger/click", "/input/trigger/touch",
          "/input/trigger/value", "/input/thumbstick", "/input/thumbstick/x",
          "/input/thumbstick/y", "/input/thumbstick/click", "/input/thumbstick/touch",
          "/input/grip/pose", "/input/aim/pose", "/output/haptic"}},
        {"/interaction_profiles/khr/simple_controller",
         {"/input/select/click", "/input/menu/click", "/input/grip/pose", "/input/aim/pose",
          "/output/haptic"}},
        // partner.steamgames.com/doc/steamhardware/steamframe/input (2026-12-15)
        {"/interaction_profiles/valve/frame_controller_valve",
         {"R:/input/a/touch", "R:/input/a/click", "R:/input/b/touch", "R:/input/b/click",
          "R:/input/x/touch", "R:/input/x/click", "R:/input/y/touch", "R:/input/y/click",
          "R:/input/menu/touch", "R:/input/menu/click", "L:/input/dpad_up/touch",
          "L:/input/dpad_up/click", "L:/input/dpad_left/touch", "L:/input/dpad_left/click",
          "L:/input/dpad_down/touch", "L:/input/dpad_down/click", "L:/input/dpad_right/touch",
          "L:/input/dpad_right/click", "L:/input/view/touch", "L:/input/view/click",
          "/input/system/touch", "/input/system/click", "/input/bumper/touch",
          "/input/bumper/click", "/input/squeeze/touch", "/input/squeeze/click",
          "/input/squeeze/value", "/input/trigger/touch", "/input/trigger/click",
          "/input/trigger/value", "/input/thumbstick/touch", "/input/thumbstick/click",
          "/input/thumbstick/x", "/input/thumbstick/y", "/input/thumbstick", "/input/grip/pose",
          "/input/aim/pose", "/output/haptic"}},
    };
    return r;
}

const Components* ComponentsOf(const char* profile) {
    for (const Components& c : Registry()) {
        if (std::strcmp(c.profile, profile) == 0) return &c;
    }
    return nullptr;
}

bool HasComponent(const Components& c, int hand, const std::string& sub) {
    for (const char* entry : c.list) {
        std::string e = entry;
        int only = -1;
        if (e.rfind("L:", 0) == 0) { only = 0; e = e.substr(2); }
        if (e.rfind("R:", 0) == 0) { only = 1; e = e.substr(2); }
        if (e == sub && (only < 0 || only == hand)) return true;
    }
    return false;
}

// The binding's path is valid for the profile (dpad: XR_EXT_dpad_binding's components on a
// trackpad or thumbstick the profile has; dpad_center on a trackpad only).
bool Valid(const Components& c, const Binding& b, std::string* why) {
    const int hand = HandOf(b.path);
    if (hand < 0) { *why = "not a hand path"; return false; }
    const std::string sub = std::string(b.path).substr(hand == 0 ? 15 : 16);
    for (const char* id : {"/input/trackpad", "/input/thumbstick"}) {
        const std::string pre = std::string(id) + "/dpad_";
        if (sub.rfind(pre, 0) == 0) {
            const std::string dir = sub.substr(pre.size());
            const bool pad = std::strcmp(id, "/input/trackpad") == 0;
            if (b.need != Need::Dpad) { *why = "a dpad path not marked Need::Dpad"; return false; }
            if (dir != "up" && dir != "down" && dir != "left" && dir != "right" &&
                !(pad && dir == "center")) {
                *why = "not a dpad component";
                return false;
            }
            if (!HasComponent(c, hand, id)) { *why = "the profile has no such pad"; return false; }
            return true;
        }
    }
    if (b.need == Need::Dpad) { *why = "Need::Dpad on a non-dpad path"; return false; }
    if (!HasComponent(c, hand, sub)) { *why = "not a component of the profile"; return false; }
    return true;
}

void PathsAreComponents() {
    for (const Profile& p : kProfiles) {
        const Components* c = ComponentsOf(p.path);
        Check(std::string("registry: ") + p.path + " has a component list", c != nullptr);
        if (!c) continue;
        std::set<std::string> seen;
        for (int i = 0; i < p.count; ++i) {
            const Binding& b = p.bindings[i];
            std::string why;
            const bool valid = Valid(*c, b, &why);
            Check(std::string(p.name) + ": " + ActName(b.act) + "=" + b.path + " (" + why + ")",
                  valid);
            const std::string key = std::string(ActName(b.act)) + b.path;
            Check(std::string(p.name) + ": no duplicate " + key, seen.insert(key).second);
            const int need = ReadHand(b.act);
            Check(std::string(p.name) + ": " + ActName(b.act) + " on the hand the mod reads it on (" +
                      b.path + ")",
                  need == 2 || HandOf(b.path) == need);
        }
    }
}

void EveryActionBoundOrFallback() {
    for (const Profile& p : kProfiles) {
        for (const bool dpad : {false, true}) {
            const std::vector<Binding> sel = Select(p, dpad);
            Check(std::string(p.name) + ": poses always bound",
                  Bound(sel, Act::HandPose) && Bound(sel, Act::AimPose) && Bound(sel, Act::Haptic));
            for (int a = 0; a < kActs; ++a) {
                const Act act = static_cast<Act>(a);
                const bool bound = Bound(sel, act);
                const Fallback* f = FindFallback(p.path, act, dpad);
                Check(std::string(p.name) + (dpad ? " (dpad)" : " (no dpad)") + ": " +
                          ActName(act) + " bound or has a fallback",
                      bound || f != nullptr);
                Check(std::string(p.name) + (dpad ? " (dpad)" : " (no dpad)") + ": " +
                          ActName(act) + " has no stale fallback",
                      !(bound && f != nullptr));
            }
        }
    }
    // Every fallback names a profile in the table.
    for (const Fallback& f : kFallbacks) {
        bool known = false;
        for (const Profile& p : kProfiles) known = known || std::strcmp(p.path, f.profile) == 0;
        Check(std::string("fallback for a known profile: ") + f.profile, known);
        Check(std::string("fallback has text: ") + f.profile, f.text && *f.text);
    }
}

void TouchIsFirstAndUnchanged() {
    Check("touch: first in the table",
          std::strcmp(kProfiles[0].path, "/interaction_profiles/oculus/touch_controller") == 0 &&
              kProfiles[0].extension == nullptr);
    // The 23 suggested bindings CreateActions had before 2026-12-15.
    Check("touch: 23 bindings as before", kProfiles[0].count == 23);
    Check("touch: no dpad", !UsesDpad(kProfiles[0]));
    Check("touch: the old horse-call thumb rest on both hands",
          Bound(Select(kProfiles[0], false), Act::RestTouch));
}

void ExtensionsAndNames() {
    int frame = 0;
    for (const Profile& p : kProfiles) {
        if (std::strcmp(p.path, "/interaction_profiles/valve/frame_controller_valve") == 0) {
            ++frame;
            Check("frame: needs XR_VALVE_frame_controller_interaction",
                  p.extension &&
                      std::strcmp(p.extension, "XR_VALVE_frame_controller_interaction") == 0);
        }
        if (std::strcmp(p.path, "/interaction_profiles/hp/mixed_reality_controller") == 0) {
            Check("hp: needs its extension",
                  p.extension && std::strcmp(p.extension, "XR_EXT_hp_mixed_reality_controller") == 0);
        }
        if (std::strcmp(p.path, "/interaction_profiles/bytedance/pico4_controller") == 0) {
            Check("pico: needs its extension",
                  p.extension && std::strcmp(p.extension, "XR_BD_controller_interaction") == 0);
        }
    }
    Check("frame: in the table once", frame == 1);
    Check("name: frame", std::strcmp(NameOf("/interaction_profiles/valve/frame_controller_valve"),
                                      "Steam Frame") == 0);
    Check("name: none", std::strcmp(NameOf("none"), "no controller") == 0);
    Check("name: unknown says the runtime remaps",
          std::strstr(NameOf("/interaction_profiles/sony/whatever"), "remaps") != nullptr);
}

void DpadSelection() {
    for (const Profile& p : kProfiles) {
        if (std::strcmp(p.path, "/interaction_profiles/htc/vive_controller") != 0) continue;
        const std::vector<Binding> with = Select(p, true);
        const std::vector<Binding> without = Select(p, false);
        bool centre = false, click = false;
        for (const Binding& b : with) {
            centre = centre || std::strstr(b.path, "dpad_center") != nullptr;
            click = click || std::strstr(b.path, "trackpad/click") != nullptr;
        }
        Check("vive (dpad): the pad centre is the stick click, not the whole pad", centre && !click);
        centre = click = false;
        for (const Binding& b : without) {
            centre = centre || std::strstr(b.path, "dpad_") != nullptr;
            click = click || std::strstr(b.path, "trackpad/click") != nullptr;
        }
        Check("vive (no dpad): no dpad path, the whole pad clicks", !centre && click);
        Check("vive: B on the menu button either way",
              Bound(with, Act::B) && Bound(without, Act::B));
        Check("vive: recenter (rstick) bound either way",
              Bound(with, Act::RStick) && Bound(without, Act::RStick));
    }
}

void ParseSwitch() {
    Check("switch: no file suggests every profile", !Parse(false, "").touchOnly);
    Check("switch: empty file suggests every profile", !Parse(true, "").touchOnly);
    Check("switch: touch", Parse(true, "touch\n").touchOnly);
    Check("switch: TOUCH any case", Parse(true, "  TOUCH # old\n").touchOnly);
    Check("switch: a comment only", !Parse(true, "# touch\n").touchOnly);
    Check("switch: another word", !Parse(true, "all\n").touchOnly);
}

}  // namespace

int main() {
    PathsAreComponents();
    EveryActionBoundOrFallback();
    TouchIsFirstAndUnchanged();
    ExtensionsAndNames();
    DpadSelection();
    ParseSwitch();
    std::printf("controller_bindings_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
