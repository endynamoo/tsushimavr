#pragma once

// The intent layer (docs/OPENXR-ONLY.md section 4 step 6, built 2026-12-15). The owner, 2026-12-15
// 09:00: "crouch not working, we need to implement input with OpenXR, make that top priority."
//
// What the player does with the controllers (an OpenXR action's edge: a click, a tap, a hold, a
// gesture) is an INTENT (Crouch, Dodge, Jump, Heal, ...). Each intent goes to the game's own
// request when the mod has one (the crouch's own toggle `crouch_direct`, the heal and the horse
// call asked by key), and only otherwise to its pad button in the game's own pad object
// (PadInject). Every intent ends in ONE log line: where it came from (the OpenXR action), the
// intent, the route it took and what came of it; every 10 s a summary.
//
// The raw side (RawEdges): every edge of every boolean OpenXR action, one line each (rate-limited),
// and whether the runtime has the action active at all, so a test run shows exactly what the
// controllers sent (2026-12-15: "the right stick click did nothing" could not be told from the
// log: only the left stick's click was logged).
//
// vr_input.txt words (each on with no word, the owner's ship-on rule):
//   intents on|off         the routing below (the D-pad's heal and horse call asked of the game by
//                          key first); off: their D-pad buttons, as before. The log lines stay.
//   input_edges on|off     the raw edge lines (one release, for the tests)
//   crouch_putaway on|off  a crouch wanted while the game still has its katana drawn but it is
//                          shown sheathed: the game puts it away first (game/Crouch.h Sheathing)
//   xy_keep on|off         in play, with the sword system running, the player's own X and Y never
//                          reach the game as its attacks (the owner, 2026-12-15: attacks come only
//                          from the sword); Y still goes to a prompt the game shows and to the
//                          horse (xr/SwordButtons.h FaceGate). With `off`: the old double press
//   crouch_fast on|off     the crouch tap pressed on the pad's thread at once from the decision's
//                          last image, when that is plain (game/Crouch.h FastAct)
//   focus_on_input on|off  real controller input while another window has the desktop's focus
//                          brings the game's window to the front (at most once per 2 s; never
//                          without controller input)
//
// No Windows, XR or game code: intents_selftest.

#include <cstdint>
#include <cstdio>
#include <string>

