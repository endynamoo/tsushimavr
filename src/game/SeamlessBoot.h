#pragma once

// The seamless boot, stage S1 (seamless_boot.txt; captures/SEAMLESS-BOOT-RESEARCH-2026-12-07.md).
// With a save found at the start, the headset stays black from the launcher's calibration until
// Jin is in control: no title, no menu and no loading screen. The fast boot (2026-12-08,
// captures/SEAMLESS-FAST-2026-12-08.md): at the boot's end the game's own load of the newest save
// is queued instead of the title's warp ("early"), so the title world is never loaded; if that
// load starts no warp in 3 s, the title's warp runs after all and its Continue queues the load
// 0.2 s after it is laid out, as before. The black lifts over 0.5 s from the first image from
// Jin's eyes in the headset, together with the game's own fade, so his arrival move is seen
// ("start game" waits for the game's fade instead, as before). Without a save the black lifts
// onto the title once its labels are laid out.
//
// The arrival (S2, 2026-12-08, captures/SEAMLESS-ARRIVAL-2026-12-08.md): the owner wanted "that
// fun Grand Theft Auto character switch animation ... as Jin wakes up we see him lying down, like
// he's coming back to life". With "arrival wake" (the default) the game's own lying-down get-up
// is started on Jin during the black (SeamlessArrivalGame.cpp), the black holds kArrivalSettleMs
// more so he is already down, and the fade reveals him getting up; the view stays in his head
// (a game move: EyeAnchor's Move, damped to kArrivalViewTime). Refused or not found: the fade
// comes as before.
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
// When the fade starts: at the first player image with the projection (image, the default), or
// once the game's own fade is nearly done (game: the first version's gate).
enum class FadeStart { Image, Game };

// The arrival (S2): what is played on Jin as the black lifts. Wake: the default get-up
// (kWakeKey); None: nothing, as S1; Key: the file's own move key.
enum class Arrival { Wake, None, Key };

// The default get-up: the game's beach wake-up (Jin lying on the sand, then getting up), action
// id 0x0EBDF766EBBDCA76, as another mod's public research observed it (credited in the README:
// a fact, no code; captures/GOTVR-RESEARCH-2026-12-06.md, "named action ids").
inline constexpr uint64_t kWakeKey = 0x0EBDF766EBBDCA76ull;

struct Settings {
    bool on = false;
    uint64_t fadeMs = 500;     // "fade 0.5": the fade-in (0.2 to 2.0 s)
    uint64_t settleMs = 0;     // "settle 0": after the ready signal (0 to 2 s)
    uint64_t limitMs = 40000;  // "limit 40": after the load is queued, counted only while the
                               // load is not running (10 to 120 s; see Machine::LoadBusy)
    uint64_t delayMs = 200;    // "delay 0.2": the load after Continue is laid out (0 to 5 s)
    bool early = true;         // "early on|off": the load at the boot's end, instead of the title
    FadeStart start = FadeStart::Image;  // "start image|game"
    Arrival arrival = Arrival::Wake;     // "arrival wake|none|<move key>"
    uint64_t arrivalKey = kWakeKey;      // the move played (Wake: kWakeKey)
    bool arrivalProbe = false;           // "arrival probe": Jin's moves are logged while playing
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
inline constexpr uint64_t kEarlyWaitMs = 3000;    // the early load: no warp by then, the title after all
inline constexpr uint64_t kEarlyLiftMs = 12000;   // the early load: no warp and no title by then: lift
inline constexpr uint64_t kArrivalWaitMs = 1000;  // ready: the arrival's start is waited for this long
inline constexpr uint64_t kArrivalSettleMs = 300; // the arrival started: the black holds this much more
inline constexpr uint64_t kArrivalCapMs = 15000;  // the arrival still playing after this: it is stopped
inline constexpr float kArrivalViewTime = 0.3f;   // s: the view's spring through the arrival (EyeAnchor)
inline constexpr uint64_t kMenuLoadBlindMs = 5000; // a menu's load: old player images not counted this long
// The VR main menu's hand-over (bout 249: New game opens on a cutscene whose camera is the title's
// SetPose site, so neither Jin nor a cutscene was seen and the realm held 40 s on a running game).
// After a menu's load, once its warp has run and the world is up again with no Jin: the realm
// lifts onto the game's own camera kMenuWorldMs after that (the game's fade done), or
// kMenuWorldCapMs after it (the fade not done or not known). Whatever happens, it lifts
// kMenuLoadCapMs after the pick queued the load.
inline constexpr uint64_t kMenuWorldMs = 1500;
inline constexpr uint64_t kMenuWorldCapMs = 3000;
inline constexpr uint64_t kMenuLoadCapMs = 60000;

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

// A move key: 16 hex digits at most, "0x" optional. False if it is not one (or is 0).
inline bool Key(const std::string& text, uint64_t* key) {
    std::string t = text;
    if (t.size() > 2 && t[0] == '0' && t[1] == 'x') t = t.substr(2);
    if (t.empty() || t.size() > 16) return false;
    uint64_t v = 0;
    for (char c : t) {
        int d = -1;
        if (c >= '0' && c <= '9') d = c - '0';
        if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
        if (d < 0) return false;
        v = (v << 4) | static_cast<uint64_t>(d);
    }
    if (!v) return false;
    *key = v;
    return true;
}

}  // namespace detail

