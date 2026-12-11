#pragma once

// Genjutsu's black sky (2026-12-11). The owner: "When Genjutsu gets cast, it should have an
// effect where it turns the sky black." The trailer's ending twist: the illusion is cast, the sky
// goes to an unnatural black void while the world itself stays readable; when it triggers (the
// swap and the stab in the back) the illusion breaks and the normal sky snaps back with a flash.
//
// How: the game's blended environment set (SteadyRender.h; the same set Mushin's storm and
// legends_world's red write, right after the blend copies it), at a weight w eased 0..1:
//   SKY_BRIGHTNESS (8) and CLOUD_BRIGHTNESS (157) toward 0: the sky dome and its clouds black;
//   VOLFOG_RAYLEIGH_STRENGTH (22) toward 0: no blue air glowing at the horizon;
//   VOLFOG_BRIGHTNESS (158) x0.15: the haze dark, so the distance fades into the void;
//   SUN_FLARE_TINT (154) toward 0: no lens flare out of a black sky;
//   DESATURATION (37) at least 0.3: the colour drained, eerie.
// The sun's light on the world, the ambient light and the exposure are left alone (the world stays
// lit and readable). out = game + (target - game) * w; w = 0 writes nothing, and the blend writes
// the set afresh every time, so the game's own sky is back with the next blend: nothing to save
// or restore.
//
// With Mushin's storm: the black sky is written after the storm (the jutsu row's blend runs after
// Mushin's and legends_world's, src/feature/Features.cpp), on the storm's own values, so while
// both are up the black sky wins (a Times 0 of the storm's darkened sky, even of its lightning
// flash, is still 0). The storm's Thunder request to the weather maker stands; the black sky asks
// the weather maker nothing.
//
// The timing: in over `ease` (1 s) at the cast; held while the illusion is armed; at the trigger
// out in `break` (0.12 s) with a flash of the sky (the illusion breaking); out over `back` (1.5 s)
// when the sign ends it; at once (no ease) for a cutscene, a menu, a load or a death.
//
// jutsu.txt (Jutsu.h Parse), one setting a line:
//   genjutsu sky black | genjutsu sky none   the black sky, or none
//   genjutsu sky strength <0..1>             how far toward black (1)
//   genjutsu sky ease <s>                    in at the cast (1; 0..10)
//   genjutsu sky back <s>                    out when ended by the sign (1.5; 0..10)
//   genjutsu sky break <s>                   out at the trigger (0.12; 0..10)
//   genjutsu sky flash yes|no                the flash at the trigger (yes)
//
// Pure: no game or Windows code (tests/genjutsu_selftest.cpp).

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace tsv::genjutsu {

struct Sky {
    bool black = true;
    float strength = 1.0f;
    uint32_t easeMs = 1000;
    uint32_t backMs = 1500;
    uint32_t breakMs = 120;
    bool flash = true;
};

inline bool SameSky(const Sky& a, const Sky& b) {
    return a.black == b.black && a.strength == b.strength && a.easeMs == b.easeMs &&
           a.backMs == b.backMs && a.breakMs == b.breakMs && a.flash == b.flash;
}

// One line of jutsu.txt as words: "genjutsu sky ...". True when it is one of the sky's lines and
// was understood (then `s` is changed); false for any other line, or a sky line not understood.
inline bool SkyLine(const std::vector<std::string>& w, Sky* s) {
    if (w.size() != 3 && w.size() != 4) return false;
    if (w[0] != "genjutsu" || w[1] != "sky") return false;
    if (w.size() == 3) {
        if (w[2] == "black") {
            s->black = true;
            return true;
        }
        if (w[2] == "none" || w[2] == "off") {
            s->black = false;
            return true;
        }
        return false;
    }
    if (w[2] == "flash") {
        if (w[3] == "yes" || w[3] == "on") {
            s->flash = true;
            return true;
        }
        if (w[3] == "no" || w[3] == "off") {
            s->flash = false;
            return true;
        }
        return false;
    }
    char* end = nullptr;
    const float v = std::strtof(w[3].c_str(), &end);
    if (end == w[3].c_str() || *end != '\0' || !std::isfinite(v)) return false;
    if (w[2] == "strength") {
        if (!(v >= 0.0f && v <= 1.0f)) return false;
        s->strength = v;
        return true;
    }
    if (!(v >= 0.0f && v <= 10.0f)) return false;
    const uint32_t ms = static_cast<uint32_t>(v * 1000.0f + 0.5f);
    if (w[2] == "ease") {
        s->easeMs = ms;
        return true;
    }
    if (w[2] == "back") {
        s->backMs = ms;
        return true;
    }
    if (w[2] == "break") {
        s->breakMs = ms;
        return true;
    }
    return false;
}

// --- The look ---------------------------------------------------------------------------------

enum class SkyOp : uint8_t { Times, AtLeast };

struct SkyLook {
    int id;            // the parameter's number in the set
    const char* name;  // the exe's own name (checked against its table before any write)
    bool rgb;          // an rgb entry (each of r g b), else a float
    SkyOp op;
    float value;       // times it, or at least it
    float flash;       // at the break's flash peak the value times 1 + this
};

inline constexpr SkyLook kSkyLook[] = {
    {8, "SKY_BRIGHTNESS", false, SkyOp::Times, 0.0f, 3.0f},
    {157, "CLOUD_BRIGHTNESS", false, SkyOp::Times, 0.0f, 3.0f},
    {22, "VOLFOG_RAYLEIGH_STRENGTH", false, SkyOp::Times, 0.0f, 0.0f},
    {158, "VOLFOG_BRIGHTNESS", false, SkyOp::Times, 0.15f, 1.0f},
    {154, "SUN_FLARE_TINT", true, SkyOp::Times, 0.0f, 0.0f},
    {37, "DESATURATION", false, SkyOp::AtLeast, 0.3f, 0.0f},
};
inline constexpr int kSkyLookCount = static_cast<int>(sizeof(kSkyLook) / sizeof(kSkyLook[0]));

// The set's layout (SteadyRender.h; repeated so this header stands alone).
inline constexpr int kSkySetCount = 0x161;
inline constexpr size_t kSkyEntry = 0x20;
inline constexpr size_t kSkyIdAt = 0x10;
inline constexpr size_t kSkyTypeAt = 0x14;
inline constexpr int32_t kSkyFloat = 0;
inline constexpr int32_t kSkyRgb = 4;

// The value at weight `w` (0..1) with the break's `flash` (0..1) on top.
inline float SkyValue(const SkyLook& l, float game, float w, float flash) {
    if (!std::isfinite(game) || std::fabs(game) >= 1.0e7f) return game;
    if (!(w > 0.0f)) w = 0.0f;
    if (w > 1.0f) w = 1.0f;
    const float target = l.op == SkyOp::Times ? game * l.value : (game > l.value ? game : l.value);
    float out = w > 0.0f ? game + (target - game) * w : game;
    if (flash > 0.0f && l.flash > 0.0f) out *= 1.0f + l.flash * (flash > 1.0f ? 1.0f : flash);
    return out;
}

// One entry written into `set`; false (nothing written) when the entry is not that parameter, not
// of the type expected, or not a sane value, or there is nothing to write (w and flash 0).
inline bool ApplySkyOne(uint8_t* set, const SkyLook& l, float w, float flash) {
    if (!set || !(w > 0.0f || flash > 0.0f)) return false;
    if (l.id < 0 || l.id >= kSkySetCount) return false;
    uint8_t* e = set + static_cast<size_t>(l.id) * kSkyEntry;
    int32_t id = -1, type = -1;
    std::memcpy(&id, e + kSkyIdAt, 4);
    std::memcpy(&type, e + kSkyTypeAt, 4);
    if (id != l.id || type != (l.rgb ? kSkyRgb : kSkyFloat)) return false;
    float f[4] = {};
    std::memcpy(f, e, sizeof(f));
    const int n = l.rgb ? 3 : 1;
    for (int c = 0; c < n; ++c)
        if (!std::isfinite(f[c]) || std::fabs(f[c]) >= 1.0e7f) return false;
    const bool fourthIsBlue = l.rgb && f[3] == f[2];
    for (int c = 0; c < n; ++c) f[c] = SkyValue(l, f[c], w, flash);
    if (fourthIsBlue) f[3] = f[2];
    std::memcpy(e, f, l.rgb ? 16 : 4);
    return true;
}

// The whole look; how many entries were written.
inline int ApplySky(uint8_t* set, float w, float flash) {
    int wrote = 0;
    for (const SkyLook& l : kSkyLook) wrote += ApplySkyOne(set, l, w, flash) ? 1 : 0;
    return wrote;
}

// --- The break's flash ------------------------------------------------------------------------

inline constexpr uint32_t kSkyFlashMs = 350;

// How bright the break's flash is `sinceMs` after the trigger (0..1): up in 30 ms, then down.
inline float SkyFlash(uint64_t sinceMs) {
    constexpr uint64_t kRise = 30;
    if (sinceMs >= kSkyFlashMs) return 0.0f;
    if (sinceMs < kRise) return static_cast<float>(sinceMs) / static_cast<float>(kRise);
    const float t = static_cast<float>(sinceMs - kRise) / static_cast<float>(kSkyFlashMs - kRise);
    return (1.0f - t) * (1.0f - t);
}

// --- The state --------------------------------------------------------------------------------

// What the blend saw now.
struct SkyIn {
    bool armed = false;     // the illusion is armed
    uint32_t triggers = 0;  // the illusion's triggers so far (a new one: the break)
    uint32_t cuts = 0;      // its ends by a cutscene, a menu, a load or a death so far
    bool hardCut = false;   // a cutscene now (the blend's own flag): the game's sky at once
    uint64_t now = 0;       // ms
};

// What changed this step (for the log).
enum class SkyEvent : uint8_t {
    None,
    Falling,   // the cast: easing to black
    Black,     // fully black, held while armed
    Breaking,  // the trigger: back in `break`, with the flash
    Lifting,   // ended by the sign: back over `back`
    Cut,       // a cutscene, a menu, a load, a death, or the setting: the game's sky at once
    Clear,     // the game's own sky again
};

inline const char* SkyEventName(SkyEvent e) {
    switch (e) {
        case SkyEvent::None: return "-";
        case SkyEvent::Falling: return "falling to black";
        case SkyEvent::Black: return "black";
        case SkyEvent::Breaking: return "the illusion breaks";
        case SkyEvent::Lifting: return "lifting";
        case SkyEvent::Cut: return "cut";
        case SkyEvent::Clear: return "the game's own sky";
    }
    return "?";
}

class BlackSky {
public:
    // One blend: the weight (0..1, before the strength); `ev` what changed.
    float Step(const SkyIn& in, const Sky& s, SkyEvent* ev) {
        SkyEvent e = SkyEvent::None;
        uint64_t dt = at_ && in.now > at_ ? in.now - at_ : 0;
        if (dt > 250) dt = 16;  // the first step after a long gap is one frame's
        at_ = in.now;
        if (!seen_) {
            seen_ = true;
            triggers_ = in.triggers;
            cuts_ = in.cuts;
        }
        const bool newTrigger = in.triggers != triggers_;
        const bool newCut = in.cuts != cuts_;
        triggers_ = in.triggers;
        cuts_ = in.cuts;
        if (!s.black || newCut || in.hardCut) {
            if (w_ > 0.0f || brokeAt_) e = SkyEvent::Cut;
            w_ = 0.0f;
            brokeAt_ = 0;
            full_ = false;
            wasArmed_ = false;  // still armed after a cutscene: it falls in again
            if (ev) *ev = e;
            return 0.0f;
        }
        if (newTrigger) {
            downMs_ = s.breakMs;
            brokeAt_ = in.now ? in.now : 1;
            e = SkyEvent::Breaking;
        }
        if (in.armed && !wasArmed_) {
            downMs_ = s.backMs;
            e = SkyEvent::Falling;
        } else if (!in.armed && wasArmed_ && !newTrigger && w_ > 0.0f && brokeAt_ == 0) {
            downMs_ = s.backMs;
            e = SkyEvent::Lifting;
        }
        wasArmed_ = in.armed;
        const float target = in.armed ? 1.0f : 0.0f;
        const float before = w_;
        if (w_ < target) {
            w_ += s.easeMs ? static_cast<float>(dt) / static_cast<float>(s.easeMs) : 1.0f;
            if (w_ > target) w_ = target;
        } else if (w_ > target) {
            w_ -= downMs_ ? static_cast<float>(dt) / static_cast<float>(downMs_) : 1.0f;
            if (w_ < target) w_ = target;
        }
        if (w_ >= 1.0f && !full_) {
            full_ = true;
            if (e == SkyEvent::None) e = SkyEvent::Black;
        }
        if (w_ < 1.0f) full_ = false;
        if (before > 0.0f && w_ <= 0.0f && e == SkyEvent::None) e = SkyEvent::Clear;
        if (brokeAt_ && in.now >= brokeAt_ && in.now - brokeAt_ >= kSkyFlashMs && w_ <= 0.0f) brokeAt_ = 0;
        if (ev) *ev = e;
        return w_;
    }
    // The break's flash now (0..1), 0 with `flash no`.
    float Flash(uint64_t now, const Sky& s) const {
        if (!s.flash || !brokeAt_ || now < brokeAt_) return 0.0f;
        return SkyFlash(now - brokeAt_);
    }
    float w() const { return w_; }

private:
    float w_ = 0.0f;
    uint64_t at_ = 0;
    bool seen_ = false;
    uint32_t triggers_ = 0;
    uint32_t cuts_ = 0;
    bool wasArmed_ = false;
    bool full_ = false;
    uint32_t downMs_ = 1500;
    uint64_t brokeAt_ = 0;
};

}  // namespace tsv::genjutsu
