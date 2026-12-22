#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

// The body bridge (creator.txt `body_live`; docs/SAMURAI-CREATOR-RESEARCH.md 13, docs/FEMALE-SAMURAI.md
// 8): one choice on the Samurai page (Man or Woman) carried out as one transaction. The owner,
// 2026-12-18: "We need to code a bridge between the vrik bodies so we can swap man and woman samurai
// whenever".
//
// What the game allows [static, build v1053.9.1110.1020, research 13.1]: the hero's model is picked
// (+0x79C140) only when the hero is made (+0x707280, through a warp's SpawnHero state); no code
// gives a living pawn another model. So the swap is a new hero: the game's own respawn, the one a
// death makes, without the death. The bridge:
//   1. ASKED. Waits until the swap is safe: the samurai in play (no menu, no cutscene, not riding, not
//      down, no aware foe near, nothing placing the samurai). A click on the page closes the menu by
//      itself after kCloseAfterMs (time to click back), so nothing more is asked of the player.
//   2. LOADING. Asks the game for its autosave and waits for auto.sav to be written after the ask,
//      then for the creator to keep the look beside it, then queues the game's own load of auto.sav.
//   3. APPLIED. A new hero wears the body chosen: put back where the samurai stood if the save's place
//      is far, and the Samurai page opened again if the click closed it.
//   4. HELD. It could not be done now: why, for the page (StatusLine); a load or a death gives the body
//      anyway (the model pick), and another click tries again.
//
// Why a menu that opens in between is no failure (2026-12-22, from the logs of 2026-12-18): in bouts
// 403, 406, 407 and 409 the autosave was asked half a second before the Samurai page opened; the
// menu's pause (time x0.01) kept the game from writing it, the 6 s ran out, and the swap was REFUSED
// for good: "REFUSED: the game did not write auto.sav in 6 s". The player saw "Body: Woman" on the Man
// until the row was clicked twice (403, 407, 409), or for the whole session (406). Now anything that
// interrupts the save puts the swap back to waiting, and it is asked again when play goes on.
//
// Pure (no game, no Windows): body_bridge_selftest and samurai_creator_selftest drive it.
namespace tsv::bodybridge {

inline constexpr uint64_t kCalmMs = 2000;       // the samurai safe this long before the save
inline constexpr uint64_t kClickCalmMs = 600;   // the same just after a click (the menu held the world)
inline constexpr uint64_t kClickFreshMs = 10000;  // "just after a click"
inline constexpr uint64_t kCloseAfterMs = 1200;  // the page stays this long after the last click
inline constexpr uint64_t kSaveWaitMs = 3000;   // auto.sav written within this (the logs: 27 to 59 ms)
inline constexpr uint64_t kKeepWaitMs = 4000;   // the creator's record of it within this
inline constexpr uint64_t kLoadWaitMs = 30000;  // a new hero in the body chosen within this
inline constexpr uint64_t kRetryMs = 2000;      // a save not written: asked again after this
inline constexpr int kMostTries = 2;            // saves asked before the swap is held
inline constexpr uint64_t kReopenMs = 1200;     // the new hero in play this long before the page opens again
inline constexpr uint64_t kReopenWaitMs = 15000;  // no calm for the page in this time: left closed
inline constexpr uint64_t kBusyMs = 20000;      // the spirit start waits this long at most (Busy)
inline constexpr uint64_t kWaitLogMs = 10000;   // a waiting line this often
inline constexpr float kPlaceBackCm = 200.0f;   // the new hero this far from the old spot: put back

enum class Phase : uint8_t { Off, Idle, Waiting, Saving, Keeping, Loading, Settling, Held };

inline const char* PhaseName(Phase p) {
    switch (p) {
        case Phase::Off: return "off";
        case Phase::Idle: return "idle";
        case Phase::Waiting: return "waiting";
        case Phase::Saving: return "saving";
        case Phase::Keeping: return "keeping the look";
        case Phase::Loading: return "loading";
        case Phase::Settling: return "settling";
        default: return "held";
    }
}

// What the swap waits for (Waiting).
enum class Wait : uint8_t {
    None, NotKnown, NotRead, NotReady, NotInPlay, GameMenu, Down, Rides, Fight, Placing, NotWatched, Retry, VrMenu
};
// Why it could not be done (Held).
enum class Fail : uint8_t { None, NoBody, NoSave, NotKept, NoLoad, OldBody };

// What the game side reads each image (the game's thread).
struct In {
    uint64_t now = 0;
    bool live = false;       // creator.txt `body_live`
    bool wantHer = false;    // the body chosen (the Body row, else creator.txt `body`)
    uint32_t clicks = 0;     // Body row clicks so far (read BEFORE `wantHer`, written after it)
    bool wornKnown = false;  // the model of the hero object now (`hero`) has been read
    bool wornHer = false;    // that model is the heroine's
    bool herReady = true;    // with wantHer: her model loaded and her rig can be mapped
    bool herNever = false;   // with wantHer: never in this run (the model pick is not hooked)
    const char* herWhy = "";  // why not
    uintptr_t hero = 0;      // the hero object now (0: not known)
    float at[3] = {};        // his feet (cm), with `atKnown`
    float yawDeg = 0.0f;
    bool atKnown = false;
    // What keeps the swap waiting.
    bool play = false;       // an image of play (not a menu image, not a cutscene)
    bool vrMenu = false;     // the mod's VR menu is shown (the Samurai page)
    bool gameMenu = false;   // a game menu screen is up
    bool mounted = false;
    bool down = false;       // downed or dead
    bool fight = false;      // an aware foe near
    bool placing = false;    // PlaceJin is moving the samurai
    // Progress (the game side's counters).
    bool saveWatched = true;  // the game's save writes are seen (equipment's slot feed hooked)
    uint32_t autoWrites = 0;  // auto.sav writes seen so far (the slot feed)
    bool kept = false;        // the creator's record of auto.sav is the look now
    bool otherSlot = false;   // the last slot the game read is not auto.sav (the player loaded another save)
};

enum class Act : uint8_t { None, AskSave, QueueLoad, PlaceBack, CloseMenu, OpenPage };

struct Out {
    Act act = Act::None;
    std::string line;  // one log line when something happened ("": nothing to say)
    float placeAt[3] = {};
    float placeYawDeg = 0.0f;
};

// The first reason the swap must wait. The VR menu last: the page shows what else is in the way
// while it is open, and the menu is closed by itself only when nothing else is.
inline Wait WaitReason(const In& in) {
    if (!in.hero) return Wait::NotKnown;
    if (!in.wornKnown) return Wait::NotRead;
    if (in.wantHer && !in.wornHer && !in.herReady) return Wait::NotReady;
    if (!in.play) return Wait::NotInPlay;
    if (in.gameMenu) return Wait::GameMenu;
    if (in.down) return Wait::Down;
    if (in.mounted) return Wait::Rides;
    if (in.fight) return Wait::Fight;
    if (in.placing) return Wait::Placing;
    if (!in.saveWatched) return Wait::NotWatched;
    if (in.vrMenu) return Wait::VrMenu;
    return Wait::None;
}

// For the log.
inline const char* WaitText(Wait w, const In& in) {
    switch (w) {
        case Wait::NotKnown: return "the samurai is not known (a load?)";
        case Wait::NotRead: return "the model worn not read yet (a load?)";
        case Wait::NotReady: return in.herWhy && *in.herWhy ? in.herWhy : "the Woman's body not ready";
        case Wait::NotInPlay: return "not in play (a menu image, a cutscene or a load)";
        case Wait::GameMenu: return "a game menu is up";
        case Wait::Down: return "the samurai is down or dead";
        case Wait::Rides: return "the samurai rides (get down first)";
        case Wait::Fight: return "a foe near is aware of the samurai (a fight)";
        case Wait::Placing: return "the samurai is being placed";
        case Wait::NotWatched: return "the game's save writes are not watched (equipment's save hooks are not in)";
        case Wait::Retry: return "a moment before the save is asked again";
        case Wait::VrMenu: return "the VR menu is open (the swap comes when it closes)";
        default: return "nothing";
    }
}

inline const char* BodyWord(bool her) { return her ? "Woman" : "Man"; }

// Where the transaction is, for the page.
struct Status {
    Phase phase = Phase::Off;
    Wait wait = Wait::None;
    Fail fail = Fail::None;
    bool closing = false;  // the menu is about to close by itself
};

// The page's line while the body chosen is not worn, or "" (worn, or nothing asked). Plain words,
// within the side page's 48 letters; gender-neutral but for the choice itself.
inline std::string StatusLine(bool her, const Status& s) {
    const char* say = "";
    switch (s.phase) {
        case Phase::Off: say = "from the next load or death."; break;
        case Phase::Idle: return "";
        case Phase::Waiting:
            switch (s.wait) {
                case Wait::NotReady: say = "the game is still loading that body."; break;
                case Wait::Down: say = "once you are back on your feet."; break;
                case Wait::Rides: say = "once you are off the horse."; break;
                case Wait::Fight: say = "once the fight is over."; break;
                case Wait::NotWatched: say = "from the next load or death."; break;
                case Wait::GameMenu: say = "when this menu closes."; break;
                case Wait::VrMenu: say = s.closing ? "a moment of dark, then back here." : "when this menu closes."; break;
                default: say = "in a moment."; break;
            }
            break;
        case Phase::Held:
            switch (s.fail) {
                case Fail::NoBody: say = "not in this version of the game."; break;
                case Fail::NoSave: say = "can't save here. At the next load."; break;
                case Fail::OldBody: say = "the game said no. Click again."; break;
                default: say = "that did not work. Click again."; break;
            }
            break;
        default: say = "changing now."; break;
    }
    return std::string(BodyWord(her)) + ": " + say;
}

class Bridge {
public:
    Phase phase() const { return phase_; }
    Status Now() const {
        Status s;
        s.phase = phase_;
        s.wait = wait_;
        s.fail = fail_;
        s.closing = phase_ == Phase::Waiting && autoClose_;
        return s;
    }