// One line: "on", "off", "fade 0.5", "settle 0", "limit 40", "delay 0.2", "early on|off",
// "start image|game", "arrival wake|none|probe|<move key>", empty, or a "#" comment (also after the words). False if it is not
// understood: it then changes nothing.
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
    if (word == "early") {
        if (value != "on" && value != "off") return false;
        s->early = value == "on";
        return true;
    }
    if (word == "start") {
        if (value != "image" && value != "game") return false;
        s->start = value == "image" ? FadeStart::Image : FadeStart::Game;
        return true;
    }
    if (word == "arrival") {
        if (value == "wake") {
            s->arrival = Arrival::Wake;
            s->arrivalKey = kWakeKey;
            return true;
        }
        if (value == "none" || value == "off") {
            s->arrival = Arrival::None;
            return true;
        }
        if (value == "probe") {  // on top of the move chosen: "arrival none" too to play nothing
            s->arrivalProbe = true;
            return true;
        }
        uint64_t key = 0;
        if (!detail::Key(value, &key)) return false;
        s->arrival = Arrival::Key;
        s->arrivalKey = key;
        return true;
    }
    if (word == "fade") return detail::Seconds(value, 0.2, 2.0, &s->fadeMs);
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

// The early load (the boot's end), each time the boot would warp to the title while it waits:
// a warp of its own up (taken: the boot ends with no title), still nothing after kEarlyWaitMs (3 s)
// (fallback: the title's warp after all), or wait.
enum class EarlyStep { Wait, Taken, Fallback };