namespace tsv::xr::intents {

enum class Intent : uint8_t {
    Crouch,
    Dodge,
    Jump,
    Attack,
    Heavy,      // Y: the heavy attack, and the game's interact
    Run,
    Menu,
    Heal,
    HorseCall,
    Standoff,
    Stow,       // D-pad right: the game's gesture menu, its sheathe
    Recenter,
    DebugPanel,
    BambooStrike,  // a real cut while the bamboo strike runs (game/Walkup.h)
    BambooExit,    // the katana sheathed while it runs
};
inline constexpr int kIntents = 15;

enum class Way : uint8_t {
    Direct,  // the game's own request (by key, its own toggle): the pad button only if it says no
    Pad,     // a button in the game's pad object (PadInject; the virtual pad only with `vigem`)
    Mod,     // the mod's own (the recenter, the debug panel)
};

struct Spec {
    Intent intent;
    const char* name;
    Way way;
    const char* direct;  // the request, or nullptr
    const char* button;  // the pad button: the fallback, or the way (nullptr: none)
};

inline constexpr Spec kSpecs[kIntents] = {
    {Intent::Crouch, "Crouch", Way::Direct, "crouch_direct (the game's own crouch toggle)",
     "the crouch key in the game's pad object"},
    {Intent::Dodge, "Dodge", Way::Pad, nullptr, "B"},
    {Intent::Jump, "Jump", Way::Pad, nullptr, "A"},
    {Intent::Attack, "Attack", Way::Pad, nullptr, "X"},
    {Intent::Heavy, "Heavy/Interact", Way::Pad, nullptr, "Y"},
    {Intent::Run, "Run", Way::Pad, nullptr, "L3"},
    {Intent::Menu, "Menu", Way::Pad, nullptr, "Start"},
    {Intent::Heal, "Heal", Way::Direct, "heal_direct (by key)", "D-pad down"},
    {Intent::HorseCall, "HorseCall", Way::Direct, "horse_call_direct (by key)", "D-pad left"},
    {Intent::Standoff, "Standoff", Way::Pad, nullptr, "D-pad up"},
    {Intent::Stow, "Stow", Way::Pad, nullptr, "D-pad right"},
    {Intent::Recenter, "Recenter", Way::Mod, "the mod's recenter", nullptr},
    {Intent::DebugPanel, "DebugPanel", Way::Mod, "the debug panel's toggle", nullptr},
    {Intent::BambooStrike, "BambooStrike", Way::Direct,
     "the game's own read of BambooStrike1..5 answered (walkup.txt, btnks 94..98)", "A/X/Y/B/LB"},
    {Intent::BambooExit, "BambooExit", Way::Direct,
     "the game's own read of BambooStrikeExit answered (btnk 99)", "RT"},
};

inline const Spec& SpecOf(Intent i) { return kSpecs[static_cast<int>(i)]; }
inline const char* Name(Intent i) { return SpecOf(i).name; }

enum class Result : uint8_t {
    Took,      // the game's own request said yes
    Pressed,   // its pad button went to the game
    FellBack,  // the request said no or did not run: the pad button instead
    Refused,   // the mod would not (why in the detail)
    Taken,     // another of the mod's things took it (Chi-Homura, Kage-Kubi)
    Kept,      // kept from the game (a menu has the pad, the mod's own use of the button)
    Done,      // the mod's own (recenter, panel)
    NoResult,  // nothing came of it in kOpenMs
};
inline constexpr int kResults = 8;

inline const char* ResultName(Result r) {
    switch (r) {
        case Result::Took: return "TOOK";
        case Result::Pressed: return "PRESSED";
        case Result::FellBack: return "FELL BACK";
        case Result::Refused: return "REFUSED";
        case Result::Taken: return "TAKEN";
        case Result::Kept: return "KEPT";
        case Result::Done: return "DONE";
        case Result::NoResult: return "NO RESULT";
    }
    return "?";
}

// An intent still waiting for its result this long ends as NoResult (its last step said).
inline constexpr uint64_t kOpenMs = 3000;
inline constexpr uint64_t kSummaryMs = 10000;
// One line per intent, but at most this many of one intent in a summary's window (a fight's B
// presses); the rest are counted in the summary.
inline constexpr int kLinesPerWindow = 12;

// --- vr_input.txt ------------------------------------------------------------------------------

struct Settings {
    bool intents = true;
    bool edges = true;
    bool putAway = true;
    bool xyKeep = true;
    bool crouchFast = true;
    bool focusOnInput = true;
    bool operator==(const Settings& o) const {
        return intents == o.intents && edges == o.edges && putAway == o.putAway &&
               xyKeep == o.xyKeep && crouchFast == o.crouchFast && focusOnInput == o.focusOnInput;
    }
    bool operator!=(const Settings& o) const { return !(*this == o); }
};

// "<word> on|off" (also 1/0, true/false); anything else leaves the default (on). Case does not
// matter; the other words of vr_input.txt are DirectAsk.h's and PadInject.h's.
inline Settings Parse(const std::string& text) {
    Settings s;
    std::string prev, word;
    auto flush = [&] {
        if (word.empty()) return;
        bool* target = prev == "intents"           ? &s.intents
                       : prev == "input_edges"    ? &s.edges
                       : prev == "crouch_putaway" ? &s.putAway
                       : prev == "xy_keep"        ? &s.xyKeep
                       : prev == "crouch_fast"    ? &s.crouchFast
                       : prev == "focus_on_input" ? &s.focusOnInput
                                                  : nullptr;
        if (target) {
            if (word == "off" || word == "0" || word == "false") *target = false;
            if (word == "on" || word == "1" || word == "true") *target = true;
        }
        prev = word;
        word.clear();
    };
    for (char ch : text) {
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
        if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '_') {
            word += ch;
        } else {
            flush();
        }
    }
    flush();
    return s;
}

// --- The intents' own log ------------------------------------------------------------------------

