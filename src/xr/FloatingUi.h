#pragma once

// The floating UI (docs/FLOATING-UI.md), like the Cyberpunk 2077 VR mods: when the game is in
// a menu, its map, a loading screen, a cutscene or a dialogue, its whole image is shown on a
// big screen that stays put in the room, placed in front of the head when it opens; in play,
// the HUD's parts float at a comfortable depth (HudLayout.h). It is on unless
// no_floating_ui.txt is in the game folder.
//
// No game, D3D12 or OpenXR code here, so the placement can be tested on its own
// (tests/floating_ui_selftest.cpp). OpenXR axes: -Z is ahead, +Y up, metres.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

namespace tsv::floatui {

inline constexpr float kPi = 3.14159265f;
inline constexpr float kDeg = kPi / 180.0f;

// Why an image is not shown from the head (it goes on the screen instead). Each game image
// carries one (capture::RenderedView::why), so the switch is logged with its reason, and a
// headset test can tell a menu from a cutscene in the log.
enum class Why : uint8_t {
    Play = 0,    // the mod posed the gameplay camera from the head: no screen
    NoCamera,    // the game did not pose its main camera for this image: a menu, the map or
                 // a loading screen
    Scripted,    // the game's own camera (a cutscene, a dialogue, a scripted shot)
    Hold,        // cutscene_hold.txt
    Unfocused,   // the headset's session has no focus (the runtime's own menu, headset off)
    Unreadable,  // the gameplay camera was there but its numbers or the head could not be read
    Stale,       // the last pose the mod set is older than kStaleFrames images
    Waiting,     // posed from the head, but the game waits for the player: flat_ui.txt (FlatUi.h)
                 // or a game menu screen in play; the image after the UI pass is on the screen
};

inline const char* WhyName(Why why) {
    switch (why) {
        case Why::Play: return "play";
        case Why::NoCamera: return "menu, map or loading (no gameplay camera)";
        case Why::Scripted: return "cutscene or dialogue (the game's own camera)";
        case Why::Hold: return "cutscene_hold.txt";
        case Why::Unfocused: return "the headset has no focus";
        case Why::Unreadable: return "camera or head not readable";
        case Why::Stale: return "menu, map or loading (camera not posed for a while)";
        case Why::Waiting: return "the game waits for the player (a card, a prompt, a game menu in play)";
    }
    return "?";
}

// An image whose newest camera record is this many presented images older than the image
// itself was not posed by the mod: the game stopped calling the camera's SetPose, which is
// what a menu or a loading screen does. The game renders up to a few images ahead, and the
// camera hook runs once an image, so a handful of images is normal; 30 is a quarter to a half
// second, long enough that a hitch in play is not taken for a menu.
inline constexpr uint64_t kStaleFrames = 30;

inline bool Stale(uint64_t recordFrame, uint64_t targetFrame) {
    return targetFrame > recordFrame && targetFrame - recordFrame > kStaleFrames;
}

// --- The screen's numbers (floating_screen.txt) -------------------------------------------

struct ScreenSettings {
    float distance = 2.2f;     // m from the eyes to the screen (the axis of the curve)
    float width = 2.4f;        // m along the screen: about 62 degrees at 2.2 m
    bool curve = true;         // a cylinder around the eyes (XR_KHR_composition_layer_cylinder)
    // Degrees below the eyes, where the eyes rest when reading. 4 in bout 126 was too high
    // for the owner ("UI layout needs to be lower").
    float drop = 10.0f;
    float followAngle = 60.0f; // degrees looked away for followAfter before it glides back
    float followAfter = 2.0f;  // s (0: only when opened)
    float followMove = 0.75f;  // m the head moved away before it glides back
    float reopenGap = 1.0f;    // s closed before an opening places it again
    float smooth = 0.45f;      // s: how slowly it glides
    // Degrees tall at most, seen from the eyes. A tall image (the owner's 2688 x 2880, an eye's
    // size: the game lays its UI out for that 0.93:1 frame) at `width` is 2.4 x 2.57 m, 61 degrees
    // tall, +20 to -40 degrees. Past max_height it is made narrower to keep its shape (54: 2.10 x
    // 2.24 m, +17 to -37, but 48 degrees across and its text 13 % smaller, under the VR UI window
    // brief's 60 to 80 degrees, docs/VR-UI-WINDOW.md). 90 by default, so nothing is narrowed until
    // a headset test chooses; a 16:9 image (35 degrees tall) is never touched.
    float maxHeight = 90.0f;
};

inline float Clamp(float v, float lo, float hi) {
    // NAN (from a bad number) ends as lo.
    return v >= lo ? (v <= hi ? v : hi) : lo;
}

inline ScreenSettings Valid(ScreenSettings s) {
    const ScreenSettings d;
    if (!(s.distance == s.distance)) s.distance = d.distance;
    if (!(s.width == s.width)) s.width = d.width;
    s.distance = Clamp(s.distance, 0.8f, 10.0f);
    // Never wider than 120 degrees: past that the corners cannot be read without turning.
    s.width = Clamp(s.width, 0.5f, s.distance * 120.0f * kDeg);
    s.drop = Clamp(s.drop, -20.0f, 30.0f);
    s.followAngle = Clamp(s.followAngle, 20.0f, 180.0f);
    s.followAfter = Clamp(s.followAfter, 0.0f, 60.0f);
    s.followMove = Clamp(s.followMove, 0.2f, 10.0f);
    s.reopenGap = Clamp(s.reopenGap, 0.0f, 30.0f);
    s.smooth = Clamp(s.smooth, 0.05f, 3.0f);
    if (!(s.maxHeight == s.maxHeight)) s.maxHeight = d.maxHeight;
    s.maxHeight = Clamp(s.maxHeight, 20.0f, 120.0f);
    return s;
}

// floating_screen.txt: "name = number" lines, in any order; '#' or ';' starts a comment.
// An empty or missing file gives the defaults. Unknown names are left out.
inline ScreenSettings Parse(const std::string& text) {
    ScreenSettings s;
    size_t start = 0;
    while (start <= text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(start, end - start);
        start = end + 1;
        const size_t comment = line.find_first_of("#;");
        if (comment != std::string::npos) line.resize(comment);
        for (char& c : line) {
            if (c == '=' || c == ':' || c == '\t' || c == '\r') c = ' ';
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        }
        char name[32] = {};
        float value = 0.0f;
        if (std::sscanf(line.c_str(), "%31s %f", name, &value) != 2) continue;
        if (!std::strcmp(name, "distance")) s.distance = value;
        else if (!std::strcmp(name, "width")) s.width = value;
        else if (!std::strcmp(name, "curve")) s.curve = value != 0.0f;
        else if (!std::strcmp(name, "drop")) s.drop = value;
        else if (!std::strcmp(name, "follow_angle")) s.followAngle = value;
        else if (!std::strcmp(name, "follow_after")) s.followAfter = value;
        else if (!std::strcmp(name, "follow_move")) s.followMove = value;
        else if (!std::strcmp(name, "reopen_gap")) s.reopenGap = value;
        else if (!std::strcmp(name, "smooth")) s.smooth = value;
        else if (!std::strcmp(name, "max_height")) s.maxHeight = value;
    }
    return Valid(s);
}

// -pi to pi.
inline float WrapAngle(float a) {
    if (!(a == a)) return 0.0f;
    a = std::fmod(a + kPi, 2.0f * kPi);
    if (a < 0.0f) a += 2.0f * kPi;
    return a - kPi;
}

// The head's yaw (radians) from its orientation (x, y, z, w): 0 looks along -Z, positive
// turns left. Only the yaw: the screen stands upright whatever the head's pitch and roll.
inline float Yaw(const float q[4]) {
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    const float fx = -(2.0f * (x * z + w * y));
    const float fz = -(1.0f - 2.0f * (x * x + y * y));
    // Looking straight up or down there is no yaw to take; ahead is kept.
    if (fx * fx + fz * fz < 1.0e-6f) return 0.0f;
    return std::atan2(-fx, -fz);
}

// --- Where the screen is ------------------------------------------------------------------

enum class Event { None, Placed, Kept, Closed, Glide };

inline const char* EventName(Event e) {
    switch (e) {
        case Event::None: return "none";
        case Event::Placed: return "placed in front of the head";
        case Event::Kept: return "opened where it was (closed only briefly)";
        case Event::Closed: return "closed";
        case Event::Glide: return "gliding back in front";
    }
    return "?";
}

// The screen is fixed in the room while it is open, so the head moves in front of it as in
// front of a real screen (no part of it is glued to the eyes, which is what makes a flat
// image in a headset uncomfortable). It is placed in front of the head when it opens, unless
// it closed only a moment ago (the game flickers between play and a menu while one opens:
// placing it again each time would make it jump). If the player turns well away from it for
// a while, or walks away, it glides back in front, slowly.
struct Screen {
    bool open = false;
    bool placed = false;
    bool gliding = false;
    float origin[3] = {};  // the eyes' position it was placed for: the axis of the curve
    float yaw = 0.0f;      // the way it faces from there
    float closedFor = 1.0e9f;
    float away = 0.0f;     // s the head has looked or been away
    int placements = 0;    // times placed in front, for the log
    int glides = 0;

