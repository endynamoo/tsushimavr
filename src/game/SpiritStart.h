#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "game/StoryStamp.h"

// The spirit start (docs/STORY-STAMP.md "Spirit start"; the owner's design of 2026-12-09): a new
// game plays the intro's beach ride in VR; when the archer shoots the horse and Jin is thrown
// off it (the dismount cutscene), right there: fade to black, stamp the prologue (stamp A), move
// Jin to the shore after the bridge (docs/PLACE-JIN.md), check he is the grown Jin, fade back in.
//
// story.txt `stamp` with `at_grant` (the default with the stamp; `at_start` is the old trigger).
// The pure part: the trigger's markers and the sequence's steps, with a timeout at each; tested by
// spirit_start_selftest. The game side drives it from StoryStampGame.cpp.
//
// Bout 253 (2026-12-09, the first headset run): the trigger then was the gear grant's tasks, and
// they read complete while Jin still rode: overrun's camp requests at the first settled gameplay
// had let the missions' rules complete the prologue (and the grant's rows) in one go, 5557 tasks
// at once. The dismount rows below come after the ride's gameplay, so neither that nor the
// held-A skip of the ridge's cutscenes reaches them early; overrun now waits for the spirit
// start (StoryStampGame.h HoldsWorldRequests).
namespace tsv::spiritstart {

using storystamp::Named;
using storystamp::Row;

inline constexpr int32_t kRowActive = 1;

// The dismount at the ride (m_gp_invasion's rows, the flat run bout 247: words 2551 .. 2556):
// the archer's shot throws Jin off the horse (t_player_dismounted_animation_event active, 2 s),
// then the game's own black (t_player_knocked_out_black_fill, 5 s), then the rescue cutscene.
// Any of them active or complete is "the dismount" (a later one: the pass missed the first).
inline constexpr Named kDismountMarkers[] = {
    {0x1A05A319CB8F6C97ull, "t_player_dismounted_animation_event"},
    {0xE996974F61935857ull, "t_player_knocked_out_black_fill"},
    {0x33112AEE275429E1ull, "t_polycut_saved"},
    {0x293CCE98B5B390F4ull, "t_cam_only_post_saved"},
};

// The gear grant (bout 249, the package's task table): the Traveler's Attire and the Director's
// Cut bonus set. Only a fallback now (and only with m_gp_invasion still Active): in bouts 249 and
// 253 they came with the rules' whole-graph change, not with a scene.
inline constexpr Named kGrantMarkers[] = {
    {0xB99D21D4035DF285ull, "guptask_traveler_upgrade_00"},
    {0x0B91351EE89CB43Dull, "t_adachi_armor"},
    {0xDDF0E029AE99E25Eull, "t_hachiman_charm"},
    {0xFCAF5BE27BA993FBull, "cosmetic_sword_kit_dd"},
    {0xC0D572CD1B0F8BDBull, "cosmetic_mask_06"},
    {0x35667205DA57DBA9ull, "cosmetic_saddle_horse_07"},
};

// The first grant marker complete in `rows` (nullptr: none).
inline const char* GrantMarker(const std::vector<Row>& rows) {
    for (const Row& r : rows) {
        if (r.row != storystamp::kRowComplete || !r.id) continue;
        for (const Named& m : kGrantMarkers) {
            if (m.id == r.id) return m.name;
        }
    }
    return nullptr;
}

// The first dismount marker of m_gp_invasion active or complete (nullptr: none).
inline const char* DismountMarker(const std::vector<Row>& rows) {
    const uint64_t invasion = storystamp::kMissions[storystamp::kInvasion].id;
    for (const Named& m : kDismountMarkers) {
        for (const Row& r : rows) {
            if (r.id != m.id || r.mission != invasion) continue;
            if (r.row == kRowActive || r.row == storystamp::kRowComplete) return m.name;
        }
    }
    return nullptr;
}

enum class Trigger { None, Dismount, Grant, PastBeach };

struct Found {
    Trigger trigger = Trigger::None;
    std::string why;  // for the log
};

// What starts the black, once armed: the dismount (m_gp_invasion Active); the grant's markers
// as a fallback (m_gp_invasion Active too, so a whole-graph change does not count); or
// m_gp_invasion no longer Active (the beach is over without either: stamp anyway, loudly).
inline Found FindTrigger(const std::vector<Row>& rows) {
    Found f;
    int n = 0;
    const int32_t state = storystamp::detail::MissionState(
        rows, storystamp::kMissions[storystamp::kInvasion].id, &n);
    if (n == 0 || state == storystamp::kUnread) return f;
    if (state == storystamp::kActive) {
        if (const char* m = DismountMarker(rows)) {
            f.trigger = Trigger::Dismount;
            f.why = std::string("the dismount at the ride: ") + m;
        } else if (const char* g = GrantMarker(rows)) {
            f.trigger = Trigger::Grant;
            f.why = std::string("the grant (no dismount seen): ") + g + " complete";
        }
        return f;
    }
    char b[160];
    std::snprintf(b, sizeof(b),
                  "m_gp_invasion is %d, no longer Active, and no dismount was seen (the graph "
                  "changed whole?): stamping now",
                  static_cast<int>(state));
    f.trigger = Trigger::PastBeach;
    f.why = b;
    return f;
}

// --- The steps -------------------------------------------------------------------------------------

inline constexpr float kFadeOutSeconds = 1.0f;
inline constexpr float kFadeInSeconds = 1.5f;
inline constexpr uint64_t kBlackSettleMs = 300;    // fully black this long before the stamp
inline constexpr uint64_t kStampMostMs = 45000;    // the backup (15 s at most), the runs, the check
inline constexpr uint64_t kPlaceMostMs = 60000;    // Jin ready in play, then the ground found
inline constexpr uint64_t kAdultRetryMs = 5000;    // not the grown Jin this long: stamp again, once
inline constexpr uint64_t kAdultMostMs = 20000;    // still not: fade in anyway, loudly
inline constexpr uint64_t kMostBlackMs = 110000;   // the whole black, whatever is under way
                                                   // (under fade::kMostHoldMs, the fade's own cap)
// The grown Jin's skeleton (HeroRig.h kGrownJoints; young Jin's in the training flashback has 634).
inline constexpr uint32_t kGrownJoints = 655;

enum class Step { Watch, FadeOut, Stamp, Place, Adult, Restamp, FadeIn, Done };
inline constexpr int kStepCount = 8;

inline const char* StepName(Step s) {
    switch (s) {
        case Step::Watch: return "watching for the dismount";
        case Step::FadeOut: return "fading to black";
        case Step::Stamp: return "stamping";
        case Step::Place: return "moving Jin to the shore";
        case Step::Adult: return "checking he is the grown Jin";
        case Step::Restamp: return "stamping again";
        case Step::FadeIn: return "fading back in";
        default: return "done";
    }
}

// What the game side sees at one pass.
struct Seen {
    uint64_t now = 0;
    bool armed = false;      // stamp + at_grant on, the gate open, the at-grant guard holds
    bool trigger = false;    // the dismount (or a fallback, FindTrigger) was seen
    bool title = false;      // the title's world (the player quit): stop at once
    bool stampEnded = false; // the stamp finished (read back) or gave up
    int stampTook = 0;       // of its requests, read back as taken
    int stampAsked = 0;
    bool restampEnded = false;  // the second stamp (Act::restamp) finished
    bool shore = true;       // story.txt `shore` (Jin moved after the stamp)
    bool placeEnded = false; // the shore request finished (placejin::LastOutcome's serial moved)
    bool placeDone = false;  // and placed him
    bool placeGround = false;// on the ground the ray found
    bool heroSeen = true;    // Jin's skeleton was posed in the last second
    uint32_t heroJoints = kGrownJoints;  // its joint count
};

// What to do at this pass.
struct Act {
    bool fadeOut = false;    // fade::ToBlack(kFadeOutSeconds)
    bool stamp = false;      // start the stamp (backup, requests, read-back)
    bool restamp = false;    // stamp again what is not done now (no backup)
    bool place = false;      // placejin::Request to the shore
    bool fadeIn = false;     // fade::FromBlack(kFadeInSeconds)
    bool summary = false;    // the end: the summary line (Sequence::Summary)
    bool loud = false;       // `why` is a failure
    const char* why = nullptr;  // a line for the log (nullptr: nothing)
};

// Whether the hero now is the grown Jin.
inline bool Grown(const Seen& s) { return s.heroSeen && s.heroJoints == kGrownJoints; }

class Sequence {
public:
    Step step() const { return step_; }
    bool black() const {
        return step_ == Step::FadeOut || step_ == Step::Stamp || step_ == Step::Place ||
               step_ == Step::Adult || step_ == Step::Restamp;
    }
    uint64_t startedAt() const { return started_; }
    bool failed() const { return failed_; }
    const std::string& failure() const { return failure_; }
    int took() const { return took_; }
    int asked() const { return asked_; }
    bool placed() const { return placed_; }
    bool ground() const { return ground_; }
    bool grown() const { return grown_; }
    uint32_t joints() const { return joints_; }
    bool restamped() const { return restamped_; }
    // How long each step took so far (ms).
    uint64_t StepMs(Step s) const { return ms_[static_cast<int>(s)]; }