    // A swap just clicked, or under way: "Create your samurai" at the spirit start stays open over it.
    bool Busy() const {
        if (phase_ == Phase::Saving || phase_ == Phase::Keeping || phase_ == Phase::Loading || phase_ == Phase::Settling) {
            return true;
        }
        if (phase_ != Phase::Waiting) return false;
        // Asked by a click, or (a start with the other body worn) already counting its calm.
        return clicked_ ? last_ - clickAt_ < kBusyMs : wait_ == Wait::None && calmSince_ != 0;
    }

    // The game's thread, each image. A request (Out::act) is to be carried out at once; the game
    // side calls Done(ok, why) with its result (AskSave, QueueLoad) before the next Tick.
    Out Tick(const In& in) {
        Out o;
        last_ = in.now;
        hero_ = in.hero;
        if (!in.live) {
            if (phase_ != Phase::Off) {
                o.line = std::string("off (creator.txt `body_live off`): the body chosen comes at the next load or death") +
                         (phase_ == Phase::Loading ? "; a load already queued goes on" : "");
            }
            ToIdle();
            phase_ = Phase::Off;
            seenClicks_ = in.clicks;
            lastWant_ = in.wantHer;
            return o;
        }
        if (phase_ == Phase::Off) phase_ = Phase::Idle;
        const bool differs = in.wornKnown && in.wantHer != in.wornHer;
        const bool clicked = in.clicks != seenClicks_;
        seenClicks_ = in.clicks;
        if (clicked) {
            clicked_ = true;
            clickAt_ = in.now;
            autoClose_ = in.vrMenu;
            reopen_ = false;
        }
        // A new choice ends a stop or a wait for the old one.
        if (clicked || in.wantHer != lastWant_) {
            lastWant_ = in.wantHer;
            tries_ = 0;
            retryAt_ = 0;
            if (phase_ == Phase::Held || phase_ == Phase::Waiting) phase_ = Phase::Idle;
        }
        // Clicked back before anything was loaded: the body worn is the one chosen again.
        if (in.wornKnown && !differs && (phase_ == Phase::Saving || phase_ == Phase::Keeping)) {
            ToIdle();
            o.line = "the body worn is chosen again: nothing loaded";
            return o;
        }
        switch (phase_) {
            case Phase::Idle:
                if (!differs) {
                    if (in.wornKnown) ToIdle();
                    return o;
                }
                phase_ = Phase::Waiting;
                fail_ = Fail::None;
                waitSince_ = in.now;
                calmSince_ = 0;
                said_ = Wait::None;
                saidAt_ = 0;
                wait_ = WaitReason(in);
                o.line = std::string("ASKED: the ") + BodyWord(in.wantHer) + " chosen, the " + BodyWord(in.wornHer) +
                         " worn: the swap waits for a calm moment (the game's own respawn: an autosave, then its "
                         "load of auto.sav)" + (clicked_ ? "" : "; not from a click: a start or a loaded save");
                return o;
            case Phase::Waiting: return Waits(in, differs);
            case Phase::Saving:
            case Phase::Keeping: return Saves(in);
            case Phase::Loading: return Loads(in, differs);
            case Phase::Settling: return Settles(in, differs);
            case Phase::Held:
                if (in.wornKnown && !differs) {
                    ToIdle();
                    o.line = "APPLIED: the body chosen is worn now (the game's own load or death gave it)";
                    return o;
                }
                // The page once more, so the player reads why (StatusLine).
                if (reopen_ && in.play && !in.vrMenu && !in.placing) {
                    reopen_ = false;
                    o.act = Act::OpenPage;
                    return o;
                }
                // A save not allowed there may be allowed after a load; the other failures wait for a
                // click (each try is a dark screen).
                if (fail_ == Fail::NoSave && in.hero && in.wornKnown && in.hero != heldHero_) {
                    phase_ = Phase::Idle;
                    tries_ = 0;
                }
                return o;
            default: return o;
        }
    }