    // Once a frame. `show` is whether the screen is shown this frame; head the eyes' midpoint
    // and headYaw its yaw; dt in s. Returns what changed, for the log.
    Event Update(const ScreenSettings& s, bool show, const float head[3], float headYaw,
                 float dt) {
        if (!(dt == dt) || dt < 0.0f) dt = 0.0f;
        if (dt > 0.5f) dt = 0.5f;
        if (!(headYaw == headYaw)) headYaw = yaw;
        if (!show) {
            const bool wasOpen = open;
            open = false;
            gliding = false;
            away = 0.0f;
            closedFor = wasOpen ? 0.0f : closedFor + dt;
            return wasOpen ? Event::Closed : Event::None;
        }
        if (!open) {
            open = true;
            away = 0.0f;
            gliding = false;
            if (!placed || closedFor >= s.reopenGap) {
                PlaceAt(head, headYaw);
                return Event::Placed;
            }
            return Event::Kept;
        }
        const float dYaw = WrapAngle(headYaw - yaw);
        float moved = 0.0f;
        for (int i = 0; i < 3; ++i) moved += (head[i] - origin[i]) * (head[i] - origin[i]);
        moved = std::sqrt(moved);
        Event event = Event::None;
        if (!gliding) {
            const bool off = std::fabs(dYaw) > s.followAngle * kDeg || moved > s.followMove;
            away = off ? away + dt : 0.0f;
            // follow_after 0: it is placed only when opened.
            if (off && s.followAfter > 0.0f && away >= s.followAfter) {
                gliding = true;
                ++glides;
                event = Event::Glide;
            }
        }
        if (gliding) {
            const float k = 1.0f - std::exp(-dt / s.smooth);
            yaw = WrapAngle(yaw + dYaw * k);
            for (int i = 0; i < 3; ++i) origin[i] += (head[i] - origin[i]) * k;
            if (std::fabs(dYaw) < 1.0f * kDeg && moved < 0.02f) {
                gliding = false;
                away = 0.0f;
            }
        }
        return event;
    }

