#pragma once

// The seamless boot, stage S1 (seamless_boot.txt; captures/SEAMLESS-BOOT-RESEARCH-2026-12-07.md).
// With a save found at the start, the headset stays black from the launcher's calibration until
// Jin is in control: no title, no menu and no loading screen. The title's Continue queues the
// game's own load of the newest save 0.2 s after it is laid out; once the first image from Jin's
// eyes is in the headset and the game's own fade is (nearly) done, the black lifts over 1 s.
// Without a save the black lifts onto the title once its labels are laid out.
//
// Pure logic, tested offline by seamless_boot_selftest: the file, the stages and the curve. The
// game side is SeamlessBootGame.cpp; the black quad and the fade are in xr/HeadTracking.cpp.

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>

namespace tsv::seamless {

// seamless_boot.txt. S1: off with no file (until a headset run passes); the file there turns it
// on, "off" in it turns it off again. Numbers in seconds.
struct Settings {
    bool on = false;
    uint64_t fadeMs = 1000;    // "fade 1.0": the fade-in (0.5 to 2.0 s)
    uint64_t settleMs = 250;   // "settle 0.25": after the ready signal (0 to 2 s)
    uint64_t limitMs = 40000;  // "limit 40": after the load is queued, counted only while the
                               // load is not running (10 to 120 s; see Machine::LoadBusy)
    uint64_t delayMs = 200;    // "delay 0.2": the load after Continue is laid out (0 to 5 s)
};

// The fixed times (ms).
inline constexpr uint64_t kNoContinueMs = 1500;   // the title's labels, and no Continue among them
inline constexpr uint64_t kNoQueueMs = 6000;      // Continue laid out, and nothing queued
inline constexpr uint64_t kHoldLimitMs = 60000;   // from the hold's start, while no load is queued
inline constexpr uint64_t kLoadCapMs = 120000;    // from the load queued, whatever happens
inline constexpr uint64_t kCutsceneMs = 1000;     // a scripted camera after the load, held
inline constexpr uint64_t kGameFadeWaitMs = 1500; // the game's own fade not under the gate by then
inline constexpr float kGameFadeGate = 0.1f;      // the game's fade alpha under this: its image is up
inline constexpr uint64_t kBHoldMs = 1500;        // B held this long: the black lifts
inline constexpr uint64_t kNoFadeWaitMs = 3000;   // the fade's pass not ready: wait, then a cut
inline constexpr uint64_t kTitleSettleMs = 500;   // no save: the title's labels, then its fade

namespace detail {

inline bool Space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

inline std::string Lower(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}

// A number of seconds in [lo, hi] as ms; false if it is not one.
inline bool Seconds(const std::string& text, double lo, double hi, uint64_t* ms) {
    if (text.empty()) return false;
    char* end = nullptr;
    const double v = std::strtod(text.c_str(), &end);
    if (!end || *end != '\0' || !(v >= lo && v <= hi)) return false;
    *ms = static_cast<uint64_t>(v * 1000.0 + 0.5);
    return true;
}

}  // namespace detail

// One line: "on", "off", "fade 1.0", "settle 0.25", "limit 40", "delay 0.2", empty, or a "#"
// comment (also after the words). False if it is not understood: it then changes nothing.
inline bool ParseLine(std::string line, Settings* s) {
    const size_t hash = line.find('#');
    if (hash != std::string::npos) line.resize(hash);
    std::string words[3];
    int n = 0;
    size_t at = 0;
    while (at < line.size()) {
        while (at < line.size() && detail::Space(line[at])) ++at;
        if (at >= line.size()) break;
        size_t end = at;
        while (end < line.size() && !detail::Space(line[end])) ++end;
        if (n == 2) return false;  // a word and one value at most
        words[n++] = detail::Lower(line.substr(at, end - at));
        at = end;
    }
    if (n == 0) return true;
    const std::string& word = words[0];
    if (n == 1) {
        if (word == "on") {
            s->on = true;
            return true;
        }
        if (word == "off") {
            s->on = false;
            return true;
        }
        return false;
    }
    const std::string& value = words[1];
    if (word == "fade") return detail::Seconds(value, 0.5, 2.0, &s->fadeMs);
    if (word == "settle") return detail::Seconds(value, 0.0, 2.0, &s->settleMs);
    if (word == "limit") return detail::Seconds(value, 10.0, 120.0, &s->limitMs);
    if (word == "delay") return detail::Seconds(value, 0.0, 5.0, &s->delayMs);
    return false;
}

// The whole file. `there`: the file exists (on unless "off" is in it; the last one wins). `bad`
// counts the lines not understood.
inline Settings Parse(const std::string& text, bool there, int* bad) {
    Settings s;
    s.on = there;
    int notUnderstood = 0;
    size_t from = 0;
    while (there && from <= text.size()) {
        size_t to = text.find('\n', from);
        if (to == std::string::npos) to = text.size();
        if (!ParseLine(text.substr(from, to - from), &s)) ++notUnderstood;
        from = to + 1;
    }
    if (bad) *bad = notUnderstood;
    return s;
}

// How dark the view is `t` ms into a fade of `T` ms: 1 before it, 0 at its end and after. With
// u = smoothstep(t / T), black = 1 - u^2.2: the light rises as u^2.2 (the fade multiplies the
// image's light), and smoothstep softens both ends.
inline float FadeBlack(double t, double T) {
    if (!(T > 0.0) || t >= T) return 0.0f;
    if (t <= 0.0) return 1.0f;
    const double x = t / T;
    const double u = x * x * (3.0 - 2.0 * x);
    const double black = 1.0 - std::pow(u, 2.2);
    return black < 0.0 ? 0.0f : black > 1.0 ? 1.0f : static_cast<float>(black);
}

enum class Stage {
    Off,      // the switch off, or not started
    NoSave,   // no save at the start: black until the title's labels
    Hold,     // a save: black, waiting for the title's Continue
    Title,    // Continue laid out: the load is due at `delay`
    Loading,  // the load is queued: black until the ready signal
    Settle,   // ready: the body's pose and the stereo pairs settle
    FadeIn,   // the light comes up
    Done,     // never again this launch
};

inline const char* StageName(Stage s) {
    switch (s) {
        case Stage::Off: return "off";
        case Stage::NoSave: return "nosave";
        case Stage::Hold: return "hold";
        case Stage::Title: return "title";
        case Stage::Loading: return "loading";
        case Stage::Settle: return "settle";
        case Stage::FadeIn: return "fadein";
        case Stage::Done: return "done";
    }
    return "?";
}

// What the headset needs each frame, and what changed.
struct Step {
    bool changed = false;  // the stage changed in this tick
    Stage stage = Stage::Off;
    const char* why = "";  // why (the stage's reason; at FadeIn, the outcome)
};

// The stages. Every Note and Tick takes `now` (ms, one clock). The game's thread notes the
// title, Continue, the load and the camera; the headset's thread ticks each frame.
class Machine {
public:
    // At the start: the switch's settings, and whether the scan found a save.
    void Start(const Settings& s, bool save, uint64_t now) {
        *this = Machine{};
        settings_ = s;
        if (!s.on) return;
        startAt_ = now;
        stage_ = save ? Stage::Hold : Stage::NoSave;
        why_ = save ? "a save: black until Jin" : "no save: black until the title";
    }