inline EarlyStep EarlyNext(uint64_t now, uint64_t queuedAt, bool warpUp) {
    if (warpUp) return EarlyStep::Taken;
    if (now >= queuedAt && now - queuedAt >= kEarlyWaitMs) return EarlyStep::Fallback;
    return EarlyStep::Wait;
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

    // The arrival can be started this launch (the switch wants one and the game's code is as
    // expected): from now on the settle waits for it (ArrivalDue, NoteArrival).
    void ArmArrival() {
        if (settings_.on && settings_.arrival != Arrival::None) arrivalArmed_ = true;
    }

    // The arrival is due now (the game's thread starts it, then says how it went): ready, the
    // black still on, not tried yet.
    bool ArrivalDue() const { return arrivalArmed_ && !arrivalTried_ && stage_ == Stage::Settle; }

    // The arrival's start: `launched` (the move is playing on Jin), or refused.
    void NoteArrival(uint64_t now, bool launched) {
        if (arrivalTried_) return;
        arrivalTried_ = true;
        arrivalLaunched_ = launched;
        arrivalAt_ = now;
    }

    // A title row laid out (the title world loaded); `isContinue`: the Continue row.
    void NoteTitleRow(uint64_t now, bool isContinue) {
        if (!titleAt_) titleAt_ = now;
        if (isContinue && !continueAt_) continueAt_ = now;
    }

    // Whether the load is due now (once): Continue laid out `delay` ago, and the black still on.
    // Never while the VR main menu is up (the player picks).
    bool TakeLoad(uint64_t now) {
        if (menu_ || loadTaken_ || !continueAt_ || now < continueAt_ + settings_.delayMs) return false;
        if (stage_ != Stage::Hold && stage_ != Stage::Title) return false;
        loadTaken_ = true;
        return true;
    }

    // The early load is wanted now: a save, the hold on, the switch's "early" on, nothing queued
    // and not tried yet this launch.
    bool WantEarly() const {
        return !menu_ && stage_ == Stage::Hold && settings_.early && !queuedAt_ && !earlyTried_;
    }

    // --- The VR main menu (game/VrMainMenu.h) ---------------------------------------------
    // While it is up the stages wait for the player's pick: no load is taken, nothing lifts
    // the realm but Escape, and the limits do not count.
    void SetMenu(bool up) { menu_ = up; }
    bool menu() const { return menu_; }

    // The auto load's cancel (B, or the box unticked, VrMainMenu.h AutoRun): the menu comes up
    // in its place only if the game's load was not taken or queued yet and
    // the boot still holds before the load. True: the menu holds the boot (no load is taken
    // while it is up). False: too late, nothing changed.
    bool CancelForMenu() {
        if (loadTaken_ || queuedAt_) return false;
        if (stage_ != Stage::Hold && stage_ != Stage::Title) return false;
        menu_ = true;
        return true;
    }
    bool loadTaken() const { return loadTaken_ || queuedAt_ != 0; }

    // A pick queued the game's own load (Continue, Load, New game): the stages go on from
    // Loading. The player images of a world already up (the hold-B menu over a load that had
    // finished) are not counted until the new load's warp shows (the world-mode byte not 2)
    // or kMenuLoadBlindMs passed.
    void NoteMenuLoad(uint64_t now) {
        menu_ = false;
        if (!Holding()) return;
        queuedAt_ = now;
        loadTaken_ = true;
        queueFailed_ = false;
        early_ = false;
        playerAt_ = 0;
        scriptedSince_ = 0;
        busyAt_ = 0;
        readyAt_ = 0;
        menuLoad_ = true;
        menuLoadBusy_ = false;
        loadOverAt_ = 0;
        To(Stage::Loading, "the menu's pick queued the game's load");
    }

    // The menu's pick shows the game as it is (Settings, or no load to wait for): the realm lifts.
    void MenuLift(uint64_t now, const char* why, bool canFade) {
        menu_ = false;
        if (Holding()) Lift(now, why, canFade);
    }

    // The boot's title warp was replaced by the game's own load of the newest save.
    void NoteEarly(uint64_t now) {
        earlyTried_ = true;
        early_ = true;
        earlyAt_ = now;
        loadTaken_ = true;
        if (!queuedAt_) queuedAt_ = now;
    }

    // The early load's warp is up: the boot ends with no title.
    void NoteEarlyWarp(uint64_t now) {
        if (early_ && !earlyWarpAt_) earlyWarpAt_ = now;
    }

    // The early load started no warp: the title's warp runs after all, and its Continue queues
    // the load as before (back to Hold).
    void NoteEarlyFallback() {
        if (!early_ || earlyWarpAt_) return;  // its warp seen: too late to fall back
        early_ = false;
        earlyFailed_ = true;
        loadTaken_ = false;
        queuedAt_ = 0;
        busyAt_ = 0;
        playerAt_ = 0;
        scriptedSince_ = 0;
        if (stage_ == Stage::Loading) To(Stage::Hold, "the early load started no warp: the title after all");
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
        if (menuLoad_ && !menuLoadBusy_ && Since(now, queuedAt_) < kMenuLoadBlindMs) return;
        if (player && !playerAt_) playerAt_ = now;
        if (cutscene) {
            if (!scriptedSince_) scriptedSince_ = now;
        } else {
            scriptedSince_ = 0;
        }
    }

    // The game's world-mode byte (0 no world, 1 loading, 2 a 3D world; below 0: not known), each
    // headset frame. 0 or 1 after the load was queued: the game's warp is running.
    void NoteWorld(int mode) {
        worldMode_ = mode;
        if (menuLoad_ && mode >= 0 && mode != 2) menuLoadBusy_ = true;
    }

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
        if (menu_ && Holding()) {
            // The VR main menu is up: only Escape lifts the realm (onto what the game shows).
            if (escape) Lift(now, "the player pressed Escape (the menu was up)", canFade);
            out.changed = stage_ != was;
            out.stage = stage_;
            out.why = stage_ == Stage::Done ? outcome_ : why_;
            return out;
        }
        if (Holding()) {
            if (bHeldSince && Since(now, bHeldSince) >= kBHoldMs) {
                Lift(now, "the player held B", canFade);
            } else if (escape) {
                Lift(now, "the player pressed Escape", canFade);
            } else if (!queuedAt_ && Since(now, startAt_) >= kHoldLimitMs) {
                Lift(now, "the hold's limit (60 s, no load queued)", canFade);
            } else if (menuLoad_ && queuedAt_ && Since(now, queuedAt_) >= kMenuLoadCapMs) {
                Lift(now, LoadBusy() ? "the menu's timeout (60 s after its load was queued; the load still running)"
                                     : "the menu's timeout (60 s after its load was queued)",
                     canFade);
            } else if (queuedAt_ && Since(now, queuedAt_) >= kLoadCapMs) {
                Lift(now, LoadBusy() ? "the cap (120 s after the load was queued; the load still running)"
                                     : "the cap (120 s after the load was queued)",
                     canFade);
            }
        }
        if (LoadBusy()) busyAt_ = now;
        // A menu's load: the first tick its warp is over (seen running, the world up again).
        if (menuLoad_ && menuLoadBusy_ && worldMode_ == 2) {
            if (!loadOverAt_) loadOverAt_ = now;
        } else {
            loadOverAt_ = 0;
        }
        switch (stage_) {
            case Stage::NoSave:
                if (titleAt_ && Since(now, titleAt_) >= kTitleSettleMs) Lift(now, "no save: the title", canFade);
                break;
            case Stage::Hold:
                if (queuedAt_) {
                    To(Stage::Loading, early_ ? "the load is queued at the boot's end (no title)"
                                              : "the load is queued");
                } else if (continueAt_) {
                    To(Stage::Title, "Continue is laid out");
                } else if (titleAt_ && Since(now, titleAt_) >= kNoContinueMs) {
                    Lift(now, "no Continue on the title", canFade);
                }
                break;
            case Stage::Title:
                if (queuedAt_) {
                    To(Stage::Loading, "the load is queued");
                } else if (queueFailed_) {
                    Lift(now, "the load could not be queued", canFade);
                } else if (Since(now, continueAt_) >= kNoQueueMs) {
                    Lift(now, "nothing queued 6 s after Continue", canFade);
                }
                break;
            case Stage::Loading: {
                // A scripted camera counts not while the world-mode byte says the warp runs; the
                // file's limit counts from the queue, or from the last tick the load ran.
                const bool warping = worldMode_ >= 0 && LoadBusy();
                const uint64_t limitFrom = busyAt_ > queuedAt_ ? busyAt_ : queuedAt_;
                const bool gameFadeDone = fadeAlpha >= 0.0f && fadeAlpha < kGameFadeGate;
                if (early_ && !earlyWarpAt_ && Since(now, earlyAt_) >= kEarlyLiftMs) {
                    // Neither the early load's warp nor the title's: never stuck black.
                    Lift(now, "the early load started no warp, and no title came", canFade);
                } else if (scriptedSince_ && !warping && Since(now, scriptedSince_) >= kCutsceneMs) {
                    Lift(now, "a cutscene or dialogue first", canFade);
                } else if (MenuWorldUp(now, gameFadeDone)) {
                    Lift(now, gameFadeDone ? "the menu's load is over: the game shows its own camera (no Jin: a cutscene "
                                             "or its menu), its fade done"
                                           : "the menu's load is over: the game shows its own camera (no Jin: a cutscene "
                                             "or its menu), 3 s after the load",
                         canFade);
                } else if (!LoadBusy() && Since(now, limitFrom) >= settings_.limitMs) {
                    Lift(now, busyAt_ ? "the limit after the load (no ready signal since the load ran)"
                                      : "the limit after the load (the load never started)",
                         canFade);
                } else if (playerAt_ && projection && settings_.start == FadeStart::Image) {
                    // The fade starts with the game's own: his arrival move is seen.
                    readyAt_ = now;
                    readyAlpha_ = fadeAlpha;
                    To(Stage::Settle, "ready: the player image and the projection (start image)");
                } else if (playerAt_ && projection && (gameFadeDone || Since(now, playerAt_) >= kGameFadeWaitMs)) {
                    readyAt_ = now;
                    readyAlpha_ = fadeAlpha;
                    To(Stage::Settle, gameFadeDone
                                          ? "ready: the player image, the projection, the game's fade done"
                                          : "ready: the player image, the projection, 1.5 s since that image");
                }
                break;
            }
            case Stage::Settle:
                if (!ArrivalSettled(now)) {
                    break;  // the arrival's start, or its pose, waited for (never past the cap)
                }
                if (Since(now, readyAt_) >= settings_.settleMs) {
                    if (canFade) {
                        Lift(now, "Jin in control", true);
                    } else if (Since(now, readyAt_) >= settings_.settleMs + kNoFadeWaitMs) {
                        Lift(now, "Jin in control (a cut: the fade's pass is not there)", false);
                    }
                }
                break;
            case Stage::FadeIn:
                if (cut_ || Since(now, fadeAt_) >= settings_.fadeMs) {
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
    const Settings& settings() const { return settings_; }
    bool early() const { return early_; }
    bool earlyFailed() const { return earlyFailed_; }
    uint64_t earlyAt() const { return earlyAt_; }
    uint64_t earlyWarpAt() const { return earlyWarpAt_; }
    bool menuLoad() const { return menuLoad_; }
    uint64_t loadOverAt() const { return loadOverAt_; }
    bool arrivalArmed() const { return arrivalArmed_; }
    bool arrivalTried() const { return arrivalTried_; }
    bool arrivalLaunched() const { return arrivalLaunched_; }

    // The black is held (the quad instead of the game's image): before the fade.
    bool Holding() const {
        return stage_ == Stage::NoSave || stage_ == Stage::Hold || stage_ == Stage::Title ||
               stage_ == Stage::Loading || stage_ == Stage::Settle;
    }
    // How dark the view is (1 black, 0 the game's image).
    float Black(uint64_t now) const {
        if (Holding()) return 1.0f;
        if (stage_ != Stage::FadeIn || cut_) return 0.0f;
        return FadeBlack(static_cast<double>(now) - static_cast<double>(fadeAt_),
                         static_cast<double>(settings_.fadeMs));
    }
    // The HUD's quads (they are not dimmed by the fade): only once it is over.
    bool Hud() const { return stage_ == Stage::Off || stage_ == Stage::Done; }

    // The menu's hand-over (kMenuWorldMs): a menu's load is over, the world up, no Jin yet.
    bool MenuWorldUp(uint64_t now, bool gameFadeDone) const {
        if (!menuLoad_ || !loadOverAt_ || playerAt_) return false;
        return Since(now, loadOverAt_) >= (gameFadeDone ? kMenuWorldMs : kMenuWorldCapMs);
    }

private:
    // The settle may end as far as the arrival goes: not armed; started kArrivalSettleMs ago (he
    // is down by then); refused; or not started kArrivalWaitMs after ready (never stuck).
    bool ArrivalSettled(uint64_t now) const {
        if (!arrivalArmed_) return true;
        if (arrivalTried_) return !arrivalLaunched_ || Since(now, arrivalAt_) >= kArrivalSettleMs;
        return Since(now, readyAt_) >= kArrivalWaitMs;
    }

    // Time since `at` (0 when `at` is later: the game's thread may note a moment after the
    // headset's thread read its clock).
    static uint64_t Since(uint64_t now, uint64_t at) { return now >= at ? now - at : 0; }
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
    bool earlyTried_ = false;   // the early load was tried this launch
    bool early_ = false;        // the load queued is the early one (not yet fallen back)
    bool earlyFailed_ = false;  // the early load fell back to the title
    uint64_t earlyAt_ = 0;
    uint64_t earlyWarpAt_ = 0;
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
    bool arrivalArmed_ = false;
    bool arrivalTried_ = false;
    bool arrivalLaunched_ = false;
    uint64_t arrivalAt_ = 0;
    bool menu_ = false;          // the VR main menu is up
    bool menuLoad_ = false;      // the load was queued by the menu's pick
    bool menuLoadBusy_ = false;  // its warp has shown (the world-mode byte not 2)
    uint64_t loadOverAt_ = 0;    // its warp over, the world up again (0: not yet)
};

// The arrival while it plays (the game's thread, SeamlessArrivalGame.cpp): it ends when the game
// is done with the move (its action gone or being removed), or at kArrivalCapMs, when it is
// stopped. Not started: Idle.
enum class ArrivalStep { Idle, Playing, Ended, Stop };

inline ArrivalStep ArrivalNext(bool launched, bool gone, uint64_t now, uint64_t launchedAt) {
    if (!launched) return ArrivalStep::Idle;
    if (gone) return ArrivalStep::Ended;
    if (now >= launchedAt && now - launchedAt >= kArrivalCapMs) return ArrivalStep::Stop;
    return ArrivalStep::Playing;
}

inline const char* ArrivalName(Arrival a) {
    switch (a) {
        case Arrival::Wake: return "wake";
        case Arrival::None: return "none";
        case Arrival::Key: return "key";
    }
    return "?";
}

}  // namespace tsv::seamless
