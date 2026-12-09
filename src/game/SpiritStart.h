#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "game/StoryStamp.h"

// The spirit start (docs/STORY-STAMP.md "Spirit start"; the owner's design of 2026-12-09): a new
// game plays the intro's beach ride in VR; when the archer shoots the horse the game grants Jin
// two batches of gear (docs/ITEMS-AND-INVENTORY.md). Right there: fade to black, stamp the
// prologue (stamp A), move Jin to the shore after the bridge (docs/PLACE-JIN.md), fade back in.
//
// story.txt `stamp` with `at_grant` (the default with the stamp; `at_start` is the old trigger).
// The pure part: the grant's markers and the sequence's steps, with a timeout at each; tested by
// spirit_start_selftest. The game side drives it from StoryStampGame.cpp.
namespace tsv::spiritstart {

using storystamp::Named;
using storystamp::Row;

// The grant at the ride (bout 249, the package's task table): the Traveler's Attire (the first
// batch, with the trainers) and the Director's Cut bonus set (the second). Any of them complete
// is "the grant happened".
inline constexpr Named kGrantMarkers[] = {
    {0xB99D21D4035DF285ull, "guptask_traveler_upgrade_00"},
    {0x0B91351EE89CB43Dull, "t_adachi_armor"},
    {0xDDF0E029AE99E25Eull, "t_hachiman_charm"},
    {0xFCAF5BE27BA993FBull, "cosmetic_sword_kit_dd"},
    {0xC0D572CD1B0F8BDBull, "cosmetic_mask_06"},
    {0x35667205DA57DBA9ull, "cosmetic_saddle_horse_07"},
};

// The first marker complete in `rows` (nullptr: none).
inline const char* GrantMarker(const std::vector<Row>& rows) {
    for (const Row& r : rows) {
        if (r.row != storystamp::kRowComplete || !r.id) continue;
        for (const Named& m : kGrantMarkers) {
            if (m.id == r.id) return m.name;
        }
    }
    return nullptr;
}

// --- The steps -------------------------------------------------------------------------------------

inline constexpr float kFadeOutSeconds = 1.0f;
inline constexpr float kFadeInSeconds = 1.5f;
inline constexpr uint64_t kBlackSettleMs = 300;    // fully black this long before the stamp
inline constexpr uint64_t kStampMostMs = 45000;    // the backup (15 s at most), the runs, the check
inline constexpr uint64_t kPlaceMostMs = 60000;    // Jin ready in play, then the ground found
inline constexpr uint64_t kMostBlackMs = 110000;   // the whole black, whatever is under way
                                                   // (under fade::kMostHoldMs, the fade's own cap)

enum class Step { Watch, FadeOut, Stamp, Place, FadeIn, Done };

inline const char* StepName(Step s) {
    switch (s) {
        case Step::Watch: return "watching for the grant";
        case Step::FadeOut: return "fading to black";
        case Step::Stamp: return "stamping";
        case Step::Place: return "moving Jin to the shore";
        case Step::FadeIn: return "fading back in";
        default: return "done";
    }
}

// What the game side sees at one pass.
struct Seen {
    uint64_t now = 0;
    bool armed = false;      // stamp + at_grant on, the gate open, the at-grant guard holds
    bool grant = false;      // the grant was seen (a marker complete or a prompt stop over)
    bool title = false;      // the title's world (the player quit): stop at once
    bool stampEnded = false; // the stamp finished (read back) or gave up
    int stampTook = 0;       // of its requests, read back as taken
    int stampAsked = 0;
    bool shore = true;       // story.txt `shore` (Jin moved after the stamp)
    bool placeEnded = false; // the shore request finished (placejin::LastOutcome's serial moved)
    bool placeDone = false;  // and placed him
    bool placeGround = false;// on the ground the ray found
};

// What to do at this pass.
struct Act {
    bool fadeOut = false;    // fade::ToBlack(kFadeOutSeconds)
    bool stamp = false;      // start the stamp (backup, requests, read-back)
    bool place = false;      // placejin::Request to the shore
    bool fadeIn = false;     // fade::FromBlack(kFadeInSeconds)
    bool summary = false;    // the end: the summary line (Sequence::Summary)
    bool loud = false;       // `why` is a failure
    const char* why = nullptr;  // a line for the log (nullptr: nothing)
};

class Sequence {
public:
    Step step() const { return step_; }
    bool black() const { return step_ == Step::FadeOut || step_ == Step::Stamp || step_ == Step::Place; }
    uint64_t startedAt() const { return started_; }
    bool failed() const { return failed_; }
    const std::string& failure() const { return failure_; }
    int took() const { return took_; }
    int asked() const { return asked_; }
    bool placed() const { return placed_; }
    bool ground() const { return ground_; }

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
                if (!s.armed || !s.grant) return a;
                step_ = Step::FadeOut;
                started_ = at_ = s.now ? s.now : 1;
                a.fadeOut = true;
                a.why = "the grant at the ride: fading to black";
                return a;
            case Step::FadeOut:
                if (s.now - at_ < static_cast<uint64_t>(kFadeOutSeconds * 1000.0f) + kBlackSettleMs) {
                    return a;
                }
                step_ = Step::Stamp;
                at_ = s.now;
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
                    a = FadeIn(a, s.now, nullptr);
                    a.why = "stamped; noshore: Jin stays where he is; fading back in";
                    return a;
                }
                step_ = Step::Place;
                at_ = s.now;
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
                a = FadeIn(a, s.now, nullptr);
                a.why = ground_ ? "Jin is on the shore's ground: fading back in"
                                : "Jin let go at the shore's height (no ground found): fading back in";
                return a;
            case Step::FadeIn:
                if (s.now - at_ < static_cast<uint64_t>(kFadeInSeconds * 1000.0f)) return a;
                step_ = Step::Done;
                a.summary = true;
                return a;
            default:
                return a;
        }
    }

    // "spirit start: done in N s: stamp X of Y took, Jin at (x, y, z), M m from the shore".
    // `jin` nullptr: his place did not read.
    std::string Summary(uint64_t now, const float* jin) const {
        char b[384];
        char where[160];
        if (jin) {
            std::snprintf(where, sizeof(where), "Jin at (%.0f, %.0f, %.0f), %.0f m from the shore",
                          jin[0], jin[1], jin[2], storystamp::ShoreDistance(jin) / 100.0f);
        } else {
            std::snprintf(where, sizeof(where), "Jin's place did not read");
        }
        const double seconds = started_ && now >= started_ ? (now - started_) / 1000.0 : 0.0;
        std::snprintf(b, sizeof(b), "spirit start: %s in %.0f s: stamp %d of %d took, %s%s%s", failed_ ? "ENDED EARLY" : "done",
                      seconds, took_, asked_, where, failed_ ? "; FAILED: " : "",
                      failed_ ? failure_.c_str() : "");
        return b;
    }

private:
    Act FadeIn(Act a, uint64_t now, const char* failure) {
        step_ = Step::FadeIn;
        at_ = now;
        a.fadeIn = true;
        if (failure) {
            failed_ = true;
            failure_ = failure;
            a.loud = true;
            a.why = failure;
        }
        return a;
    }

    Step step_ = Step::Watch;
    uint64_t started_ = 0, at_ = 0;
    int took_ = 0, asked_ = 0;
    bool placed_ = false, ground_ = false, failed_ = false;
    std::string failure_;
};

}  // namespace tsv::spiritstart
