#pragma once

// Squeeze-throughs and the game's other walk-through traversals, taken by walking into them
// (auto_traverse.txt; on without it). The owner, bout 232: "When we get to those squeeze-through
// sections, it should automatically trigger if you just walk through it. Get rid of the
// interface and just automatically do it each time you get close enough."
//
// The game offers a squeeze as one of its CInteracts (HandInteract.h): it turns CURRENT (state 1,
// the prompt) when Jin is within its distance and angle, and Y takes it through approach, begin
// and complete in one image (bout 232, 13:14:41: `CURRENT -> approach -> ready -> begin ->
// complete`). Research: build/housekeeping/captures/AUTO-TRAVERSE-RESEARCH-2026-12-08.md.
//
// Which interacts are traversals, from what HandInteractGame.cpp reads of each (Facts):
//   1. its SInteractData's IS_NAVIGATION (a bool at CInteract +0x2E4; the script's own field
//      list, static) is set: the game marks its navigation interacts so;
//   2. or a CCrawlspaceExit (class 0x17) is in its owner chain (+0x38);
//   3. or its prompt's text id (+0x2E8) or action icon (+0x2DC) is one the file lists (`text`,
//      `icon`: what the probe logs at a squeeze, for one the first two miss).
// Never a door's (CDoor in the chain) or a container's (CItemContainer: loot).
//
// When the CURRENT interact is a traversal, Jin moves the way he faces (his step, the room walk
// or the stick), and, when its place is known, he faces it within `angle` and is within
// `reach`, all for `dwell` s: Y is tapped (kTapMs), the game's own path from the press on. Once
// per approach: that interact is not taken again until it has been off the prompt for `rearm`
// s, and nothing is taken within `cooldown` s of the last. Never in a fight, a menu, a cutscene,
// with the sword or the bow out, or riding (Y is the heavy attack in a fight).
//
// auto_traverse.txt (any order, case does not matter):
//   off               nothing (the game's prompt and button as always)
//   probe             logs each prompt's facts and what it would do; takes nothing
//   setstate          take it by the game's SetState(interact, 2) instead of a tap of Y
//                     (skips the button path's own bookkeeping: an experiment)
//   hide              hide a traversal's prompt (its IS_HIDDEN, +0x5F7, by the game's setter);
//                     undone at once, and not tried again, if it takes the prompt away
//   nonav             not by IS_NAVIGATION (only the chain and the lists)
//   text <hex>        a prompt text id that is a traversal (up to 8)
//   icon <n>          an action icon that is a traversal (up to 8)
//   speed <cm/s>      10 to 500 (40)        dwell <s>     0 to 2 (0.2)
//   reach <cm>        30 to 1000 (300)      angle <deg>   10 to 90 (60)
//   cooldown <s>      0.5 to 20 (3)         rearm <s>     0.2 to 20 (1)

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <string>

namespace tsv::autotraverse {

inline constexpr const char* kName = "auto traverse";
inline constexpr uint64_t kTapMs = 150;     // Y held this long
inline constexpr int kMostIds = 8;
inline constexpr float kStickMoves = 0.6f;  // the move stick this far pushes him

// The fields read (static, build v1053.9.1110.1020; the research's section 2).
namespace game {
inline constexpr uintptr_t kData = 0x2D0;        // SInteractData, inside the CInteract
inline constexpr uintptr_t kActionIcon = 0x2DC;  // ACTION_ICON (an enum, int)
inline constexpr uintptr_t kNavigation = 0x2E4;  // IS_NAVIGATION (bool)
inline constexpr uintptr_t kDefaultText = 0x2E8; // DEFAULT_TEXT (an 8-byte text id)
inline constexpr uintptr_t kPrompt = 0x5C0;      // UI_PROMPT (CUiPrompt*)
inline constexpr uintptr_t kHidden = 0x5F7;      // IS_HIDDEN (bool); its setter below
inline constexpr uint32_t kSetHiddenRva = 0x6B07E0;  // (interact, bool): stores, refreshes the prompt
inline constexpr const char* kSetHiddenPattern = "3A 91 F7 05 00 00 74 16 88 91 F7 05 00 00 48 8B 89 C0 05 00 00";
inline constexpr const char* kSetStatePattern = "4C 8B DC 53 56 48 83 EC 78 48 8B 05";  // at +0x6B02F0
// The accessor that hands the script its SInteractData: lea rax, [rcx+0x2D0] (+0x6AEC90).
inline constexpr uint32_t kDataAccessorRva = 0x6AEC90;
inline constexpr const char* kDataAccessorPattern = "48 8D 81 D0 02 00 00 83 FA 01 75 06 09 91 FC 05";
inline constexpr int kCrawlspaceExitClass = 0x17;
inline constexpr int kItemContainerClass = 0x19;
}  // namespace game

struct Config {
    bool on = true;        // no file: on
    bool probe = false;    // log, take nothing
    bool setState = false; // SetState(interact, 2) instead of Y
    bool hide = false;
    bool byNavigation = true;
    int texts = 0;
    uint64_t text[kMostIds] = {};
    int icons = 0;
    int icon[kMostIds] = {};
    float speed = 40.0f;    // cm/s along his facing
    float dwell = 0.2f;     // s
    float reach = 300.0f;   // cm, when its place is known
    float angle = 60.0f;    // degrees, when its place is known
    float cooldown = 3.0f;  // s
    float rearm = 1.0f;     // s