    void PlaceAt(const float head[3], float headYaw) {
        placed = true;
        ++placements;
        for (int i = 0; i < 3; ++i) origin[i] = head[i];
        yaw = WrapAngle(headYaw);
    }
};

// The image's height over its width (the game window's shape), from its size in pixels.
inline float ImageAspect(uint32_t width, uint32_t height) {
    if (!width || !height) return 9.0f / 16.0f;
    return Clamp(static_cast<float>(height) / static_cast<float>(width), 0.2f, 2.0f);
}

// The screen's size in metres for an image of `aspect` (height over width): `width` wide, unless
// that makes it more than maxHeight degrees tall seen from the eyes (at `distance`, the middle
// column of either shape); then that tall, and narrower by the image's shape.
struct Size {
    float width;
    float height;
    bool capped;  // made narrower than `width` (a tall image)
};

inline Size ScreenSize(const ScreenSettings& s, float aspect) {
    Size z{s.width, s.width * aspect, false};
    const float most = 2.0f * s.distance * std::tan(0.5f * s.maxHeight * kDeg);
    if (aspect > 0.0f && z.height > most) {
        z.height = most;
        z.width = most / aspect;
        z.capped = true;
    }
    return z;
}

// Degrees across (curved: the arc; flat: seen from the eyes) and tall, for the log.
inline float AcrossDegrees(const ScreenSettings& s, const Size& z, bool curved) {
    return curved ? z.width / s.distance / kDeg : 2.0f * std::atan(0.5f * z.width / s.distance) / kDeg;
}
inline float TallDegrees(const ScreenSettings& s, const Size& z) {
    return 2.0f * std::atan(0.5f * z.height / s.distance) / kDeg;
}

// A flat screen (XrCompositionLayerQuad): its centre, its orientation (x, y, z, w) and size.
// It faces the eyes it was placed for, tilted back by `drop` so that it is square to the
// line of sight.
struct Flat {
    float position[3];
    float orientation[4];
    float width;
    float height;
};

inline Flat PlaceFlat(const ScreenSettings& s, const Screen& screen, float aspect) {
    Flat f{};
    const float pitch = -s.drop * kDeg;
    const float cp = std::cos(pitch), sp = std::sin(pitch);
    const float cy = std::cos(screen.yaw), sy = std::sin(screen.yaw);
    const float ahead[3] = {-sy * cp, sp, -cy * cp};
    for (int i = 0; i < 3; ++i) f.position[i] = screen.origin[i] + ahead[i] * s.distance;
    // Yaw about +Y, then pitch about the turned +X (as HudLayout.h Place).
    const float hy = 0.5f * screen.yaw, hp = 0.5f * pitch;
    const float yw = std::cos(hy), yy = std::sin(hy);
    const float pw = std::cos(hp), px = std::sin(hp);
    f.orientation[0] = yw * px;
    f.orientation[1] = yy * pw;
    f.orientation[2] = -yy * px;
    f.orientation[3] = yw * pw;
    const Size z = ScreenSize(s, aspect);
    f.width = z.width;
    f.height = z.height;
    return f;
}

// A curved screen (XrCompositionLayerCylinderKHR): a part of a cylinder whose upright axis
// goes through the eyes it was placed for, so that every column of the image is at the same
// distance and square to the eyes, as on a curved cinema screen. The runtime puts the
// middle of the image at the pose's -Z, `radius` away; centralAngle is the arc's width in
// radians and aspectRatio its width over its height.
struct Curved {
    float position[3];  // on the axis, at the height of the image's middle
    float orientation[4];
    float radius;
    float centralAngle;
    float aspectRatio;
};

inline Curved PlaceCurved(const ScreenSettings& s, const Screen& screen, float aspect) {
    Curved c{};
    for (int i = 0; i < 3; ++i) c.position[i] = screen.origin[i];
    // Lowered so that its middle is `drop` below the eyes, seen from the axis.
    c.position[1] -= s.distance * std::tan(s.drop * kDeg);
    const float hy = 0.5f * screen.yaw;
    c.orientation[0] = 0.0f;
    c.orientation[1] = std::sin(hy);
    c.orientation[2] = 0.0f;
    c.orientation[3] = std::cos(hy);
    c.radius = s.distance;
    const Size z = ScreenSize(s, aspect);
    c.centralAngle = Clamp(z.width / s.distance, 0.05f, 2.0f * kPi);
    c.aspectRatio = z.height > 0.0f ? z.width / z.height : 16.0f / 9.0f;
    return c;
}

// Where a ray from the cylinder's axis point (in the screen's own frame: -Z ahead) meets the
// curved screen, as the image's (u, v) from 0 to 1, u to the right and v down. False when it
// misses. This is the mapping the runtime draws the cylinder with; the self-test checks the
// placement against it.
inline bool CurvedUv(const Curved& c, const float dir[3], float* u, float* v) {
    const float horizontal = std::sqrt(dir[0] * dir[0] + dir[2] * dir[2]);
    if (horizontal < 1.0e-6f) return false;
    // Angle to the right of ahead: ahead is -Z, right is +X.
    const float angle = std::atan2(dir[0], -dir[2]);
    const float half = 0.5f * c.centralAngle;
    if (angle < -half || angle > half) return false;
    const float height = c.radius * c.centralAngle / c.aspectRatio;
    const float y = dir[1] / horizontal * c.radius;  // where it meets the cylinder
    if (y < -0.5f * height || y > 0.5f * height) return false;
    *u = (angle + half) / c.centralAngle;
    *v = 0.5f - y / height;
    return true;
}

// The same for the flat screen, with the ray from the eyes it was placed for, in the screen's
// own frame (the quad in the plane z = -distance, facing +Z).
inline bool FlatUv(const Flat& f, float distance, const float dir[3], float* u, float* v) {
    if (!(dir[2] < -1.0e-6f)) return false;
    const float t = -distance / dir[2];
    const float x = dir[0] * t, y = dir[1] * t;
    if (std::fabs(x) > 0.5f * f.width || std::fabs(y) > 0.5f * f.height) return false;
    *u = x / f.width + 0.5f;
    *v = 0.5f - y / f.height;
    return true;
}

// How sharp the screen is: the image's pixels per degree of view at its middle. A headset of
// about 20 pixels per degree shows all of an image that is above that.
inline float PixelsPerDegree(uint32_t imageWidth, float width, float distance) {
    if (!(width > 0.0f) || !(distance > 0.0f)) return 0.0f;
    const float degrees = 2.0f * std::atan(0.5f * width / distance) / kDeg;
    return static_cast<float>(imageWidth) / degrees;
}

// --- The switch, for the log ---------------------------------------------------------------

// Counts the switches between the screen and play in the last second, so that a flicker is
// one line a second in the log, not one a frame.
struct Switches {
    Why last = Why::Play;
    bool any = false;
    int inSecond = 0;
    float second = 0.0f;
    float since = 0.0f;  // s in the current state

    // Returns true when `why` differs from the last frame's (a line for the log).
    bool Note(Why why, float dt) {
        if (!(dt == dt) || dt < 0.0f) dt = 0.0f;
        second += dt;
        since += dt;
        if (second >= 1.0f) {
            second = 0.0f;
            inSecond = 0;
        }
        if (!any) {
            any = true;
            last = why;
            since = 0.0f;
            return true;
        }
        if (why == last) return false;
        last = why;
        since = 0.0f;
        ++inSecond;
        return true;
    }
    // More than 4 switches in a second: say so once, and stop logging each one.
    bool Flickering() const { return inSecond > 4; }
};

}  // namespace tsv::floatui
