#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

// The body bridge (creator.txt `body_live`; docs/SAMURAI-CREATOR-RESEARCH.md 13). The owner,
// 2026-12-18: "We need to code a bridge between the vrik bodies so we can swap man and woman
// samurai whenever".
//
// What the game allows [static, build v1053.9.1110.1020, research 13.1]: the hero's model is picked
// (+0x79C140) only when the hero is made (+0x707280, through a warp's SpawnHero state); no code
// gives a living pawn another model. So the swap is a new hero: the game's own respawn, the one a
// death makes (bouts 395, 397, 398: the fail screen, the game's load of auto.sav, the model pick,
// a new hero in about 2 s), without the death. The bridge:
//   1. waits until the swap is safe: the samurai in play (no menu, no cutscene, not riding, not
//      down, no aware foe near, nothing placing the samurai) for kCalmMs;
//   2. asks the game for its autosave (AutoSaveGameState's own call) and waits for auto.sav to be
//      written after the ask (none in kSaveWaitMs: REFUSED, nothing loaded: an older auto.sav
//      would take play back);
//   3. waits until the creator kept the look (with the body chosen) beside that auto.sav, so the
//      load brings the same look back;
//   4. queues the game's own load of auto.sav (the title's Continue, the pause menu's Load);
//   5. waits for a new hero wearing the body chosen (kLoadWaitMs), then puts the samurai back where
//      it stood if the save's place is more than kPlaceBackCm away (PlaceJin).
// One try per choice: a try that does not end in the body chosen stops until the next click.
// Pure (no game, no Windows): samurai_creator_selftest drives it.
namespace tsv::bodybridge {

inline constexpr uint64_t kCalmMs = 2000;       // the samurai safe this long before the save
inline constexpr uint64_t kSaveWaitMs = 6000;   // auto.sav written within this after the ask
inline constexpr uint64_t kKeepWaitMs = 4000;   // the creator's record of it within this
inline constexpr uint64_t kLoadWaitMs = 30000;  // a new hero in the body chosen within this
inline constexpr uint64_t kWaitLogMs = 10000;   // a waiting line this often
inline constexpr float kPlaceBackCm = 200.0f;   // the new hero this far from the old spot: put back

enum class Phase { Off, Idle, Waiting, Saving, Keeping, Loading, Stopped };

inline const char* PhaseName(Phase p) {
    switch (p) {
        case Phase::Off: return "off";
        case Phase::Idle: return "idle";
        case Phase::Waiting: return "waiting";
        case Phase::Saving: return "saving";
        case Phase::Keeping: return "keeping the look";
        case Phase::Loading: return "loading";
        default: return "stopped";
    }
}

// What the game side reads each image (the game's thread).
struct In {
    uint64_t now = 0;
    bool live = false;       // creator.txt `body_live`
    bool wantHer = false;    // the body chosen (the Body row, else creator.txt `body`)
    bool wornKnown = false;  // the model of the hero object now (`hero`) has been read
    bool wornHer = false;    // that model is the heroine's
    bool herReady = true;    // with wantHer: her model loaded and her rig can be mapped
    const char* herWhy = "";  // why not
    uintptr_t hero = 0;      // the hero object now (0: not known)
    float at[3] = {};        // his feet (cm), with `atKnown`
    float yawDeg = 0.0f;
    bool atKnown = false;
    // What keeps the swap waiting.
    bool play = false;       // an image of play (not a menu image, not a cutscene)
    bool vrMenu = false;     // the mod's VR menu is shown (the Samurai page: the swap after it closes)
    bool gameMenu = false;   // a game menu screen is up
    bool mounted = false;
    bool down = false;       // downed or dead
    bool fight = false;      // an aware foe near
    bool placing = false;    // PlaceJin is moving the samurai
    // Progress (the game side's counters).
    bool saveWatched = true;  // the game's save writes are seen (equipment's slot feed hooked)
    uint32_t autoWrites = 0;  // auto.sav writes seen so far (the slot feed)
    bool kept = false;        // the creator's record of auto.sav is the look now
};

enum class Act { None, AskSave, QueueLoad, PlaceBack };

struct Out {
    Act act = Act::None;
    std::string line;  // one log line when something happened ("": nothing to say)
    float placeAt[3] = {};
    float placeYawDeg = 0.0f;
};

// The first reason the swap must wait, or nullptr when it may go.
inline const char* WaitReason(const In& in) {
    if (!in.hero) return "the samurai is not known (a load?)";
    if (!in.play) return "not in play (a menu image, a cutscene or a load)";
    if (in.vrMenu) return "the VR menu is open (the swap comes when it closes)";
    if (in.gameMenu) return "a game menu is up";
    if (in.down) return "the samurai is down or dead";
    if (in.mounted) return "the samurai rides (get down first)";
    if (in.fight) return "a foe near is aware of the samurai (a fight)";
    if (in.placing) return "the samurai is being placed";
    if (!in.saveWatched) return "the game's save writes are not watched (equipment's save hooks are not in)";
    return nullptr;
}

inline const char* BodyWord(bool her) { return her ? "Woman" : "Man"; }

class Bridge {
public:
    Phase phase() const { return phase_; }