    // A title row laid out (the title world loaded); `isContinue`: the Continue row.
    void NoteTitleRow(uint64_t now, bool isContinue) {
        if (!titleAt_) titleAt_ = now;
        if (isContinue && !continueAt_) continueAt_ = now;
    }

    // Whether the load is due now (once): Continue laid out `delay` ago, and the black still on.
    bool TakeLoad(uint64_t now) {
        if (loadTaken_ || !continueAt_ || now < continueAt_ + settings_.delayMs) return false;
        if (stage_ != Stage::Hold && stage_ != Stage::Title) return false;
        loadTaken_ = true;
        return true;
    }

    // The load was queued (the game's own, or the confirm pressed), or could not be.
    void NoteLoad(uint64_t now, bool queued) {
        if (queued) {
            if (!queuedAt_) queuedAt_ = now;
        } else {
            queueFailed_ = true;
        }
    }

    // Each image of the main view: from Jin's eyes (player), a scripted camera that is not the
    // menu's (cutscene), or neither. Counted only after the load was queued.
    void NoteImage(uint64_t now, bool player, bool cutscene) {
        if (!queuedAt_) return;
        if (player && !playerAt_) playerAt_ = now;
        if (cutscene) {
            if (!scriptedSince_) scriptedSince_ = now;
        } else {
            scriptedSince_ = 0;
        }
    }

