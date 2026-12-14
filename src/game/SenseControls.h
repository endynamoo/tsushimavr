#pragma once

// PSVR2 Sense controllers (2026-12-14, build/housekeeping/captures/PSVR2-TESTER-ISSUES-2026-12-12.md;
// docs/PSVR2.md). EXPERIMENTAL: there is no PSVR2 in-house, so every part here waits for a
// tester. Nothing changes on other controllers: each fix below acts only while the controllers
// are taken to be Sense controllers.
//
// Which controllers: controller.txt, the launcher's Hands tab pick: `sense` (or `psvr2`) says
// Sense; anything else, or no file, is Auto. Auto looks for PSVR2 in what the runtime and the
// launcher say: the OpenXR system and runtime names, the names of the sources bound to the
// controller actions (SteamVR may name the real controller there), and resolution.txt's
// launcher pick (HeadsetPresets.h `# launcher-pick psvr2`).
//
// The fixes, while Sense (no_sense_fixes.txt stops all of them, Sense or not):
//   - the katana's grip (KatanaGripGrace): a grip that holds the drawn katana lets go only
//     once its squeeze has been under kHoldFloor for kGraceMs. The tester dropped the
//     sword again and again (12:06, 15:43, 16:38); the game's "held" was the squeeze over half
//     with no margin at all, and a Sense grip dips past that in a swing.
//   - touch buzzes (TouchBuzzAllowed): the buzz of a hand near or on something (TouchBuzz.h)
//     needs that hand's grip or trigger at kTouchSqueeze. "I just touch it and I feel haptics"
//     (36:13, the hand at the blade for the wipe).
//   - the draw's hand (handedness.txt, Effective): Auto is Right on Sense, so the left grip at
//     the hip takes the scabbard, never the hilt ("why did it put my left hand?", 21:47, 31:55,
//     38:23, 47:13). Right and Left are the player's on any controller.
//
// Pure: no XR or Windows code (tests/psvr2_selftest.cpp). xr/HeadTracking.cpp reads the files
// and publishes the result; game/CameraProbe.cpp applies the grip and the draw's hand.

#include <cctype>
#include <cstdint>
#include <string>

