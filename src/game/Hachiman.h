#pragma once

#include <cmath>
#include <cstdint>

// Hachiman's Fury (docs/JUTSU.md 2.2 spell 5, 2026-12-09): the Legends Samurai's ultimate as a
// hand-sign spell. The sign: both hands tipped back, then both forward (`L-90R-90 L+90R+90`).
// It costs 3 Resolve (Jutsu.h, paid once when the chain begins) and cools down 60 s.
//
// Two paths, chosen when it is cast (RealHit.cpp HachimanStep, the camera update):
//   - Flurry: the game's own story-mode flurry (gear kind `UltimateFlurrySinglePlayer`
//     [static, LEGENDS-GEAR.md]), asked of Jin's katana by its ability key through the ask
//     +0x873320 (reason 123 then 117, as Mushin's dive), at the nearest enemy. Only when
//     jutsu.txt names the key (`key hachiman <hex>`), that key is among the katana's ability
//     rows ([katana+0x28]+0x350, 0xE0 each), and the game says yes. Its key is not known yet:
//     the probe logs every row key of Jin's katana once a session, read only.
//   - Dashes (the default): Mushin's own dash-cut (RealHit.cpp OwnDash: Jin pulled to him, the
//     mod's own hit as he arrives, through his guard, at Mushin's damage), chained through up to
//     kMostCuts enemies: the nearest to Jin first, then each time the nearest to the last one.
//     A cut whose target is already down is skipped; the chain ends when none is left.
//
// Mushin's drain: the chain's cuts are not Mushin's draw-cuts. They never hand a strike to
// Mushin (mushin::NoteStrike), so a focus that runs meanwhile charges no `swing` Resolve for
// them: the 3 Resolve here are the only charge (the "no double charge" rule).
//
// Pure: tests/jutsu_selftest.cpp.
namespace tsv::jutsu::hachiman {

inline constexpr const char* kName = "hachiman";
inline constexpr int kMostCuts = 3;
// An empowered cast (Jutsu.h PowerOf, two hands): up to this many; the arrays are this big.
inline constexpr int kMostCutsEmpowered = 5;
inline constexpr float kReachCm = 800.0f;     // the first from Jin, each next from the last
inline constexpr uint64_t kAskFreshMs = 1000;  // a cast not seen by the camera update by then
inline constexpr uint64_t kGapMs = 120;        // between one cut's end and the next dash
inline constexpr uint64_t kCutMostMs = 1500;   // one cut's dash at most (OwnDash misses by 0.65 s)
inline constexpr uint64_t kChainMostMs = 6000;

// --- The path ---------------------------------------------------------------------------------

enum class Path : uint8_t { Dashes, Flurry };

inline const char* PathName(Path p) {
    return p == Path::Flurry ? "the game's flurry (UltimateFlurrySinglePlayer, by its key)"
                             : "Mushin's dash-cut chain (the mod's own dash and hit)";
}

// Whether the game's flurry is asked first. `key`: jutsu.txt's (0 none); `inRows`: the key is
// one of Jin's katana's ability rows; `askReady`: the ask's code was as expected.
inline bool TryFlurry(uint64_t key, bool inRows, bool askReady) {
    return key != 0 && inRows && askReady;
}

// --- The plan ---------------------------------------------------------------------------------

struct Foe {
    float dx = 0.0f, dy = 0.0f;  // from Jin, cm on the flat
    bool ok = false;             // alive, strikable, not an ally, dashable (its height)
};

inline float Flat(float ax, float ay, float bx, float by) {
    return std::sqrt((ax - bx) * (ax - bx) + (ay - by) * (ay - by));
}

// Up to kMostCuts of `foes` in the chain's order (indices into `foes`): the nearest to Jin within
// kReachCm first, then the nearest to the last one within kReachCm of it, each once. Returns the
// count (0: nothing to strike, the spell is refused and its cooldown given back).
inline int Plan(const Foe* foes, int n, int* order, int most = kMostCuts) {
    if (most < 1) most = 1;
    if (most > kMostCutsEmpowered) most = kMostCutsEmpowered;
    int count = 0;
    float fromX = 0.0f, fromY = 0.0f;
    bool used[64] = {};
    if (n > 64) n = 64;
    while (count < most) {
        int best = -1;
        float bestCm = kReachCm;
        for (int i = 0; i < n; ++i) {
            if (used[i] || !foes[i].ok) continue;
            if (!std::isfinite(foes[i].dx) || !std::isfinite(foes[i].dy)) continue;
            const float cm = Flat(foes[i].dx, foes[i].dy, fromX, fromY);
            if (cm < bestCm || (best < 0 && cm <= bestCm)) {  // ties: the first
                bestCm = cm;
                best = i;
            }
        }
        if (best < 0) break;
        used[best] = true;
        order[count++] = best;
        fromX = foes[best].dx;
        fromY = foes[best].dy;
    }
    return count;
}

// --- The chain --------------------------------------------------------------------------------

struct StepIn {
    uint64_t now = 0;
    bool dashLive = false;          // the current cut's dash still runs (OwnDash)
    bool dashOurs = true;           // ... and it is still this chain's (not Mushin's own since)
    bool strikable[kMostCutsEmpowered] = {}; // each planned target, now
};

enum class Act : uint8_t {
    Wait,      // nothing to do this image
    Cut,       // start the dash at `cut`
    Skip,      // `cut` was down already: skipped (and the next is looked at next image)
    Done,      // every planned cut went
    TimedOut,  // the chain's time is over
    Taken,     // the dash was taken by something else (Mushin's own)
};

struct StepOut {
    Act act = Act::Wait;
    int cut = -1;
    bool letGo = false;  // the current dash is to be let go (its time is over)
};

class Chain {
public:
    void Start(int cuts, uint64_t now) {
        *this = Chain();
        cuts_ = cuts < 0 ? 0 : cuts > kMostCutsEmpowered ? kMostCutsEmpowered : cuts;
        startAt_ = now;
        live_ = cuts_ > 0;
    }
    bool live() const { return live_; }
    int cuts() const { return cuts_; }
    int made() const { return made_; }
    int skipped() const { return skipped_; }