    // The game side's result of AskSave or QueueLoad (`why` when it failed).
    std::string Done(bool ok, const std::string& why) {
        if (ok) return "";
        const bool load = phase_ == Phase::Loading;
        return Failed(load ? Fail::NoLoad : Fail::NoSave,
                      std::string(load ? "the game's load of auto.sav" : "the game's autosave") + " could not be asked (" +
                          why + ")",
                      last_);
    }

private:
    void ToIdle() {
        phase_ = Phase::Idle;
        wait_ = Wait::None;
        fail_ = Fail::None;
        tries_ = 0;
        retryAt_ = 0;
        clicked_ = autoClose_ = reopen_ = false;
    }

    // A try that did not end in the body chosen: again after kRetryMs while tries are left (a save or
    // a load that did not start costs nothing), else held.
    std::string Failed(Fail f, const std::string& what, uint64_t now) {
        const bool again = f != Fail::OldBody && f != Fail::NoBody && tries_ < kMostTries;
        if (again) {
            phase_ = Phase::Waiting;
            calmSince_ = 0;
            said_ = Wait::None;
            retryAt_ = now + kRetryMs;
            wait_ = Wait::Retry;
            char b[80];
            std::snprintf(b, sizeof(b), " (try %d of %d): asked again in %.0f s", tries_, kMostTries,
                          kRetryMs / 1000.0);
            return "NOT YET: " + what + b;
        }
        phase_ = Phase::Held;
        fail_ = f;
        heldHero_ = hero_;
        return "HELD (failed): " + what + "; the body comes at the next load or death, or click the Body row again";
    }