// Not thread-safe: the caller locks (xr/IntentLayer.cpp). Each intent has at most one open at a
// time; a new one of the same intent ends the old as NoResult first.
class Tracker {
public:
    // Opens an intent from `source` (the OpenXR action and how: "the right stick click
    // (/user/hand/right/input/thumbstick/click), a tap of 120 ms"). `closed`: the line of an older
    // one of the same intent still open, ended as NoResult (empty if none).
    uint32_t Begin(Intent i, const std::string& source, uint64_t now, std::string* closed) {
        Open& o = open_[static_cast<int>(i)];
        if (closed) closed->clear();
        if (o.open && closed) Close(i, Result::NoResult, "a new one began", now, closed);
        o = Open{};
        o.open = true;
        o.id = next_++;
        o.since = now;
        o.source = source;
        return o.id;
    }
    bool IsOpen(Intent i) const { return open_[static_cast<int>(i)].open; }
    // A step on the way ("the crouch's decision", "crouch_direct asked"): kept for the line.
    void Step(Intent i, const std::string& step) {
        Open& o = open_[static_cast<int>(i)];
        if (!o.open) return;
        if (!o.route.empty()) o.route += " > ";
        o.route += step;
    }
    // Ends the open intent `i`; false if none was open. `line`: its one line, or empty when it is
    // over this window's kLinesPerWindow (counted all the same).
    bool End(Intent i, Result r, const std::string& detail, uint64_t now, std::string* line) {
        if (line) line->clear();
        if (!open_[static_cast<int>(i)].open) return false;
        Close(i, r, detail, now, line);
        return true;
    }
    // The first intent open past kOpenMs, ended as NoResult; false when none.
    bool Expire(uint64_t now, std::string* line) {
        for (int k = 0; k < kIntents; ++k) {
            const Open& o = open_[k];
            if (o.open && now - o.since >= kOpenMs) {
                Close(static_cast<Intent>(k), Result::NoResult, "nothing came of it", now, line);
                return true;
            }
        }
        return false;
    }
    // Every kSummaryMs (or now, `force`): the window's intents by result ("Crouch 2 (TOOK 1,
    // REFUSED 1)"), or "none"; false between summaries. The window starts again.
    bool Summary(uint64_t now, std::string* line, bool force = false) {
        if (last_ == 0) last_ = now;
        if (!force && now - last_ < kSummaryMs) return false;
        last_ = now;
        std::string text;
        for (int k = 0; k < kIntents; ++k) {
            int total = 0;
            for (int r = 0; r < kResults; ++r) total += counts_[k][r];
            if (total == 0) continue;
            char part[160];
            int used = std::snprintf(part, sizeof(part), "%s%s %d (", text.empty() ? "" : "; ",
                                     kSpecs[k].name, total);
            bool first = true;
            for (int r = 0; r < kResults && used > 0 && used < static_cast<int>(sizeof(part)); ++r) {
                if (counts_[k][r] == 0) continue;
                used += std::snprintf(part + used, sizeof(part) - used, "%s%s %d", first ? "" : ", ",
                                      ResultName(static_cast<Result>(r)), counts_[k][r]);
                first = false;
            }
            text += part;
            text += ")";
            if (lines_[k] > kLinesPerWindow) {
                char more[64];
                std::snprintf(more, sizeof(more), " [%d not logged one by one]",
                              lines_[k] - kLinesPerWindow);
                text += more;
            }
        }
        for (auto& row : counts_)
            for (int& c : row) c = 0;
        for (int& l : lines_) l = 0;
        if (line) *line = text.empty() ? "none" : text;
        return true;
    }
    int count(Intent i, Result r) const { return counts_[static_cast<int>(i)][static_cast<int>(r)]; }
    uint32_t lastId() const { return next_ - 1; }

private:
    struct Open {
        bool open = false;
        uint32_t id = 0;
        uint64_t since = 0;
        std::string source;
        std::string route;
    };

    void Close(Intent i, Result r, const std::string& detail, uint64_t now, std::string* line) {
        Open& o = open_[static_cast<int>(i)];
        const Spec& spec = SpecOf(i);
        ++counts_[static_cast<int>(i)][static_cast<int>(r)];
        const bool say = ++lines_[static_cast<int>(i)] <= kLinesPerWindow;
        if (line && say) {
            char head[96];
            std::snprintf(head, sizeof(head), "intent #%u %s: ", o.id, spec.name);
            char tail[64];
            std::snprintf(tail, sizeof(tail), " (%llu ms)",
                          static_cast<unsigned long long>(now - o.since));
            *line = std::string(head) + "from " + o.source + "; route " +
                    (o.route.empty() ? std::string(WayText(spec)) : o.route) + "; result " +
                    ResultName(r) + (detail.empty() ? "" : ": " + detail) + tail;
        }
        o = Open{};
    }
    static const char* WayText(const Spec& s) {
        return s.way == Way::Direct ? "the game's own request"
               : s.way == Way::Pad  ? "its pad button (no request of the game's for it yet)"
                                    : "the mod's own";
    }

