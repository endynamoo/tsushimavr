#pragma once

// Resolve shown in real time (2026-12-10, fix/iai-reach-dash). The owner: "The resolve drop is a
// little bit confusing because you don't see it in real time. I feel like you do it and then you
// see the reflection ... that might actually be a UI thing". Pure logic, no game or Windows code:
// tests/resolve_hud_selftest.cpp. The game side is InfiniteResolveGame.cpp (SyncHud).
//
// Why the meter is late [static, build v1053.9.1110.1020; docs/RE-NOTES.md "Jin's Resolve"]. The
// game's HUD hears of Resolve only from its one setter, +0x8FB680(hero, new, reason, flag, delta):
// it stores Jin +0x43A4, copies it to the save (+0x52FDB0) and posts the HUD's event 0xF0 (hero,
// new, old, reason, flag, delta; +0x8FB85A), every call, with no test of its own. The mod's spends
// (Mushin's start and drain, Chi-Homura, Kage-Kubi, the hand signs, the Iai cost: Mushin.cpp
// SpendResolve) write +0x43A4 directly, so the meter keeps the old count until the game's next
// change (a kill, a parry): the "reflection" the owner saw.
//
// What the mod does now (mushin.txt `resolve_hud`):
//   - `game` part: on the game's thread (the image's body block), when Jin's Resolve is not what
//     the setter last stored (the setter's hook, InfiniteResolveGame.cpp, notes every store), the
//     mod's change is played through the game's own setter: the old value put back (only if
//     nothing changed it meanwhile), then the setter called with the new one and the delta, as a
//     game spend would. The HUD's event goes out; the meter moves at once. A drain (Mushin: 1 per
//     3 s) is played at most every kSyncGapMs; a jump of kSyncJump or more at once.
//   - `pips` part: the mod's own small readout ("Resolve [##+-] 2.6") on the item banner's strip
//     (xr/DebugPanelLayer.h UpdateBanner), while Mushin or Chi-Homura runs and for kLingerMs after
//     a change of the mod's or the end of either; never over an item's banner.
//     Since 2026-12-16 (game_hud.txt health drops the game's own pips: docs/HUD-PERIPHERAL-CUES.md
//     5) also for kLingerMs after EVERY change of Resolve (the game's own too: a kill, a parry, a
//     heal), and while a heal is refused for lack of it ("Resolve [-] 0.4: not enough to heal",
//     with the dry double tick); with a soft tick in the off (left) hand for each whole pip gained
//     or spent (WholePips). With Ki on (ki.txt) the readout waits while Ki's has the strip, its
//     time held, and Mushin and Chi-Homura running do not show it (they spend Ki).
//   `resolve_hud on` (the default) is both; `game`, `pips`, or `off`.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