namespace tsv::sense {

inline constexpr const wchar_t* kControllerFile = L"controller.txt";
inline constexpr const wchar_t* kHandednessFile = L"handedness.txt";
inline constexpr const wchar_t* kNoFixesFile = L"no_sense_fixes.txt";

inline constexpr float kHoldFloor = 0.2f;      // a held katana's grip lets go under this
inline constexpr uint64_t kGraceMs = 120;      // and this long once under it
inline constexpr float kTouchSqueeze = 0.3f;   // a touch buzz needs a grip or trigger this far

namespace detail {
inline std::string Lower(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (const char c : s) out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}
// The first word of a file, lower case.
inline std::string FirstWord(const std::string& text) {
    std::string word;
    for (const char c : text) {
        if (std::isspace(static_cast<unsigned char>(c))) {
            if (!word.empty()) break;
            continue;
        }
        if (c == '#') break;
        word += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return word;
}
}  // namespace detail

// --- controller.txt ----------------------------------------------------------------------------

enum class Pick : uint8_t { Auto, Sense };

inline const char* PickName(Pick p) {
    return p == Pick::Sense ? "Sense (PSVR2)" : "Auto";
}

inline Pick ParsePick(bool exists, const std::string& text) {
    if (!exists) return Pick::Auto;
    const std::string word = detail::FirstWord(text);
    return word == "sense" || word == "psvr2" ? Pick::Sense : Pick::Auto;
}

// A name the runtime or the launcher gave that says PSVR2.
inline bool NameSaysPsvr2(const std::string& name) {
    const std::string n = detail::Lower(name);
    return n.find("playstation") != std::string::npos || n.find("psvr") != std::string::npos ||
           n.find("ps vr") != std::string::npos || n.find("sense controller") != std::string::npos ||
           n.find("launcher-pick psvr2") != std::string::npos;
}

// Auto's answer from the system name, the runtime name, the bound sources' names and
// resolution.txt; `why` (optional) gets which said so.
inline bool DetectSense(const std::string& system, const std::string& runtime,
                        const std::string& sources, const std::string& resolution,
                        const char** why = nullptr) {
    const char* said = nullptr;
    if (NameSaysPsvr2(system)) said = "the OpenXR system name";
    else if (NameSaysPsvr2(sources)) said = "the controllers' bound sources";
    else if (NameSaysPsvr2(resolution)) said = "resolution.txt's launcher pick (PlayStation VR2)";
    else if (NameSaysPsvr2(runtime)) said = "the OpenXR runtime name";
    if (why) *why = said ? said : "nothing names PSVR2";
    return said != nullptr;
}

// --- handedness.txt ----------------------------------------------------------------------------

enum class Hand : uint8_t {
    Auto,    // the file's Auto: as Either, or Right on Sense
    Right,   // only the right hand draws the katana from its scabbard
    Left,    // only the left hand does
    Either,  // whichever hand grips the hilt (dual_wield.txt's left draw), as before
};

inline const char* HandName(Hand h) {
    switch (h) {
        case Hand::Auto: return "Auto";
        case Hand::Right: return "Right";
        case Hand::Left: return "Left";
        case Hand::Either: return "either hand";
    }
    return "?";
}

inline Hand ParseHand(bool exists, const std::string& text) {
    if (!exists) return Hand::Auto;
    const std::string word = detail::FirstWord(text);
    if (word == "right") return Hand::Right;
    if (word == "left") return Hand::Left;
    return Hand::Auto;
}

// What the draw follows. `fixes`: the Sense fixes act (Sense, and no no_sense_fixes.txt).
inline Hand Effective(Hand pick, bool fixes) {
    if (pick == Hand::Right || pick == Hand::Left) return pick;
    return fixes ? Hand::Right : Hand::Either;
}

inline bool LeftMayDraw(Hand effective) { return effective != Hand::Right; }
inline bool RightMayDraw(Hand effective) { return effective != Hand::Left; }

// --- The katana's grip -------------------------------------------------------------------------

// One hand. Each update: `pressed` the grip as everything else reads it (over half), `value` its
// squeeze (0 to 1; below 0 not known), `katana` the drawn katana is in this hand and the fixes
// act. Returns the grip as the katana reads it. A grip that held the katana and goes under half
// keeps it while the squeeze stays at kHoldFloor or more, and for kGraceMs once it is under that
// (or not known). Then it lets go: an open hand drops the sword kGraceMs later than before.
class KatanaGripGrace {
public:
    struct Event {
        bool kept = false;   // the grip went under half and the katana was kept
        bool letGo = false;  // a kept grip let go after all
        bool back = false;   // a kept grip came back over half
        float low = 1.0f;    // the lowest squeeze while kept
        uint64_t ms = 0;     // how long it was kept
    };

    bool Update(bool pressed, float value, bool katana, uint64_t now, Event* event = nullptr) {
        Event e;
        bool held = pressed;
        if (!katana) {
            keeping_ = false;
        } else if (pressed) {
            if (keeping_) {
                e.back = true;
                e.low = low_;
                e.ms = now >= since_ ? now - since_ : 0;
            }
            keeping_ = false;
        } else if (keeping_ || wasHeld_) {
            if (!keeping_) {
                keeping_ = true;
                since_ = now;
                lowSince_ = 0;
                low_ = 1.0f;
                e.kept = true;
            }
            const bool known = value >= 0.0f;
            if (known && value < low_) low_ = value;
            if (known && value >= kHoldFloor) {
                lowSince_ = 0;  // still squeezed: kept
            } else if (lowSince_ == 0) {
                lowSince_ = now == 0 ? 1 : now;
            }
            if (lowSince_ != 0 && now >= lowSince_ && now - lowSince_ >= kGraceMs) {
                keeping_ = false;
                e.letGo = true;
                e.low = known ? (value < low_ ? value : low_) : low_;
                e.ms = now >= since_ ? now - since_ : 0;
            } else {
                held = true;
            }
        }
        wasHeld_ = held;
        if (event) *event = e;
        return held;
    }

    bool keeping() const { return keeping_; }

private:
    bool keeping_ = false;
    bool wasHeld_ = false;
    uint64_t since_ = 0;
    uint64_t lowSince_ = 0;
    float low_ = 1.0f;
};

// --- Touch buzzes ------------------------------------------------------------------------------

// A touch buzz on this hand. `fixes`: the Sense fixes act. `grip`, `trigger`: the hand's squeezes
// (below 0 not known: no buzz while the fixes act).
inline bool TouchBuzzAllowed(bool fixes, float grip, float trigger) {
    if (!fixes) return true;
    return grip >= kTouchSqueeze || trigger >= kTouchSqueeze;
}

}  // namespace tsv::sense
