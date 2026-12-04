#pragma once

// The prayer pose: while the VR menu is open (VrMenu.h), Jin's hands are held together at his
// chest, palms joined, fingers up (gassho), instead of following the controllers. It eases in
// over 0.3 s when the menu opens and back out to the controllers when it closes.
//
// The owner (2026-12-04, after the VR menu's first test): "Prayer hands: very good start.
// Let's get an animation, something we can key into in the same style. There's already a
// prayer animation somewhere, I believe. If not, we could patch it together."
//
// The game's own gestures were looked for first (docs/VR-MENU.md, "The prayer pose"): the
// story game has a bow gesture as an input action (BowGesture, the touchpad swipe), not a
// prayer, and a game move would take Jin's whole body while the menu is in front of the
// player. So it is patched together: the hands' poses that Jin's arms follow (xr::HandPose,
// stage space) are moved to the pose here. The clap and the menu read the real controllers.
//
// No game or XR code here: tested on its own (tests/prayer_pose_selftest.cpp).
//
// Switches: no_prayer_pose.txt turns it off (the menu still opens); prayer_pose.txt
// (optional) has words, in any order:
//   off            the pose off, as no_prayer_pose.txt
//   down <cm>      the hands' middle under the eyes (10 to 60; 30)
//   ahead <cm>     ahead of the eyes, on the head's level heading at the menu's opening (5 to
//                  50; 22)
//   apart <cm>     between the two grips, palms together (0 to 20; 5)
//   tilt <deg>     the fingers leaned forward from straight up (-30 to 60; 15)
//   ease <s>       the ease in and out (0.05 to 2; 0.3)

#include <cctype>
#include <cmath>
#include <cstdlib>
#include <string>