    Out Waits(const In& in, bool differs) {
        Out o;
        if (in.wornKnown && !differs) {
            ToIdle();
            o.line = "APPLIED: the body chosen is worn now (the game's own load or death gave it)";
            return o;
        }
        if (in.wantHer && in.herNever) {
            wait_ = Wait::None;
            o.line = Failed(Fail::NoBody, in.herWhy && *in.herWhy ? in.herWhy : "the Woman's body cannot be given", in.now);
            return o;
        }
        if (!in.vrMenu) autoClose_ = false;  // the player closed the menu: it stays closed after the swap
        Wait w = WaitReason(in);
        if (w == Wait::None && in.now < retryAt_) w = Wait::Retry;
        wait_ = w;
        if (w == Wait::VrMenu && autoClose_ && in.now - clickAt_ >= kCloseAfterMs) {
            autoClose_ = false;
            reopen_ = true;
            o.act = Act::CloseMenu;
            o.line = "the Samurai page closes for the swap, and opens again after it";
            return o;
        }
        if (w != Wait::None) {
            calmSince_ = 0;
            if (w != said_ || in.now - saidAt_ >= kWaitLogMs) {
                char b[200];
                std::snprintf(b, sizeof(b), "waits %.0f s: %s", (in.now - waitSince_) / 1000.0, WaitText(w, in));
                o.line = b;
                said_ = w;
                saidAt_ = in.now;
            }
            return o;
        }
        if (!calmSince_) calmSince_ = in.now ? in.now : 1;
        const uint64_t need = clicked_ && in.now - clickAt_ < kClickFreshMs ? kClickCalmMs : kCalmMs;
        if (in.now - calmSince_ < need) return o;
        phase_ = Phase::Saving;
        ++tries_;
        stepAt_ = in.now;
        writesAtAsk_ = in.autoWrites;
        oldHero_ = in.hero;
        hasSpot_ = in.atKnown;
        for (int i = 0; i < 3; ++i) spot_[i] = in.at[i];
        spotYaw_ = in.yawDeg;
        o.act = Act::AskSave;
        char b[240];
        std::snprintf(b, sizeof(b),
                      "SWAP to the %s (try %d): calm %.1f s; the game's autosave asked (the samurai at %.0f %.0f %.0f, "
                      "facing %.0f deg)",
                      BodyWord(in.wantHer), tries_, need / 1000.0, in.at[0], in.at[1], in.at[2], in.yawDeg);
        o.line = b;
        return o;
    }

