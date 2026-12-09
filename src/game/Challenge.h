#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

#include "game/Mushin.h"     // Spacing, Number
#include "game/ThumbRest.h"

// The challenge (2026-12-08, bout 232): what replaced the scripted standoff. Pure logic, no game
// code, tested in tests/challenge_selftest.cpp; ChallengeGame.cpp ties it to the game, and
// docs/CHALLENGE.md is the player's page.
//
// The owner, bout 232: the scripted standoff "was all wrong. I ended up turned around, I couldn't
// pull the sword all the way out. It should just be very natural. We don't need to make it
// scripted. When we hit standoff, just send the enemies toward Jin normally. No cutscene." And:
// "we'll use the Iai Flash. When you do a standoff, any weapon pull does the flash, and you get
// the same kind of slowdown effect after the slash hits. That way you can chain those hits
// together."
//
// So:
//   - The trigger is the thumb-rest gesture (ThumbRest.h): the left grip on the scabbard, the
//     katana in it, the left thumb on the thumb rest for a beat. Nothing of the game's standoff
//     is started (no D-pad up), no camera, no walk-up, no kick, no held Y.
//   - On the challenge, the enemies near Jin in front (`radius`) are alerted the game's way (their
//     encounters' alarm: FortressGame.h RaiseAlarmFor) and come at him and fight as they would.
//   - While it lasts, ANY draw or pull is an Iai Flash: the katana from its scabbard, the tanto
//     from its sheath, an enemy's weapon taken, a weapon force-pulled into the hand, whatever the
//     hand's speed. The flash is Iai rework 2's own cut (`strike own`, RealHit.cpp IaiCut) on the
//     enemy in front within `reach`, one not cut yet in this challenge first.
//   - A cut that lands slows the time x`slow` for `window` (real) seconds: the old standoff
//     chain's beat. Another draw or pull (a sheathe and a draw, or a pull) flashes the next enemy,
//     in the beat or after it: the hits chain, up to `chain`.
//   - It ends when no enemy is near for kQuietMs (the fight is over), after `time` seconds with
//     no flash, once `chain` cuts landed (after the last beat), or on Jin's death, a cutscene or
//     a menu.
namespace tsv::challenge {

inline constexpr const char* kName = "challenge";

// --- Settings (challenge.txt: on with no file, "off" in it turns it off) ----------------------

// Bout 240: the owner did the gesture as the fight began, the Mongols coming from 26 to 38 m
// (the census, 18:52:20-23), and 15 m (the old start's) had nobody: "no challenge" twice. A
// standoff begins at that distance, so 40 m.
inline constexpr float kRadiusDefault = 4000.0f;  // cm: who is alerted
inline constexpr float kRadiusLeast = 300.0f;
inline constexpr float kRadiusMost = 6000.0f;
// The start's look around, for the log when nobody is within `radius`: how near the nearest is.
inline constexpr float kSurveyCm = 6000.0f;
inline constexpr uint64_t kWindowDefaultMs = 1500;  // the old chain's slow beat after a cut
inline constexpr uint64_t kWindowLeastMs = 200;
inline constexpr uint64_t kWindowMostMs = 6000;
inline constexpr float kSlowDefault = 0.2f;  // the old standoff's x0.2
inline constexpr float kSlowLeast = 0.05f;
inline constexpr float kSlowMost = 1.0f;
inline constexpr int kChainDefault = 5;  // the old chain's most
inline constexpr int kChainMost = 20;
inline constexpr uint64_t kTimeDefaultMs = 30000;  // no flash this long: over
inline constexpr uint64_t kTimeLeastMs = 5000;
inline constexpr uint64_t kTimeMostMs = 600000;
inline constexpr float kReachDefault = 250.0f;  // cm: Iai rework 2's reach (Iai.h kReachDefault)
inline constexpr float kReachLeast = 100.0f;
inline constexpr float kReachMost = 400.0f;
// The front: 45 degrees either side of the gaze (Iai.h PickTarget's cone).
inline constexpr float kConeCos = 0.70710678f;

// The first flash (bout 237, the owner: "if you do the standoff and you're supposed to do the
// flash skill, then it should ALWAYS trigger on the first draw ... It should only be harder to do
// in regular combat"). Until a cut has landed in this challenge, a draw or pull takes the nearest
// enemy within `first` (default: the challenge's whole `radius`), 90 degrees either side of the
// gaze first, else the nearest any way at all: never a plain draw while anyone is near.
inline constexpr float kFirstConeCos = 0.0f;
inline constexpr float kFirstLeast = 100.0f;
// The challenge's cuts kill (`sure`, the default): his health and 1 at least, up to this many
// times the weapon's (a brute or a boss with more is heavily hurt, not killed).
inline constexpr float kSureMost = 40.0f;

// The fight is over when no living enemy has been within `radius` this long (real ms), counted
// from kGraceMs after the start (the census may need a moment).
inline constexpr uint64_t kQuietMs = 4000;
inline constexpr uint64_t kGraceMs = 1000;
// A flash's cut is made on the game's thread's next camera update: its answer within this long,
// or the flash is taken as missed.
inline constexpr uint64_t kCutWaitMs = 1000;
// Never longer than this in all, whatever happens.
inline constexpr uint64_t kCapMs = 300000;
inline constexpr int kMostStruck = 32;

struct Settings {
    bool on = true;
    float radius = kRadiusDefault;
    uint64_t windowMs = kWindowDefaultMs;
    float slow = kSlowDefault;
    int chain = kChainDefault;
    uint64_t timeMs = kTimeDefaultMs;
    float reach = kReachDefault;
    bool stick = false;  // "stick": the left stick's touch starts it, not the thumb rest
    float first = kRadiusDefault;  // cm: the first flash's range ("first 15", m); see kFirstConeCos
    bool firstSet = false;         // "first" given (else it follows `radius`)
    bool front = false;  // "front": the start needs an enemy in front (before bout 237: any near)
    bool sure = true;    // the cuts kill (kSureMost); "nokill": Iai's own damage (iai.txt)
};

inline bool operator==(const Settings& a, const Settings& b) {
    return a.on == b.on && a.radius == b.radius && a.windowMs == b.windowMs && a.slow == b.slow &&
           a.chain == b.chain && a.timeMs == b.timeMs && a.reach == b.reach && a.stick == b.stick &&
           a.first == b.first && a.firstSet == b.firstSet && a.front == b.front &&
           a.sure == b.sure;
}

// Words on any line: "off", "radius 15" (m), "window 1.5" (s), "slow 0.2", "chain 5",
// "time 30" (s), "reach 2.5" (m), "stick", "first 15" (m: the first flash's range), "front"
// (the start needs an enemy in front), "nokill" (Iai's damage, not a kill). A number out of range
// leaves the default.
inline Settings Parse(bool exists, const std::string& text) {
    Settings s;
    (void)exists;  // on with no file
    constexpr int kMostWords = 48;
    std::string words[kMostWords];
    int count = 0;
    std::string word;
    for (size_t i = 0; i <= text.size() && count < kMostWords; ++i) {
        const char ch = i < text.size() ? text[i] : ' ';
        if (!mushin::Spacing(ch)) {
            word += ch;
        } else if (!word.empty()) {
            words[count++] = word;
            word.clear();
        }
    }
    for (int i = 0; i < count; ++i) {
        const std::string& w = words[i];
        double v = 0.0;
        const auto number = [&](double least, double most) {
            if (i + 1 >= count || !mushin::Number(words[i + 1], &v)) return false;
            ++i;
            return v >= least && v <= most;
        };
        if (w == "off") {
            s.on = false;
        } else if (w == "on") {
            s.on = true;
        } else if (w == "stick") {
            s.stick = true;
        } else if (w == "front") {
            s.front = true;
        } else if (w == "nokill") {
            s.sure = false;
        } else if (w == "kill") {
            s.sure = true;
        } else if (w == "first") {
            if (number(kFirstLeast / 100.0, kRadiusMost / 100.0)) {
                s.first = static_cast<float>(v * 100.0);
                s.firstSet = true;
            }
        } else if (w == "radius") {
            if (number(kRadiusLeast / 100.0, kRadiusMost / 100.0)) s.radius = static_cast<float>(v * 100.0);
        } else if (w == "window") {
            if (number(kWindowLeastMs / 1000.0, kWindowMostMs / 1000.0)) {
                s.windowMs = static_cast<uint64_t>(v * 1000.0 + 0.5);
            }
        } else if (w == "slow") {
            if (number(kSlowLeast, kSlowMost)) s.slow = static_cast<float>(v);
        } else if (w == "chain") {
            if (number(1.0, kChainMost)) s.chain = static_cast<int>(v + 0.5);
        } else if (w == "time") {
            if (number(kTimeLeastMs / 1000.0, kTimeMostMs / 1000.0)) {
                s.timeMs = static_cast<uint64_t>(v * 1000.0 + 0.5);
            }
        } else if (w == "reach") {
            if (number(kReachLeast / 100.0, kReachMost / 100.0)) s.reach = static_cast<float>(v * 100.0);
        }
    }
    if (!s.firstSet) s.first = s.radius;
    return s;
}

// --- What came into the hand --------------------------------------------------------------

enum class Source : uint8_t { None, Katana, Tanto, Foreign, Pull };

inline const char* SourceName(Source s) {
    switch (s) {
        case Source::None: return "nothing";
        case Source::Katana: return "the katana drawn from its scabbard";
        case Source::Tanto: return "the tanto drawn from its sheath";
        case Source::Foreign: return "an enemy's weapon taken";
        case Source::Pull: return "a weapon pulled into the hand";
    }
    return "?";
}

// --- The target -----------------------------------------------------------------------------

struct Foe {
    uintptr_t who = 0;
    float dx = 0.0f, dy = 0.0f;  // from Jin, cm on the ground
};

inline bool StruckAlready(uintptr_t who, const uintptr_t* struck, int n) {
    for (int i = 0; i < n; ++i) {
        if (struck[i] == who) return true;
    }
    return false;
}

// The enemy for a flash: within `reach` cm and 45 degrees either side of `heading` (radians; any
// way with no heading); the nearest one not struck yet in this challenge, else the nearest. -1
// for none.
inline int PickTarget(const Foe* foes, int n, bool headingKnown, float heading, float reach,
                      const uintptr_t* struck, int nStruck, float* apart = nullptr,
                      float coneCos = kConeCos) {
    const float fx = std::cos(heading), fy = std::sin(heading);
    int best = -1;
    float bestCm = 0.0f;
    bool bestFresh = false;
    for (int i = 0; i < n; ++i) {
        if (!foes[i].who) continue;
        const float cm = std::sqrt(foes[i].dx * foes[i].dx + foes[i].dy * foes[i].dy);
        if (!std::isfinite(cm) || cm > reach) continue;
        if (headingKnown && cm > 1.0f && (foes[i].dx * fx + foes[i].dy * fy) / cm < coneCos) {
            continue;
        }
        const bool fresh = !StruckAlready(foes[i].who, struck, nStruck);
        if (best < 0 || (fresh && !bestFresh) || (fresh == bestFresh && cm < bestCm)) {
            best = i;
            bestCm = cm;
            bestFresh = fresh;
        }
    }
    if (apart && best >= 0) *apart = bestCm;
    return best;
}

// How a flash's enemy was found (the log's).
enum class Pick : uint8_t { None, Chain, FirstFront, FirstAnyWay };

inline const char* PickName(Pick p) {
    switch (p) {
        case Pick::None: return "nobody";
        case Pick::Chain: return "the chain's gates (in reach, 45 deg either side)";
        case Pick::FirstFront: return "the first flash: the nearest within 90 deg either side";
        case Pick::FirstAnyWay: return "the first flash: none in front, the nearest any way";
    }
    return "?";
}

// The flash's enemy, by the challenge's gates: the FIRST flash (no cut landed yet: `first`) takes
// the nearest within `s.first` cm, 90 degrees either side of the gaze, else the nearest any way;
// later ones PickTarget's (`s.reach`, 45 degrees). -1 for none.
inline int PickFlashTarget(bool first, const Foe* foes, int n, bool headingKnown, float heading,
                           const Settings& s, const uintptr_t* struck, int nStruck, float* apart,
                           Pick* how) {
    *how = Pick::None;
    if (!first) {
        const int i = PickTarget(foes, n, headingKnown, heading, s.reach, struck, nStruck, apart);
        if (i >= 0) *how = Pick::Chain;
        return i;
    }
    const float range = s.first > s.reach ? s.first : s.reach;
    int i = PickTarget(foes, n, headingKnown, heading, range, struck, nStruck, apart, kFirstConeCos);
    if (i >= 0) {
        *how = Pick::FirstFront;
        return i;
    }
    i = PickTarget(foes, n, false, heading, range, struck, nStruck, apart);
    if (i >= 0) *how = Pick::FirstAnyWay;
    return i;
}

// The times the weapon's damage of a challenge's cut: `base` (Iai's `damage`), raised so that it
// kills him (his health and 1) with `sure`, up to kSureMost.
inline float CutTimes(bool sure, float plain, float health, float base) {
    if (!sure || !(plain > 0.0f) || !std::isfinite(plain) || !std::isfinite(health)) return base;
    float need = (health + 1.0f) / plain;
    if (need > kSureMost) need = kSureMost;
    return need > base ? need : base;
}

// --- The challenge's life -----------------------------------------------------------------
//   Off    until the thumb-rest gesture (`trigger`) with an enemy near: Started (alert them);
//   Live   a draw or pull with an enemy in reach is a Flash (the strike goes out: Cutting); with
//          none in reach, NoTarget;
//   Cut    the strike's answer: landed, the slow beat for `window` (Landed), the chain counts;
//          not landed, Missed; no answer in kCutWaitMs, Missed too. Back to Live (the beat runs
//          on in Live: a draw in it flashes the next enemy at once);
// It ends (Ended, back to Off) on `abort`, when no enemy is near for kQuietMs, after `time` with
// no flash, once `chain` cuts landed and their last beat is over, or at kCapMs.

enum class Step : uint8_t { Off, Live, Cut };

inline const char* StepName(Step s) {
    switch (s) {
        case Step::Off: return "off";
        case Step::Live: return "live";
        case Step::Cut: return "cutting";
    }
    return "?";
}

enum class Event : uint8_t {
    None,
    Started,   // the gesture: alert the enemies near
    NoFoes,    // the gesture, but no enemy near: nothing started
    Again,     // the gesture while one runs: nothing
    Flash,     // a draw or pull: the cut goes out on `target`
    NoTarget,  // a draw or pull, but no enemy in reach in front: a plain draw
    Busy,      // a draw or pull while the last flash's cut is still out: nothing
    Landed,    // the cut landed: the slow beat (the chain counts)
    Missed,    // the cut did not land (or no answer)
    BeatOver,  // the slow beat is over: the time back to normal
    Ended,     // the challenge is over (End says why)
};

inline const char* EventName(Event e) {
    switch (e) {
        case Event::None: return "none";
        case Event::Started: return "started";
        case Event::NoFoes: return "no enemy near";
        case Event::Again: return "already running";
        case Event::Flash: return "flash";
        case Event::NoTarget: return "no target";
        case Event::Busy: return "busy";
        case Event::Landed: return "landed";
        case Event::Missed: return "missed";
        case Event::BeatOver: return "beat over";
        case Event::Ended: return "ended";
    }
    return "?";
}

enum class End : uint8_t { None, FightOver, Timeout, AllCut, Abort, Off, Cap };

inline const char* EndName(End e) {
    switch (e) {
        case End::None: return "none";
        case End::FightOver: return "no enemy near any more: the fight is over";
        case End::Timeout: return "no flash for `time` seconds";
        case End::AllCut: return "the chain's every cut landed";
        case End::Abort: return "Jin died, a cutscene or a menu";
        case End::Off: return "challenge.txt says off";
        case End::Cap: return "the longest a challenge may run";
    }
    return "?";
}

struct Input {
    uint64_t now = 0;           // real ms
    bool trigger = false;       // the thumb-rest gesture fired this image
    int foesNear = 0;           // living hostile people within `radius`
    bool abort = false;         // Jin dead or downed, a cutscene, a menu
    Source draw = Source::None; // something came into a hand this image
    bool target = false;        // with `draw`: an enemy in reach in front (PickTarget)
    uintptr_t targetWho = 0;
    bool answered = false;      // the cut's answer came (RealHit)
    bool landed = false;        // ... and it landed
};

struct Output {
    Event event = Event::None;
    Event second = Event::None;  // a second event on the same image (BeatOver with a Flash)
    End end = End::None;
    float scale = 1.0f;          // the time scale the challenge wants now
    bool flash = false;          // send the cut on `target` now
    uintptr_t target = 0;
    int chain = 0;               // cuts landed so far
};

class Run {
public:
    Output Update(const Input& in, const Settings& s) {
        Output out;
        if (step_ == Step::Off) {
            if (in.trigger && s.on) {
                if (in.foesNear <= 0) {
                    out.event = Event::NoFoes;
                } else {
                    step_ = Step::Live;
                    startAt_ = lastAt_ = nearAt_ = in.now;
                    chain_ = 0;
                    nStruck_ = 0;
                    slowUntil_ = 0;
                    out.event = Event::Started;
                }
            }
            out.chain = chain_;
            return out;
        }
        // Running.
        End end = End::None;
        if (!s.on) {
            end = End::Off;
        } else if (in.abort) {
            end = End::Abort;
        } else if (in.now - startAt_ >= kCapMs) {
            end = End::Cap;
        }
        if (in.foesNear > 0 || in.now - startAt_ < kGraceMs) {
            nearAt_ = in.now;
        }
        if (end == End::None && step_ == Step::Cut) {
            if (in.answered) {
                if (in.landed) {
                    ++chain_;
                    slowUntil_ = in.now + s.windowMs;
                    out.event = Event::Landed;
                } else {
                    out.event = Event::Missed;
                }
                step_ = Step::Live;
            } else if (in.now - cutAt_ >= kCutWaitMs) {
                out.event = Event::Missed;
                step_ = Step::Live;
            } else if (in.draw != Source::None) {
                out.event = Event::Busy;
            }
        } else if (end == End::None) {
            if (in.trigger) {
                out.event = Event::Again;
            }
            if (in.draw != Source::None) {
                if (chain_ >= s.chain) {
                    out.event = Event::NoTarget;  // the chain is full: a plain draw
                } else if (in.target && in.targetWho) {
                    step_ = Step::Cut;
                    cutAt_ = lastAt_ = in.now;
                    out.event = Event::Flash;
                    out.flash = true;
                    out.target = in.targetWho;
                    if (nStruck_ < kMostStruck && !StruckAlready(in.targetWho, struck_, nStruck_)) {
                        struck_[nStruck_++] = in.targetWho;
                    }
                } else {
                    out.event = Event::NoTarget;
                }
            }
        }
        // The beat's end, told once.
        if (beatWas_ && !Slowed(in.now) && out.event != Event::Landed) {
            (out.event == Event::None ? out.event : out.second) = Event::BeatOver;
        }
        beatWas_ = Slowed(in.now);
        if (end == End::None && step_ == Step::Live && !Slowed(in.now)) {
            if (in.now - nearAt_ >= kQuietMs) {
                end = End::FightOver;
            } else if (chain_ >= s.chain) {
                end = End::AllCut;
            } else if (in.now - lastAt_ >= s.timeMs) {
                end = End::Timeout;
            }
        }
        if (end != End::None) {
            (out.event == Event::None ? out.event : out.second) = Event::Ended;
            out.end = end;
            step_ = Step::Off;
            slowUntil_ = 0;
            beatWas_ = false;
            out.flash = false;
        }
        out.scale = step_ != Step::Off && Slowed(in.now) ? s.slow : 1.0f;
        out.chain = chain_;
        return out;
    }

    Step step() const { return step_; }
    // No cut has landed yet in this challenge: a draw is the FIRST flash (PickFlashTarget).
    bool First() const { return step_ != Step::Off && chain_ == 0; }
    bool active() const { return step_ != Step::Off; }
    bool Slowed(uint64_t now) const { return step_ != Step::Off && slowUntil_ && now < slowUntil_; }
    int chain() const { return chain_; }
    uint64_t startAt() const { return startAt_; }
    const uintptr_t* struck() const { return struck_; }
    int struckCount() const { return nStruck_; }

private:
    Step step_ = Step::Off;
    uint64_t startAt_ = 0;
    uint64_t lastAt_ = 0;   // the start or the last flash: `time` counts from it
    uint64_t nearAt_ = 0;   // an enemy was last near
    uint64_t cutAt_ = 0;
    uint64_t slowUntil_ = 0;
    bool beatWas_ = false;
    int chain_ = 0;
    uintptr_t struck_[kMostStruck] = {};
    int nStruck_ = 0;
};

}  // namespace tsv::challenge