namespace tsv::resolvehud {

inline constexpr const char* kName = "resolve hud";

// Less than this apart is the same Resolve (the setter's own value, a float).
inline constexpr float kSame = 0.005f;
// A drain is played through the setter at most this often; a jump this big at once.
inline constexpr uint64_t kSyncGapMs = 250;
inline constexpr float kSyncJump = 0.2f;
inline constexpr uint64_t kSyncLeastGapMs = 30;  // never twice in one image or so
// The readout stays this long after a change of the mod's, or after Mushin or Chi-Homura ends.
inline constexpr uint64_t kLingerMs = 2000;
// Its banner time, refreshed while it is shown (longer than an update's gap).
inline constexpr uint64_t kBannerMs = 600;
// Its place: as the item banner's (ItemBanner.h), a little higher so it reads apart.
inline constexpr float kYawDeg = 20.0f;
inline constexpr float kPitchDeg = -26.0f;
// More segments than this are not drawn as pips (the meter has a handful).
inline constexpr int kMostPips = 10;

enum class Mode : uint8_t { Off, Both, Game, Pips };

inline const char* ModeName(Mode m) {
    switch (m) {
        case Mode::Off: return "off";
        case Mode::Both: return "on (the game's meter told at once, and the mod's pips)";
        case Mode::Game: return "game (the game's meter told at once; no pips)";
        case Mode::Pips: return "pips (the mod's pips only; the game's meter as before)";
    }
    return "?";
}

inline bool SyncOn(Mode m) { return m == Mode::Both || m == Mode::Game; }
inline bool PipsOn(Mode m) { return m == Mode::Both || m == Mode::Pips; }

// mushin.txt's `resolve_hud on|off|game|pips` (the other words are Mushin's). `#` starts a
// comment. No word, or no file: on. `bad`: the word was there with something else after it.
inline Mode ParseMode(const std::string& text, bool* bad = nullptr) {
    Mode m = Mode::Both;
    if (bad) *bad = false;
    int have = 0;  // 1: "resolve_hud" seen, waiting for its value
    std::string word;
    bool comment = false;
    const auto take = [&]() {
        if (word.empty()) return;
        if (have == 1) {
            if (word == "on") {
                m = Mode::Both;
            } else if (word == "off") {
                m = Mode::Off;
            } else if (word == "game") {
                m = Mode::Game;
            } else if (word == "pips") {
                m = Mode::Pips;
            } else if (bad) {
                *bad = true;
            }
            have = 0;
        }
        if (word == "resolve_hud") have = 1;
        word.clear();
    };
    for (size_t i = 0; i <= text.size(); ++i) {
        const char ch = i < text.size() ? text[i] : '\n';
        if (ch == '#') comment = true;
        if (ch == '\n' || ch == '\r') comment = false;
        if (comment || ch == ' ' || ch == '\t' || ch == ',' || ch == '\n' || ch == '\r') {
            take();
            continue;
        }
        word += ch;
    }
    if (have == 1 && bad) *bad = true;  // "resolve_hud" with nothing after it
    return m;
}

inline bool Sane(float v) { return std::isfinite(v) && v >= 0.0f && v <= 100.0f; }

// --- The game's meter: when to play the mod's change through the setter -------------------

// `now` real ms; `current` Jin's Resolve; `stored` what the setter last stored (`known`: one was
// seen since the start or the last load); `lastSync` the last call (0: none).
inline bool SyncDue(uint64_t now, float current, float stored, bool known, uint64_t lastSync) {
    if (!known || !Sane(current) || !Sane(stored)) return false;
    const float d = std::fabs(current - stored);
    if (!(d > kSame)) return false;
    const uint64_t since = lastSync && now >= lastSync ? now - lastSync : UINT64_MAX;
    if (since < kSyncLeastGapMs) return false;
    return d >= kSyncJump || since >= kSyncGapMs;
}

// --- The mod's own readout --------------------------------------------------------------------

// "Resolve [##+-] 2.6": one pip per segment of `most` (rounded up, at most kMostPips), '#' full,
// '+' half or more, '-' less; the number to a tenth.
inline int Text(float resolve, float most, char* out, size_t size) {
    if (!Sane(resolve)) resolve = 0.0f;
    int pips = Sane(most) ? static_cast<int>(std::ceil(most - 1e-3f)) : 0;
    if (pips > kMostPips) pips = kMostPips;
    char bar[kMostPips + 1] = {};
    for (int i = 0; i < pips; ++i) {
        const float left = resolve - static_cast<float>(i);
        bar[i] = left >= 1.0f - 1e-3f ? '#' : left >= 0.5f ? '+' : '-';
    }
    bar[pips] = '\0';
    if (pips == 0) return std::snprintf(out, size, "Resolve %.1f", resolve);
    return std::snprintf(out, size, "Resolve [%s] %.1f", bar, resolve);
}

struct ReadoutIn {
    uint64_t now = 0;
    bool running = false;   // Mushin or Chi-Homura
    bool modChange = false; // the mod changed Resolve this image (not the game's setter)
    bool gameChange = false;  // Resolve changed since the last image, the game's own change too
    bool refused = false;   // a heal asked with under one Resolve (shown kLingerMs, "not enough")
    bool yield = false;     // another readout (Ki's) has the strip: wait, the time held
    bool known = false;     // Resolve read
    float resolve = 0.0f;
    float most = 0.0f;
};

// Whole pips gained (positive) or spent (negative) from `before` to `after`: how many whole numbers
// the value crossed (a hair under one counts as one: kSame). 0 when either is not a Resolve.
inline int WholePips(float before, float after) {
    if (!Sane(before) || !Sane(after)) return 0;
    return static_cast<int>(std::floor(after + kSame)) - static_cast<int>(std::floor(before + kSame));
}

struct ReadoutOut {
    bool show = false;     // the banner wanted now
    bool redraw = false;   // its text changed, or its time is to be refreshed
    bool began = false;    // shown now, not the image before (for the log)
    bool ended = false;    // not shown now, shown the image before
};

class Readout {
public:
    ReadoutOut Update(const ReadoutIn& in, char* text, size_t size) {
        ReadoutOut out;
        // Waiting for the strip: the time left is held, so it shows once the other readout ends.
        if (in.yield && lastNow_ && in.now > lastNow_) {
            if (lingerUntil_ > lastNow_) lingerUntil_ += in.now - lastNow_;
            if (refusedUntil_ > lastNow_) refusedUntil_ += in.now - lastNow_;
        }
        lastNow_ = in.now;
        const auto later = [](uint64_t* until, uint64_t at) {
            if (at > *until) *until = at;
        };
        if (in.running || in.modChange || in.gameChange || in.refused) later(&lingerUntil_, in.now + kLingerMs);
        if (in.refused) later(&refusedUntil_, in.now + kLingerMs);
        if (wasRunning_ && !in.running) later(&lingerUntil_, in.now + kLingerMs);
        wasRunning_ = in.running;
        out.show = !in.yield && in.known && (in.running || in.now < lingerUntil_);
        if (out.show) {
            const int n = Text(in.resolve, in.most, text, size);
            if (in.now < refusedUntil_ && n > 0 && static_cast<size_t>(n) < size) {
                std::snprintf(text + n, size - static_cast<size_t>(n), ": not enough to heal");
            }
            const std::string now(text);
            out.redraw = now != last_ || in.now >= refreshAt_;
            if (out.redraw) {
                last_ = now;
                refreshAt_ = in.now + kBannerMs / 2;
            }
        } else {
            last_.clear();
            refreshAt_ = 0;
        }
        out.began = out.show && !shown_;
        out.ended = !out.show && shown_;
        shown_ = out.show;
        return out;
    }

private:
    uint64_t lingerUntil_ = 0;
    uint64_t refusedUntil_ = 0;
    uint64_t lastNow_ = 0;
    uint64_t refreshAt_ = 0;
    bool wasRunning_ = false;
    bool shown_ = false;
    std::string last_;
};

}  // namespace tsv::resolvehud