    // A new game after the title: watch again.
    void Reset() { *this = Sequence{}; }

    Act Update(const Seen& s) {
        Act a;
        if (step_ != Step::Watch && step_ != Step::Done && step_ != Step::FadeIn) {
            if (s.title) return FadeIn(a, s.now, "the title's world came back mid-sequence");
            if (s.now - started_ > kMostBlackMs) {
                return FadeIn(a, s.now, "the whole black ran over its time");
            }
        }
        switch (step_) {
            case Step::Watch:
                if (!s.armed || !s.trigger) return a;
                started_ = s.now ? s.now : 1;
                at_ = started_;
                step_ = Step::FadeOut;
                a.fadeOut = true;
                a.why = "the dismount at the ride: fading to black";
                return a;
            case Step::FadeOut:
                if (s.now - at_ < static_cast<uint64_t>(kFadeOutSeconds * 1000.0f) + kBlackSettleMs) {
                    return a;
                }
                Go(Step::Stamp, s.now);
                a.stamp = true;
                a.why = "black: stamping the prologue";
                return a;
            case Step::Stamp:
                if (!s.stampEnded) {
                    if (s.now - at_ > kStampMostMs) {
                        return FadeIn(a, s.now, "the stamp did not finish in time: Jin NOT moved");
                    }
                    return a;
                }
                took_ = s.stampTook;
                asked_ = s.stampAsked;
                if (asked_ <= 0 || took_ <= 0) {
                    return FadeIn(a, s.now, "the stamp took nothing: Jin NOT moved");
                }
                if (!s.shore) {
                    Go(Step::Adult, s.now);
                    return Adult(a, s, "stamped; noshore: Jin stays where he is");
                }
                Go(Step::Place, s.now);
                a.place = true;
                a.why = "stamped: moving Jin to the shore";
                return a;
            case Step::Place:
                if (!s.placeEnded) {
                    if (s.now - at_ > kPlaceMostMs) {
                        return FadeIn(a, s.now, "Jin was not placed in time");
                    }
                    return a;
                }
                placed_ = s.placeDone;
                ground_ = s.placeGround;
                if (!placed_) return FadeIn(a, s.now, "placing Jin FAILED");
                Go(Step::Adult, s.now);
                return Adult(a, s, ground_ ? "Jin is on the shore's ground"
                                           : "Jin let go at the shore's height (no ground found)");
            case Step::Adult:
                return Adult(a, s, nullptr);
            case Step::Restamp:
                if (!s.restampEnded) {
                    if (s.now - at_ > kStampMostMs) {
                        return FadeIn(a, s.now, "the second stamp did not finish in time");
                    }
                    return a;
                }
                if (!s.shore) {
                    Go(Step::Adult, s.now);
                    return Adult(a, s, "stamped again");
                }
                Go(Step::Place, s.now);
                a.place = true;
                a.why = "stamped again: moving Jin to the shore again";
                return a;
            case Step::FadeIn:
                if (s.now - at_ < static_cast<uint64_t>(kFadeInSeconds * 1000.0f)) return a;
                Go(Step::Done, s.now);
                a.summary = true;
                return a;
            default:
                return a;
        }
    }