namespace tsv::prayerpose {

struct Config {
    bool on = true;
    float down = 0.30f;   // metres under the eyes
    float ahead = 0.22f;  // metres ahead of the eyes
    float apart = 0.05f;  // metres between the grips
    float tilt = 15.0f;   // degrees, fingers forward from up
    float ease = 0.3f;    // seconds
};

inline Config Parse(bool offFile, const std::string& text) {
    Config c;
    c.on = !offFile;
    std::string words[32];
    int count = 0;
    std::string word;
    for (size_t i = 0; i <= text.size() && count < 32; ++i) {
        const char ch = i < text.size() ? text[i] : ' ';
        if (std::isspace(static_cast<unsigned char>(ch)) || ch == ',') {
            if (!word.empty()) {
                words[count++] = word;
                word.clear();
            }
        } else {
            word += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        }
    }
    const auto number = [&](int at, float low, float high, float scale, float* out) {
        if (at >= count) {
            return;
        }
        char* end = nullptr;
        const float v = std::strtof(words[at].c_str(), &end);
        if (end && *end == '\0' && std::isfinite(v) && v >= low && v <= high) {
            *out = v * scale;
        }
    };
    for (int i = 0; i < count; ++i) {
        const std::string& w = words[i];
        if (w == "off") {
            c.on = false;
        } else if (w == "down") {
            number(i + 1, 10.0f, 60.0f, 0.01f, &c.down);
        } else if (w == "ahead") {
            number(i + 1, 5.0f, 50.0f, 0.01f, &c.ahead);
        } else if (w == "apart") {
            number(i + 1, 0.0f, 20.0f, 0.01f, &c.apart);
        } else if (w == "tilt") {
            number(i + 1, -30.0f, 60.0f, 1.0f, &c.tilt);
        } else if (w == "ease") {
            number(i + 1, 0.05f, 2.0f, 1.0f, &c.ease);
        }
    }
    return c;
}

// The pose's share, 0 (the controllers) to 1 (prayer). Linear in time over `ease` seconds,
// shaped by a smoothstep so the hands start and stop gently. A frame longer than 0.1 s counts
// as 0.1 s (a hitch does not jump the hands).
class Ease {
public:
    float Update(bool want, float dt, float easeS) {
        if (!std::isfinite(dt) || dt < 0.0f) {
            dt = 0.0f;
        }
        dt = std::fmin(dt, 0.1f);
        const float step = easeS > 1.0e-3f ? dt / easeS : 1.0f;
        t_ = want ? std::fmin(1.0f, t_ + step) : std::fmax(0.0f, t_ - step);
        return Weight();
    }
    float Weight() const { return t_ * t_ * (3.0f - 2.0f * t_); }
    float Linear() const { return t_; }
    bool Active() const { return t_ > 0.0f; }

private:
    float t_ = 0.0f;
};

// A quaternion (x, y, z, w) from three unit axes, the rotation's columns: what it turns
// +X, +Y and +Z into.
inline void FromAxes(const float x[3], const float y[3], const float z[3], float q[4]) {
    const float m00 = x[0], m10 = x[1], m20 = x[2];
    const float m01 = y[0], m11 = y[1], m21 = y[2];
    const float m02 = z[0], m12 = z[1], m22 = z[2];
    const float trace = m00 + m11 + m22;
    if (trace > 0.0f) {
        const float s = std::sqrt(trace + 1.0f) * 2.0f;
        q[3] = 0.25f * s;
        q[0] = (m21 - m12) / s;
        q[1] = (m02 - m20) / s;
        q[2] = (m10 - m01) / s;
    } else if (m00 > m11 && m00 > m22) {
        const float s = std::sqrt(1.0f + m00 - m11 - m22) * 2.0f;
        q[3] = (m21 - m12) / s;
        q[0] = 0.25f * s;
        q[1] = (m01 + m10) / s;
        q[2] = (m02 + m20) / s;
    } else if (m11 > m22) {
        const float s = std::sqrt(1.0f + m11 - m00 - m22) * 2.0f;
        q[3] = (m02 - m20) / s;
        q[0] = (m01 + m10) / s;
        q[1] = 0.25f * s;
        q[2] = (m12 + m21) / s;
    } else {
        const float s = std::sqrt(1.0f + m22 - m00 - m11) * 2.0f;
        q[3] = (m10 - m01) / s;
        q[0] = (m02 + m20) / s;
        q[1] = (m12 + m21) / s;
        q[2] = 0.25f * s;
    }
}

// Where each controller's grip would be in prayer, in stage space (metres, +Y up), from the
// eyes and the level heading kept when the menu opened (forward: x and z, unit; y ignored).
//
// The grips' axes follow the mod's hand mapping (NativeArms.h TargetFromGrip): the fingers
// are the grip's -Y, the thumb its -Z, and the palm faces +X on the left hand and -X on the
// right. Palms together across the body means +X to the player's right on both hands; the
// fingers point up, leaned `tilt` forward; the thumbs then point back at the chest.
inline void Target(int side, const float eye[3], const float forward[3], const Config& c,
                   float position[3], float orientation[4]) {
    float f[3] = {forward[0], 0.0f, forward[2]};
    float length = std::sqrt(f[0] * f[0] + f[2] * f[2]);
    if (!(length > 1.0e-3f)) {
        f[0] = 0.0f;
        f[2] = -1.0f;
        length = 1.0f;
    }
    f[0] /= length;
    f[2] /= length;
    const float right[3] = {-f[2], 0.0f, f[0]};  // as VrMenu.h Level
    const float half = side == 0 ? -0.5f * c.apart : 0.5f * c.apart;
    for (int i = 0; i < 3; ++i) {
        position[i] = eye[i] + f[i] * c.ahead + right[i] * half;
    }
    position[1] -= c.down;
    const float a = c.tilt * 0.0174532925f;
    const float fingers[3] = {f[0] * std::sin(a), std::cos(a), f[2] * std::sin(a)};
    const float y[3] = {-fingers[0], -fingers[1], -fingers[2]};
    // z = x cross y, so the axes stay right-handed.
    const float z[3] = {right[1] * y[2] - right[2] * y[1], right[2] * y[0] - right[0] * y[2],
                        right[0] * y[1] - right[1] * y[0]};
    FromAxes(right, y, z, orientation);
}

// From the controller's pose (share 0) to the prayer pose (share 1): positions in a line, the
// turn by the shorter way (normalised lerp, which is near a slerp for these angles and never
// passes through a zero).
inline void Blend(const float realPos[3], const float realQ[4], const float prayPos[3],
                  const float prayQ[4], float share, float outPos[3], float outQ[4]) {
    const float s = std::isfinite(share) ? std::fmax(0.0f, std::fmin(1.0f, share)) : 0.0f;
    for (int i = 0; i < 3; ++i) {
        outPos[i] = realPos[i] + (prayPos[i] - realPos[i]) * s;
    }
    const float dot = realQ[0] * prayQ[0] + realQ[1] * prayQ[1] + realQ[2] * prayQ[2] +
                      realQ[3] * prayQ[3];
    const float sign = dot < 0.0f ? -1.0f : 1.0f;
    float q[4];
    for (int i = 0; i < 4; ++i) {
        q[i] = realQ[i] * (1.0f - s) + sign * prayQ[i] * s;
    }
    const float n = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (!(n > 1.0e-6f)) {
        for (int i = 0; i < 4; ++i) {
            outQ[i] = s < 0.5f ? realQ[i] : prayQ[i];
        }
        return;
    }
    for (int i = 0; i < 4; ++i) {
        outQ[i] = q[i] / n;
    }
}

}  // namespace tsv::prayerpose