    Out Saves(const In& in) {
        Out o;
        const Wait w = in.hero != oldHero_ && in.hero ? Wait::NotRead : WaitReason(in);
        if (w != Wait::None) {
            // A menu, a death, a cutscene, another load: not a failed try. Nothing was loaded.
            phase_ = Phase::Waiting;
            if (tries_ > 0) --tries_;
            calmSince_ = 0;
            wait_ = said_ = w;
            saidAt_ = in.now;
            if (w == Wait::VrMenu) reopen_ = false;  // opened by the player
            o.line = std::string("INTERRUPTED before the load: ") + WaitText(w, in) + ": asked again when it is over";
            return o;
        }
        if (phase_ == Phase::Saving) {
            if (in.autoWrites != writesAtAsk_) {
                phase_ = Phase::Keeping;
                stepAt_ = in.now;
                o.line = "auto.sav written after the ask: waiting for the look to be kept beside it";
            } else if (in.now - stepAt_ >= kSaveWaitMs) {
                char b[120];
                std::snprintf(b, sizeof(b), "the game did not write auto.sav in %.0f s (it may not allow a save here)",
                              kSaveWaitMs / 1000.0);
                o.line = Failed(Fail::NoSave, b, in.now);
            }
            return o;
        }
        if (in.kept) {
            phase_ = Phase::Loading;
            stepAt_ = in.now;
            wornAtLoad_ = in.wornHer;
            wantAtLoad_ = in.wantHer;
            o.act = Act::QueueLoad;
            o.line = "LOADING: the look is kept with auto.sav: the game's own load of auto.sav queued (the screen "
                     "goes dark for a moment)";
        } else if (in.now - stepAt_ >= kKeepWaitMs) {
            o.line = Failed(Fail::NotKept, "the look was not kept with auto.sav in time (the creator's slot record)", in.now);
        }
        return o;
    }