    // "spirit start: done in N s (fade out 1.3 s, stamp 4.0 s, ...): stamp X of Y took, Jin at
    // (x, y, z), M m from the shore, the grown Jin (655 joints)". `jin` nullptr: his place did not
    // read.
    std::string Summary(uint64_t now, const float* jin) const {
        char b[640];
        char where[160];
        if (jin) {
            std::snprintf(where, sizeof(where), "Jin at (%.0f, %.0f, %.0f), %.0f m from the shore",
                          jin[0], jin[1], jin[2], storystamp::ShoreDistance(jin) / 100.0f);
        } else {
            std::snprintf(where, sizeof(where), "Jin's place did not read");
        }
        char who[96];
        if (grown_) {
            std::snprintf(who, sizeof(who), ", the grown Jin (%u joints)", joints_);
        } else if (joints_) {
            std::snprintf(who, sizeof(who), ", NOT the grown Jin (%u joints)", joints_);
        } else {
            who[0] = '\0';
        }
        const double seconds = started_ && now >= started_ ? (now - started_) / 1000.0 : 0.0;
        std::snprintf(b, sizeof(b), "spirit start: %s in %.0f s (%s): stamp %d of %d took, %s%s%s%s%s",
                      failed_ ? "ENDED EARLY" : "done", seconds, Steps().c_str(), took_, asked_,
                      where, who, restamped_ ? ", stamped twice" : "", failed_ ? "; FAILED: " : "",
                      failed_ ? failure_.c_str() : "");
        return b;
    }