    // The game's world-mode byte (0 no world, 1 loading, 2 a 3D world; below 0: not known), each
    // headset frame. 0 or 1 after the load was queued: the game's warp is running.
    void NoteWorld(int mode) { worldMode_ = mode; }

    // The game's load is running: the world is gone or loading, or (the byte not known) no
    // player image yet. The black stays and the file's limit waits; only the cap, B and Escape
    // lift it then. A world still up right after the queue (the title's) is not the load.
    bool LoadBusy() const {
        if (!queuedAt_) return false;
        if (worldMode_ >= 0) return worldMode_ != 2;
        return !playerAt_;
    }

    // Each headset frame. `projection`: the headset shows from the head now; `fadeAlpha`: the
    // game's full-screen fade (below 0: not known); `bHeldSince`: B held since (0: up);
    // `escape`: Escape pressed in the game's window; `canFade`: the fade's pass is ready.
    Step Tick(uint64_t now, bool projection, float fadeAlpha, uint64_t bHeldSince, bool escape,
              bool canFade) {
        Step out;
        const Stage was = stage_;
        if (stage_ == Stage::Off || stage_ == Stage::Done) {
            out.stage = stage_;
            return out;
        }
        if (Holding()) {
            if (bHeldSince && now - bHeldSince >= kBHoldMs) {
                Lift(now, "the player held B", canFade);
            } else if (escape) {
                Lift(now, "the player pressed Escape", canFade);
            } else if (!queuedAt_ && now - startAt_ >= kHoldLimitMs) {
                Lift(now, "the hold's limit (60 s, no load queued)", canFade);
            } else if (queuedAt_ && now - queuedAt_ >= kLoadCapMs) {
                Lift(now, LoadBusy() ? "the cap (120 s after the load was queued; the load still running)"
                                     : "the cap (120 s after the load was queued)",
                     canFade);
            }
        }
        if (LoadBusy()) busyAt_ = now;
        switch (stage_) {
            case Stage::NoSave:
                if (titleAt_ && now - titleAt_ >= kTitleSettleMs) Lift(now, "no save: the title", canFade);
                break;
            case Stage::Hold:
                if (queuedAt_) {
                    To(Stage::Loading, "the load is queued");
                } else if (continueAt_) {
                    To(Stage::Title, "Continue is laid out");
                } else if (titleAt_ && now - titleAt_ >= kNoContinueMs) {
                    Lift(now, "no Continue on the title", canFade);
                }
                break;
            case Stage::Title:
                if (queuedAt_) {
                    To(Stage::Loading, "the load is queued");
                } else if (queueFailed_) {
                    Lift(now, "the load could not be queued", canFade);
                } else if (now - continueAt_ >= kNoQueueMs) {
                    Lift(now, "nothing queued 6 s after Continue", canFade);
                }
                break;
            case Stage::Loading: {
                // A scripted camera counts not while the world-mode byte says the warp runs; the
                // file's limit counts from the queue, or from the last tick the load ran.
                const bool warping = worldMode_ >= 0 && LoadBusy();
                const uint64_t limitFrom = busyAt_ > queuedAt_ ? busyAt_ : queuedAt_;
                if (scriptedSince_ && !warping && now - scriptedSince_ >= kCutsceneMs) {
                    Lift(now, "a cutscene or dialogue first", canFade);
                } else if (!LoadBusy() && now - limitFrom >= settings_.limitMs) {
                    Lift(now, busyAt_ ? "the limit after the load (no ready signal since the load ran)"
                                      : "the limit after the load (the load never started)",
                         canFade);
                } else if (playerAt_ && projection &&
                           ((fadeAlpha >= 0.0f && fadeAlpha < kGameFadeGate) ||
                            now - playerAt_ >= kGameFadeWaitMs)) {
                    readyAt_ = now;
                    readyAlpha_ = fadeAlpha;
                    To(Stage::Settle, fadeAlpha >= 0.0f && fadeAlpha < kGameFadeGate
                                          ? "ready: the player image, the projection, the game's fade done"
                                          : "ready: the player image, the projection, 1.5 s since that image");
                }
                break;
            }
            case Stage::Settle:
                if (now - readyAt_ >= settings_.settleMs) {
                    if (canFade) {
                        Lift(now, "Jin in control", true);
                    } else if (now - readyAt_ >= settings_.settleMs + kNoFadeWaitMs) {
                        Lift(now, "Jin in control (a cut: the fade's pass is not there)", false);
                    }
                }
                break;
            case Stage::FadeIn:
                if (cut_ || now - fadeAt_ >= settings_.fadeMs) {
                    stage_ = Stage::Done;
                }
                break;
            default:
                break;
        }
        out.changed = stage_ != was;
        out.stage = stage_;
        out.why = stage_ == Stage::Done ? outcome_ : why_;
        return out;
    }