    Out Loads(const In& in, bool differs) {
        Out o;
        // A new hero: another object, or the same address with another body (memory used again).
        const bool fresh = in.hero && in.wornKnown && (in.hero != oldHero_ || in.wornHer != wornAtLoad_);
        if (fresh && !differs) {
            char b[240];
            std::snprintf(b, sizeof(b), "APPLIED: the %s worn after %.1f s (a new hero, the game's respawn)",
                          BodyWord(in.wornHer), (in.now - stepAt_) / 1000.0);
            o.line = b;
            const bool reopen = reopen_ && !in.otherSlot;
            if (in.otherSlot) {
                o.line += "; another save was loaded meanwhile: the samurai stays where that save is";
            } else if (hasSpot_ && in.atKnown) {
                const float dx = in.at[0] - spot_[0], dy = in.at[1] - spot_[1], dz = in.at[2] - spot_[2];
                const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
                char c[160];
                if (d > kPlaceBackCm) {
                    o.act = Act::PlaceBack;
                    for (int i = 0; i < 3; ++i) o.placeAt[i] = spot_[i];
                    o.placeYawDeg = spotYaw_;
                    std::snprintf(c, sizeof(c), "; the save's place is %.1f m from where the samurai stood: put back there",
                                  d / 100.0f);
                } else {
                    std::snprintf(c, sizeof(c), "; %.1f m from where the samurai stood (kept)", d / 100.0f);
                }
                o.line += c;
            }
            ToIdle();
            if (reopen) {
                phase_ = Phase::Settling;
                stepAt_ = in.now;
                calmSince_ = 0;
            }
            return o;
        }
        if (fresh) {
            if (in.wantHer != wantAtLoad_) {
                // Chosen again while the screen was dark: a new transaction, not a refusal.
                phase_ = Phase::Idle;
                o.line = std::string("the choice changed during the load (the ") + BodyWord(in.wornHer) +
                         " came): the swap starts again";
                return o;
            }
            o.line = Failed(Fail::OldBody, std::string("a new hero after the load, but the ") + BodyWord(in.wornHer) +
                                               " again (the model pick refused: see the creator's BODY lines)", in.now);
            return o;
        }
        if (in.now - stepAt_ >= kLoadWaitMs) {
            char b[120];
            std::snprintf(b, sizeof(b), "no new hero %.0f s after the load was queued", kLoadWaitMs / 1000.0);
            if (in.wornKnown && !differs) {
                ToIdle();  // chosen back meanwhile and nothing loaded
                o.line = std::string(b) + ", and the body worn is the one chosen: nothing to do";
            } else {
                o.line = Failed(Fail::NoLoad, b, in.now);
            }
        }
        return o;
    }

    Out Settles(const In& in, bool differs) {
        Out o;
        if (differs || in.vrMenu || in.now - stepAt_ >= kReopenWaitMs) {
            if (!differs && !in.vrMenu) o.line = "the Samurai page not opened again (no calm in time)";
            ToIdle();
            return o;
        }
        if (!in.hero || !in.wornKnown || !in.play || in.gameMenu || in.down || in.placing) {
            calmSince_ = 0;
            return o;
        }
        if (!calmSince_) calmSince_ = in.now ? in.now : 1;
        if (in.now - calmSince_ < kReopenMs) return o;
        ToIdle();
        o.act = Act::OpenPage;
        o.line = "the Samurai page opens again";
        return o;
    }

    Phase phase_ = Phase::Off;
    Wait wait_ = Wait::None, said_ = Wait::None;
    Fail fail_ = Fail::None;
    bool lastWant_ = false;
    bool clicked_ = false;    // the swap was asked by a click on the page (not by a start or a load)
    bool autoClose_ = false;  // the click's page is still open and closes by itself
    bool reopen_ = false;     // the bridge closed the page: it opens it again
    uint32_t seenClicks_ = 0;
    int tries_ = 0;
    uint64_t last_ = 0, clickAt_ = 0, waitSince_ = 0, calmSince_ = 0, stepAt_ = 0, saidAt_ = 0, retryAt_ = 0;
    uint32_t writesAtAsk_ = 0;
    uintptr_t hero_ = 0, oldHero_ = 0, heldHero_ = 0;
    bool wornAtLoad_ = false, wantAtLoad_ = false;
    bool hasSpot_ = false;
    float spot_[3] = {};
    float spotYaw_ = 0.0f;
};

}  // namespace tsv::bodybridge