    // "fade out 1.3 s, stamp 4.0 s, place 2.1 s, check 0.0 s, fade in 1.5 s": the steps that ran.
    std::string Steps() const {
        static constexpr Step kShown[] = {Step::FadeOut, Step::Stamp, Step::Place, Step::Adult,
                                          Step::Restamp, Step::FadeIn};
        static constexpr const char* kNames[] = {"fade out", "stamp", "place", "check",
                                                 "stamp again", "fade in"};
        std::string out;
        for (size_t i = 0; i < sizeof(kShown) / sizeof(kShown[0]); ++i) {
            const int k = static_cast<int>(kShown[i]);
            if (!ran_[k]) continue;
            char b[48];
            std::snprintf(b, sizeof(b), "%s%s %.1f s", out.empty() ? "" : ", ", kNames[i],
                          ms_[k] / 1000.0);
            out += b;
        }
        return out.empty() ? "no steps" : out;
    }

private:
    void Go(Step next, uint64_t now) {
        const int k = static_cast<int>(step_);
        ms_[k] += now >= at_ ? now - at_ : 0;
        ran_[k] = true;
        step_ = next;
        at_ = now;
    }

    // The grown Jin before the view comes back (bout 253: young Jin's training flashback had
    // started under the black). Not him: wait; after kAdultRetryMs stamp again (once) and move
    // him again; after kAdultMostMs fade in anyway, loudly.
    Act Adult(Act a, const Seen& s, const char* before) {
        joints_ = s.heroSeen ? s.heroJoints : 0;
        if (Grown(s)) {
            grown_ = true;
            a = FadeIn(a, s.now, nullptr);
            std::snprintf(line_, sizeof(line_), "%s%sthe grown Jin (%u joints): fading back in",
                          before ? before : "", before ? "; " : "", s.heroJoints);
            a.why = line_;
            return a;
        }
        grown_ = false;
        if (!restamped_ && s.now - at_ >= kAdultRetryMs) {
            restamped_ = true;
            Go(Step::Restamp, s.now);
            a.restamp = true;
            std::snprintf(line_, sizeof(line_),
                          "Jin is still NOT the grown Jin (%s): the training flashback? stamping again, "
                          "then moving him again",
                          JointsText(s).c_str());
            a.why = line_;  // not a failure yet: the check goes on
            return a;
        }
        if (s.now - at_ >= kAdultMostMs) {
            std::snprintf(fail_, sizeof(fail_), "Jin is still NOT the grown Jin (%s): fading in anyway",
                          JointsText(s).c_str());
            return FadeIn(a, s.now, fail_);
        }
        if (before) {
            std::snprintf(line_, sizeof(line_), "%s; NOT the grown Jin (%s): black until he is",
                          before, JointsText(s).c_str());
            a.why = line_;
        }
        return a;
    }

    static std::string JointsText(const Seen& s) {
        char b[64];
        if (!s.heroSeen) return "his skeleton not seen";
        std::snprintf(b, sizeof(b), "%u joints, not %u", s.heroJoints, kGrownJoints);
        return b;
    }

    Act FadeIn(Act a, uint64_t now, const char* failure) {
        Go(Step::FadeIn, now);
        a.fadeIn = true;
        if (failure) {
            failed_ = true;
            failure_ = failure;
            a.loud = true;
            a.why = failure_.c_str();
        }
        return a;
    }

    Step step_ = Step::Watch;
    uint64_t started_ = 0, at_ = 0;
    uint64_t ms_[kStepCount] = {};
    bool ran_[kStepCount] = {};
    int took_ = 0, asked_ = 0;
    uint32_t joints_ = 0;
    bool placed_ = false, ground_ = false, failed_ = false, grown_ = false, restamped_ = false;
    std::string failure_;
    char line_[256] = {};
    char fail_[160] = {};
};

}  // namespace tsv::spiritstart