    Stage stage() const { return stage_; }
    const char* why() const { return why_; }
    const char* outcome() const { return outcome_; }
    bool cut() const { return cut_; }
    float readyAlpha() const { return readyAlpha_; }
    uint64_t startAt() const { return startAt_; }
    uint64_t continueAt() const { return continueAt_; }
    uint64_t queuedAt() const { return queuedAt_; }
    uint64_t playerAt() const { return playerAt_; }
    uint64_t fadeAt() const { return fadeAt_; }
    uint64_t busyAt() const { return busyAt_; }
    int worldMode() const { return worldMode_; }

    // The black is held (the quad instead of the game's image): before the fade.
    bool Holding() const {
        return stage_ == Stage::NoSave || stage_ == Stage::Hold || stage_ == Stage::Title ||
               stage_ == Stage::Loading || stage_ == Stage::Settle;
    }
    // How dark the view is (1 black, 0 the game's image).
    float Black(uint64_t now) const {
        if (Holding()) return 1.0f;
        if (stage_ != Stage::FadeIn || cut_) return 0.0f;
        return FadeBlack(static_cast<double>(now - fadeAt_), static_cast<double>(settings_.fadeMs));
    }
    // The HUD's quads (they are not dimmed by the fade): only once it is over.
    bool Hud() const { return stage_ == Stage::Off || stage_ == Stage::Done; }

private:
    void To(Stage s, const char* why) {
        stage_ = s;
        why_ = why;
    }
    void Lift(uint64_t now, const char* why, bool canFade) {
        stage_ = Stage::FadeIn;
        why_ = why;
        outcome_ = why;
        fadeAt_ = now;
        cut_ = !canFade;
    }

    Settings settings_;
    Stage stage_ = Stage::Off;
    const char* why_ = "";
    const char* outcome_ = "";
    uint64_t startAt_ = 0;
    uint64_t titleAt_ = 0;
    uint64_t continueAt_ = 0;
    bool loadTaken_ = false;
    uint64_t queuedAt_ = 0;
    bool queueFailed_ = false;
    uint64_t playerAt_ = 0;
    uint64_t scriptedSince_ = 0;
    int worldMode_ = -1;    // the game's world-mode byte (-1: not known)
    uint64_t busyAt_ = 0;   // the last tick the load was running (0: not yet)
    uint64_t readyAt_ = 0;
    float readyAlpha_ = -1.0f;
    uint64_t fadeAt_ = 0;
    bool cut_ = false;
};

}  // namespace tsv::seamless