    bool operator==(const Config& o) const {
        if (on != o.on || probe != o.probe || setState != o.setState || hide != o.hide ||
            byNavigation != o.byNavigation || texts != o.texts || icons != o.icons ||
            speed != o.speed || dwell != o.dwell || reach != o.reach || angle != o.angle ||
            cooldown != o.cooldown || rearm != o.rearm) {
            return false;
        }
        for (int i = 0; i < texts; ++i) {
            if (text[i] != o.text[i]) return false;
        }
        for (int i = 0; i < icons; ++i) {
            if (icon[i] != o.icon[i]) return false;
        }
        return true;
    }
    bool operator!=(const Config& o) const { return !(*this == o); }
};

inline std::string Lower(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}

// auto_traverse.txt's text. No file: on. An unknown word is skipped; a number out of range
// keeps the default.
inline Config Parse(bool exists, const std::string& text) {
    Config c;
    if (!exists) return c;
    std::istringstream in(text);
    std::string word;
    // The next word if it reads whole as `base` (10: a number, 16: a hex id, 0: an int in
    // either way), else it is put back for the loop.
    const auto next = [&](int base, std::string* out) {
        const std::streampos at = in.tellg();
        if (!(in >> *out)) return false;
        char* end = nullptr;
        const char* s = out->c_str();
        if (base == 10) {
            std::strtod(s, &end);
        } else {
            std::strtoull(s, &end, base);
        }
        if (end == s || *end != '\0' || (base != 10 && *s == '-')) {
            in.clear();
            in.seekg(at);
            return false;
        }
        return true;
    };
    const auto number = [&](float lo, float hi, float* out) {
        std::string w;
        if (!next(10, &w)) return;
        const float v = std::strtof(w.c_str(), nullptr);
        if (std::isfinite(v) && v >= lo && v <= hi) *out = v;
    };
    while (in >> word) {
        const std::string w = Lower(word);
        if (w == "off") c.on = false;
        else if (w == "on") c.on = true;
        else if (w == "probe") c.probe = true;
        else if (w == "setstate") c.setState = true;
        else if (w == "hide") c.hide = true;
        else if (w == "nonav") c.byNavigation = false;
        else if (w == "speed") number(10.0f, 500.0f, &c.speed);
        else if (w == "dwell") number(0.0f, 2.0f, &c.dwell);
        else if (w == "reach") number(30.0f, 1000.0f, &c.reach);
        else if (w == "angle") number(10.0f, 90.0f, &c.angle);
        else if (w == "cooldown") number(0.5f, 20.0f, &c.cooldown);
        else if (w == "rearm") number(0.2f, 20.0f, &c.rearm);
        else if (w == "text") {
            std::string v;
            if (next(16, &v) && c.texts < kMostIds) {
                const unsigned long long id = std::strtoull(v.c_str(), nullptr, 16);
                if (id != 0) c.text[c.texts++] = id;
            }
        } else if (w == "icon") {
            std::string v;
            if (next(0, &v) && c.icons < kMostIds) {
                c.icon[c.icons++] = static_cast<int>(std::strtol(v.c_str(), nullptr, 0));
            }
        }
    }
    if (!c.on) {
        c.probe = false;
        c.hide = false;
    }
    return c;
}

inline void Describe(const Config& c, char* out, size_t size) {
    if (!c.on) {
        std::snprintf(out, size, "off: the game's prompt and button as always");
        return;
    }
    std::snprintf(out, size,
                  "ON%s: a traversal's prompt (squeeze, crawl, ...) is taken by %s when Jin walks "
                  "into it (%.0f cm/s, %.2f s%s); prompt %s; %d text id(s), %d icon(s) listed; "
                  "reach %.0f cm, angle %.0f, cooldown %.1f s, rearm %.1f s",
                  c.probe ? ", probe (logs only: takes nothing)" : "",
                  c.setState ? "the game's SetState" : "a tap of Y", c.speed, c.dwell,
                  c.byNavigation ? "; by the game's navigation flag" : "; NOT by the navigation flag",
                  c.hide ? "hidden" : "shown", c.texts, c.icons, c.reach, c.angle, c.cooldown,
                  c.rearm);
}

// --- What an interact is ---------------------------------------------------------------------

struct Facts {
    int navigation = -1;     // IS_NAVIGATION: 0, 1, or -1 not read
    int icon = -1;           // ACTION_ICON, -1 not read
    uint64_t text = 0;       // DEFAULT_TEXT's id, 0 none or not read
    bool crawlspace = false; // a CCrawlspaceExit in its owner chain
    bool door = false;       // a CDoor in it or pointed to
    bool container = false;  // a CItemContainer in its owner chain (loot)
};

enum class Kind { Other, Traversal };

enum class Reason { Navigation, Crawlspace, Text, Icon, Door, Container, None };

inline const char* ReasonText(Reason r) {
    switch (r) {
        case Reason::Navigation: return "the game's navigation flag";
        case Reason::Crawlspace: return "a crawlspace's";
        case Reason::Text: return "its text id is listed";
        case Reason::Icon: return "its icon is listed";
        case Reason::Door: return "a door's (never)";
        case Reason::Container: return "a container's (loot, never)";
        case Reason::None: return "not a traversal (no navigation flag, chain or listed id)";
    }
    return "";
}

inline Kind Classify(const Config& c, const Facts& f, Reason* why) {
    Reason r = Reason::None;
    if (f.door) r = Reason::Door;
    else if (f.container) r = Reason::Container;
    else if (c.byNavigation && f.navigation == 1) r = Reason::Navigation;
    else if (f.crawlspace) r = Reason::Crawlspace;
    else {
        for (int i = 0; i < c.texts && r == Reason::None; ++i) {
            if (f.text != 0 && f.text == c.text[i]) r = Reason::Text;
        }
        for (int i = 0; i < c.icons && r == Reason::None; ++i) {
            if (f.icon >= 0 && f.icon == c.icon[i]) r = Reason::Icon;
        }
    }
    if (why) *why = r;
    return r == Reason::Navigation || r == Reason::Crawlspace || r == Reason::Text ||
                   r == Reason::Icon
               ? Kind::Traversal
               : Kind::Other;
}

// --- When to take it -------------------------------------------------------------------------

struct Input {
    uint64_t now = 0;           // ms
    uintptr_t current = 0;      // the game's CURRENT interact, 0 none
    bool traversal = false;     // Classify said so
    bool placed = false;        // its place is known: `distance` and `toward`
    float distance = -1.0f;     // cm, Jin to it
    float toward[2] = {0, 0};   // the way from Jin to it (level, unit)
    bool jinKnown = false;      // `facing` and `velocity`
    float facing[2] = {1, 0};   // his forward (level, unit)
    float velocity[2] = {0, 0}; // cm/s, level: his step and the room walk
    float stick = 0.0f;         // the move stick, 0 to 1
    bool fight = false;
    bool blocked = false;       // a menu, a cutscene, out of gameplay
    bool swordOut = false;
    bool bowUp = false;
    bool riding = false;
};

enum class Why {
    Take,
    NoCurrent,
    NotTraversal,
    Blocked,
    Fight,
    SwordOut,
    BowUp,
    Riding,
    Still,      // he is not moving the way he faces
    Away,       // facing away from its place, or out of reach
    Taken,      // already taken on this approach
    Cooldown,
    Dwell,      // not yet `dwell` s
};

inline const char* WhyText(Why w) {
    switch (w) {
        case Why::Take: return "takes it";
        case Why::NoCurrent: return "no prompt";
        case Why::NotTraversal: return "not a traversal";
        case Why::Blocked: return "a menu or a cutscene";
        case Why::Fight: return "a fight is on";
        case Why::SwordOut: return "the sword is out";
        case Why::BowUp: return "the bow is up";
        case Why::Riding: return "riding";
        case Why::Still: return "he is not walking into it";
        case Why::Away: return "not facing it, or out of reach";
        case Why::Taken: return "taken on this approach already";
        case Why::Cooldown: return "just took one";
        case Why::Dwell: return "walking into it (waiting the dwell)";
    }
    return "";
}

inline float Dot2(const float a[2], const float b[2]) {
    return a[0] * b[0] + a[1] * b[1];
}

// The gates and the approach, without the timing. Why::Take when he is walking into it.
inline Why Gate(const Config& c, const Input& in) {
    if (!in.current) return Why::NoCurrent;
    if (!in.traversal) return Why::NotTraversal;
    if (in.blocked) return Why::Blocked;
    if (in.fight) return Why::Fight;
    if (in.swordOut) return Why::SwordOut;
    if (in.bowUp) return Why::BowUp;
    if (in.riding) return Why::Riding;
    const float along = in.jinKnown ? Dot2(in.velocity, in.facing) : 0.0f;
    const bool moving = along >= c.speed || in.stick >= kStickMoves;
    if (!moving) return Why::Still;
    if (in.placed && in.jinKnown) {
        const float cosine = std::cos(c.angle * 3.14159265f / 180.0f);
        if (!(in.distance >= 0.0f && in.distance <= c.reach) ||
            Dot2(in.facing, in.toward) < cosine) {
            return Why::Away;
        }
    }
    return Why::Take;
}

enum class Event {
    None,
    Take,     // tap Y now (or SetState): Output::target
    Would,    // probe: would take it
    TapEnd,   // Y let go
};

struct Output {
    Event event = Event::None;
    bool press = false;     // Y down this update
    uintptr_t target = 0;
    Why why = Why::NoCurrent;
};

class Machine {
public:
    Output Update(const Config& c, const Input& in) {
        Output out;
        // The tap in progress runs out whatever happens.
        if (tapping_) {
            if (in.now - tapStart_ < kTapMs) {
                out.press = true;
                out.target = taken_;
            } else {
                tapping_ = false;
                out.event = Event::TapEnd;
                out.target = taken_;
            }
        }
        // Re-arm the one taken once it has been off the prompt for `rearm` s.
        if (taken_ && in.current != taken_) {
            if (offSince_ == 0) offSince_ = in.now;
            if (static_cast<float>(in.now - offSince_) >= c.rearm * 1000.0f && !tapping_) {
                taken_ = 0;
                offSince_ = 0;
            }
        } else {
            offSince_ = 0;
        }
        if (!c.on) {
            since_ = 0;
            out.why = Why::NoCurrent;
            return out;
        }
        Why why = Gate(c, in);
        if (why == Why::Take && in.current == taken_) why = Why::Taken;
        if (why == Why::Take && lastTake_ != 0 &&
            static_cast<float>(in.now - lastTake_) < c.cooldown * 1000.0f) {
            why = Why::Cooldown;
        }
        if (why != Why::Take || in.current != sinceFor_) {
            since_ = 0;
            sinceFor_ = in.current;
        }
        if (why == Why::Take) {
            if (since_ == 0) since_ = in.now;
            if (static_cast<float>(in.now - since_) < c.dwell * 1000.0f) why = Why::Dwell;
        }
        out.why = why;
        if (why != Why::Take || out.event != Event::None) return out;
        taken_ = in.current;
        offSince_ = 0;
        lastTake_ = in.now;
        since_ = 0;
        out.target = in.current;
        if (c.probe) {
            out.event = Event::Would;
            return out;
        }
        out.event = Event::Take;
        if (!c.setState) {
            tapping_ = true;
            tapStart_ = in.now;
            out.press = true;
        }
        return out;
    }

    uintptr_t taken() const { return taken_; }

private:
    uintptr_t taken_ = 0;     // taken on this approach
    uint64_t offSince_ = 0;   // it has been off the prompt since
    uint64_t lastTake_ = 0;
    uint64_t since_ = 0;      // walking into the current one since
    uintptr_t sinceFor_ = 0;
    bool tapping_ = false;
    uint64_t tapStart_ = 0;
};

}  // namespace tsv::autotraverse