    // The game's thread, each image. A request (Out::act) is to be carried out at once; the game
    // side calls Done(ok, why) with its result (AskSave, QueueLoad) before the next Tick.
    Out Tick(const In& in) {
        Out o;
        if (!in.live) {
            if (phase_ != Phase::Off) {
                o.line = std::string("off (creator.txt has no `body_live`): the body chosen comes at the next load "
                                     "or death") + (phase_ == Phase::Loading ? "; a load already queued goes on" : "");
            }
            phase_ = Phase::Off;
            return o;
        }
        if (phase_ == Phase::Off) phase_ = Phase::Idle;
        const bool differs = in.wornKnown && in.wantHer != in.wornHer;
        // A new choice (a click) ends a stop or a wait for the old one.
        if (in.wantHer != lastWant_) {
            lastWant_ = in.wantHer;
            if (phase_ == Phase::Stopped || phase_ == Phase::Waiting) phase_ = Phase::Idle;
        }
        switch (phase_) {
            case Phase::Idle:
                if (!differs) return o;
                phase_ = Phase::Waiting;
                waitSince_ = in.now;
                calmSince_ = 0;
                said_ = nullptr;
                saidAt_ = 0;
                o.line = std::string("the ") + BodyWord(in.wantHer) + " chosen, the " + BodyWord(in.wornHer) +
                         " worn: the swap waits for a calm moment (the game's own respawn: an autosave, then its "
                         "load of auto.sav)";
                return o;
            case Phase::Waiting: {
                if (in.wornKnown && !differs) {
                    phase_ = Phase::Idle;
                    o.line = "the body chosen is worn now (the game's own load or death gave it): nothing to do";
                    return o;
                }
                // Her model not loaded or her rig not mappable yet (his rig is read at his first pose):
                // a wait too, never a swap the model pick would refuse.
                const char* why = !in.wornKnown                 ? "the model worn not read yet (a load?)"
                                  : in.wantHer && !in.herReady ? (in.herWhy && *in.herWhy ? in.herWhy
                                                                                          : "the Woman's body not ready")
                                                               : WaitReason(in);
                if (why) {
                    calmSince_ = 0;
                    if (why != said_ || in.now - saidAt_ >= kWaitLogMs) {
                        char b[200];
                        std::snprintf(b, sizeof(b), "waits %.0f s: %s", (in.now - waitSince_) / 1000.0, why);
                        o.line = b;
                        said_ = why;
                        saidAt_ = in.now;
                    }
                    return o;
                }
                if (!calmSince_) calmSince_ = in.now ? in.now : 1;
                if (in.now - calmSince_ < kCalmMs) return o;
                phase_ = Phase::Saving;
                stepAt_ = in.now;
                writesAtAsk_ = in.autoWrites;
                oldHero_ = in.hero;
                hasSpot_ = in.atKnown;
                for (int i = 0; i < 3; ++i) spot_[i] = in.at[i];
                spotYaw_ = in.yawDeg;
                o.act = Act::AskSave;
                char b[220];
                std::snprintf(b, sizeof(b),
                              "SWAP to the %s: calm %.1f s; the game's autosave asked (the samurai at %.0f %.0f %.0f, "
                              "facing %.0f deg)",
                              BodyWord(in.wantHer), kCalmMs / 1000.0, in.at[0], in.at[1], in.at[2], in.yawDeg);
                o.line = b;
                return o;
            }
            case Phase::Saving:
                if (in.autoWrites != writesAtAsk_) {
                    phase_ = Phase::Keeping;
                    stepAt_ = in.now;
                    o.line = "auto.sav written after the ask: waiting for the look to be kept beside it";
                    return o;
                }
                if (in.now - stepAt_ >= kSaveWaitMs) {
                    phase_ = Phase::Stopped;
                    char b[220];
                    std::snprintf(b, sizeof(b),
                                  "REFUSED: the game did not write auto.sav in %.0f s (it may not allow a save here): "
                                  "nothing loaded; the body at the next load or death, or click the Body row again",
                                  kSaveWaitMs / 1000.0);
                    o.line = b;
                }
                return o;
            case Phase::Keeping:
                if (in.kept) {
                    phase_ = Phase::Loading;
                    stepAt_ = in.now;
                    o.act = Act::QueueLoad;
                    o.line = "the look is kept with auto.sav: the game's own load of auto.sav queued (the screen "
                             "goes dark for a moment)";
                    return o;
                }
                if (in.now - stepAt_ >= kKeepWaitMs) {
                    phase_ = Phase::Stopped;
                    o.line = "REFUSED: the look was not kept with auto.sav in time (the creator's slot record): "
                             "nothing loaded; click the Body row again";
                }
                return o;
            case Phase::Loading:
                if (in.hero && in.hero != oldHero_ && in.wornKnown && in.wornHer == in.wantHer) {
                    phase_ = Phase::Idle;
                    char b[240];
                    std::snprintf(b, sizeof(b), "SWAPPED: the %s worn after %.1f s (a new hero, the game's respawn)",
                                  BodyWord(in.wornHer), (in.now - stepAt_) / 1000.0);
                    o.line = b;
                    if (hasSpot_ && in.atKnown) {
                        const float dx = in.at[0] - spot_[0], dy = in.at[1] - spot_[1], dz = in.at[2] - spot_[2];
                        const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
                        char c[160];
                        if (d > kPlaceBackCm) {
                            o.act = Act::PlaceBack;
                            for (int i = 0; i < 3; ++i) o.placeAt[i] = spot_[i];
                            o.placeYawDeg = spotYaw_;
                            std::snprintf(c, sizeof(c), "; the save's place is %.1f m from where the samurai stood: put "
                                          "back there", d / 100.0f);
                        } else {
                            std::snprintf(c, sizeof(c), "; %.1f m from where the samurai stood (kept)", d / 100.0f);
                        }
                        o.line += c;
                    }
                    return o;
                }
                if (in.hero && in.hero != oldHero_ && in.wornKnown && in.wornHer != in.wantHer) {
                    phase_ = Phase::Stopped;
                    o.line = std::string("REFUSED after the load: a new hero, but the ") + BodyWord(in.wornHer) +
                             " again (the model pick refused: see the creator's BODY lines); click the Body row to "
                             "try once more";
                    return o;
                }
                if (in.now - stepAt_ >= kLoadWaitMs) {
                    phase_ = Phase::Stopped;
                    char b[200];
                    std::snprintf(b, sizeof(b), "REFUSED: no new hero in the body chosen %.0f s after the load was "
                                  "queued; click the Body row to try once more", kLoadWaitMs / 1000.0);
                    o.line = b;
                }
                return o;
            default:
                return o;
        }
    }

    // The game side's result of AskSave or QueueLoad (`why` when it failed).
    std::string Done(bool ok, const std::string& why) {
        if (ok) return "";
        const Phase was = phase_;
        phase_ = Phase::Stopped;
        return std::string("REFUSED: ") + (was == Phase::Loading ? "the game's load of auto.sav" : "the game's autosave") +
               " could not be asked (" + why + "): nothing loaded; click the Body row to try once more";
    }

private:
    Phase phase_ = Phase::Off;
    bool lastWant_ = false;
    uint64_t waitSince_ = 0, calmSince_ = 0, stepAt_ = 0, saidAt_ = 0;
    const char* said_ = nullptr;
    uint32_t writesAtAsk_ = 0;
    uintptr_t oldHero_ = 0;
    bool hasSpot_ = false;
    float spot_[3] = {};
    float spotYaw_ = 0.0f;
};

}  // namespace tsv::bodybridge