    Open open_[kIntents];
    int counts_[kIntents][kResults] = {};
    int lines_[kIntents] = {};
    uint32_t next_ = 1;
    uint64_t last_ = 0;
};

// --- The raw OpenXR side -------------------------------------------------------------------------

// Every boolean action read per hand: a slot each. Its edges, held times, and whether the runtime
// has it active (bound to something on the current controller).
class RawEdges {
public:
    static constexpr int kSlots = 16;
    static constexpr int kLinesPerWindow = 24;  // per slot per kSummaryMs: the rest counted

    enum class Edge : uint8_t { None, Down, Up };

    struct Out {
        Edge edge = Edge::None;
        uint64_t heldMs = 0;      // with Up
        bool log = false;         // log this edge's line (under the slot's rate)
        bool activeChanged = false;
        bool active = false;
    };

    // Each poll: slot `slot`'s state as the runtime gave it (`active`: isActive).
    Out Update(int slot, bool active, bool down, uint64_t now) {
        Out out;
        if (slot < 0 || slot >= kSlots) return out;
        Slot& s = slots_[slot];
        out.active = active;
        if (!s.seen || active != s.active) {
            out.activeChanged = true;
            s.active = active;
        }
        s.seen = true;
        down = active && down;
        if (down && !s.down) {
            out.edge = Edge::Down;
            s.since = now;
            ++s.downs;
        } else if (!down && s.down) {
            out.edge = Edge::Up;
            out.heldMs = now - s.since;
        }
        s.down = down;
        if (out.edge != Edge::None) {
            out.log = ++s.lines <= kLinesPerWindow;
            if (!out.log) ++s.unlogged;
        }
        return out;
    }
    int downs(int slot) const { return slot >= 0 && slot < kSlots ? slots_[slot].downs : 0; }
    int unlogged(int slot) const { return slot >= 0 && slot < kSlots ? slots_[slot].unlogged : 0; }
    bool active(int slot) const { return slot >= 0 && slot < kSlots && slots_[slot].active; }
    // The window's presses ("right stick click 3, B 5"), "none"; the window starts again.
    template <typename NameOf>
    std::string Window(NameOf nameOf) {
        std::string text;
        for (int k = 0; k < kSlots; ++k) {
            Slot& s = slots_[k];
            if (s.downs > 0) {
                char part[96];
                std::snprintf(part, sizeof(part), "%s%s %d%s", text.empty() ? "" : ", ", nameOf(k),
                              s.downs, s.unlogged > 0 ? " (some not logged)" : "");
                text += part;
            }
            s.downs = 0;
            s.lines = 0;
            s.unlogged = 0;
        }
        return text.empty() ? "none" : text;
    }

private:
    struct Slot {
        bool seen = false;
        bool active = false;
        bool down = false;
        uint64_t since = 0;
        int downs = 0;
        int lines = 0;
        int unlogged = 0;
    };
    Slot slots_[kSlots];
};

// --- The D-pad's intents (the right stick click held, the left stick pushed: StickShift.h) -------

// Which intent a D-pad direction is (0 up, 1 down, 2 left, 3 right).
inline Intent DpadIntent(int direction) {
    switch (direction) {
        case 0: return Intent::Standoff;
        case 1: return Intent::Heal;
        case 2: return Intent::HorseCall;
        default: return Intent::Stow;
    }
}

// Whether a D-pad intent is asked of the game first: `intentsOn` (vr_input.txt intents), its own
// `*_direct` switch, and only in play (never a game menu's navigation, the VR menu, a scene).
inline bool AskFirst(Intent i, bool intentsOn, bool directOn, bool inPlay) {
    return intentsOn && directOn && inPlay && SpecOf(i).way == Way::Direct &&
           (i == Intent::Heal || i == Intent::HorseCall);
}

}  // namespace tsv::xr::intents