    StepOut Step(const StepIn& in) {
        StepOut out;
        if (!live_) return out;
        // kChainMostMs for three cuts; an empowered chain's more cuts get as much more.
        const uint64_t most = cuts_ > kMostCuts ? kChainMostMs * static_cast<uint64_t>(cuts_) / kMostCuts
                                                : kChainMostMs;
        if (in.now >= startAt_ && in.now - startAt_ > most) {
            live_ = false;
            out.act = Act::TimedOut;
            out.letGo = dashing_;
            return out;
        }
        if (dashing_) {
            if (in.dashLive && !in.dashOurs) {
                live_ = false;
                out.act = Act::Taken;
                return out;
            }
            if (in.dashLive) {
                if (in.now >= cutAt_ && in.now - cutAt_ > kCutMostMs) {
                    out.letGo = true;  // and on as if it ended
                } else {
                    return out;
                }
            }
            dashing_ = false;
            endedAt_ = in.now;
        }
        if (next_ >= cuts_) {
            live_ = false;
            out.act = Act::Done;
            return out;
        }
        if (next_ > 0 && in.now < endedAt_ + kGapMs) return out;
        const int i = next_++;
        out.cut = i;
        if (!in.strikable[i]) {
            ++skipped_;
            out.act = Act::Skip;  // the next image looks at the next (or says Done)
            return out;
        }
        ++made_;
        dashing_ = true;
        cutAt_ = in.now;
        out.act = Act::Cut;
        return out;
    }

    void Stop() { live_ = false; }

private:
    int cuts_ = 0;
    int next_ = 0;
    int made_ = 0;
    int skipped_ = 0;
    bool live_ = false;
    bool dashing_ = false;
    uint64_t startAt_ = 0;
    uint64_t cutAt_ = 0;
    uint64_t endedAt_ = 0;
};

// The cut's pulse: a rising train (the design's "rising pulse train, a hard pulse per cut").
inline float CutPulse(int cut) {
    const float p = 0.7f + 0.15f * static_cast<float>(cut);
    return p > 1.0f ? 1.0f : p;
}

}  // namespace tsv::jutsu::hachiman
