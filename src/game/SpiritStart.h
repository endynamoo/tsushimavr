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
//
// Bout 256 (the second headset run): the view stayed black after the mod's fade-in (the game's
// own fade held a layer from the dismount's black fill: GameFade.h), and Jin, placed on the
// shore in the saddle, was back on his horse 257 m away 1.5 s later. Now the game's held black
// is let go after the stamp and checked before the view comes back (Step::GameView), Jin must
// stay on the shore (Step::Stay, placed again if moved away), and the fade in takes 3 s.
//
// Bout 260 (the owner skipped the ride's cutscene): the spirit start ran at once (Trigger::Skip)
// with Jin still riding, and he arrived on the shore on the horse (the red harness), which was
// moved there with him. "When we do the cinematic skip, we must take Jin off the horse." Now,
// after the stamp and before the place: riding ([Jin + 0xAE8] set), the game's own dismount is
// pressed (Y, ReinMount.h's dismount button) under the black, again every kDismountPressEveryMs,
// until he reads on foot for kOffSettleMs (Step::Dismount); then he is placed alone and the horse
// stays where it is. Only if he is still riding after kDismountMostMs is the horse moved with him
// (the old way: on the shore with the horse beats left on the beach 257 m away).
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

// The owner's skip run (2026-12-09 17:45, tsushimavr.log): held A through the ride's lead-in
// cutscene took m_gp_invasion from 14 to 29 rows complete in one skip (17:46:21 .. 17:46:24), the
// ride began (row 30), Jin rode a few seconds the wrong way, stopped, and 15 s later the game's
// MissionFail: no dismount, so no spirit start. The game's checkpoint put the rows back to 16 and
// the replayed ride reached the dismount (17:47:38, done 12 s later). So a held-A skip that ends at
// the ride (within kSkipLatchMs of the skip's last image) is the trigger too: the player who
// skips the ride's cutscene gets the spirit start there (then the dismount step takes him off).
// That first version counted rows (29, then 25 complete); the skips before end at 5 .. 16 rows.
// HOTFIX 2026-12-09 (bout 261, orchestrator): the same skip ended at 14 rows, then 27 and 28 in
// the next 0.6 s, and stayed at 28: 29 was one run's count, not the ride's start, so the count
// was moved to 25. A row count stays fragile (it varies per run and the checkpoint resets it).
//
// 2026-12-10: the ride's own rows instead of a count. The story probe's four runs of 2026-12-09
// (story_probe_7, _12, _14, _16; skipped and played) all start the ride the same way: word 2545,
// t_ride_through_cavalry_first_beachhead, goes active the moment Jin rides (67.7 s, 214.2 s right
// after skip 5, 58.5 s right after the skip, 213.2 s played), and the beach charge's rows follow it
// (2546 t_REFORM_cavalry_on_beach .. 2552 t_beachcharge_final_events) before the dismount (2551).
// After the MissionFail of run 12 the checkpoint put the ride row back to none (254.3 s) and it
// went active again with the replayed ride (273.4 s). The skips before the ride (the ridge's
// cutscenes, t_polycut_invasion_komoda_ridge_d10 at 2529) leave it none. So: a held-A skip within
// kSkipLatchMs, with any of these rows of m_gp_invasion active or complete, is the trigger.
// (Names from the package's task table, docs/STORY-STAMP.md.)
inline constexpr Named kRideMarkers[] = {
    {0xB0C0BF04FDD3D607ull, "t_ride_through_cavalry_first_beachhead"},
    {0x3261ADC1239E2065ull, "t_REFORM_cavalry_on_beach"},
    {0xB04F1B29BBA01BCBull, "t_beach_charge_sequence"},
    {0x55F499BBC5BF85F2ull, "t_beachcharge_one_third_trigger"},
    {0x041C0B2A229F04B5ull, "t_beachcharge_two_thirds_trigger"},
    {0x3965AA6880CFF0FDull, "t_beachcharge_final_events"},
};

// The first ride marker of m_gp_invasion active or complete (nullptr: the ride not begun).
inline const char* RideMarker(const std::vector<Row>& rows) {
    const uint64_t invasion = storystamp::kMissions[storystamp::kInvasion].id;
    for (const Named& m : kRideMarkers) {
        for (const Row& r : rows) {
            if (r.id != m.id || r.mission != invasion) continue;
            if (r.row == kRowActive || r.row == storystamp::kRowComplete) return m.name;
        }
    }
    return nullptr;
}

inline constexpr uint64_t kSkipLatchMs = 10000;

enum class Trigger { None, Dismount, Grant, PastBeach, Skip, OwnDismount };

// A dismount of the player's own during the ride (the owner, 2026-12-11 16:06: "players can jump
// off the horse whenever they want" in the beach charge). The game's dismount event
// (t_player_dismounted_animation_event) only comes with the archer's shot, so a player who gets
// off earlier (Y, or the reins let go: ReinMount.h) rode on foot through a charge that never
// reached it. Now: with the ride begun (a ride marker active or complete, m_gp_invasion Active),
// Jin read in the saddle at least once and then on foot for kOwnDismountSettleMs (unread passes
// neither count nor break it) is the trigger too, into the same black, stamp and shore.
inline constexpr uint64_t kOwnDismountSettleMs = 800;

class SaddleWatch {
public:
    // Each pass while armed. `riding`: [Jin + 0xAE8] (1 rides, 0 on foot, -1 unread);
    // `rideBegun`: RideMarker(rows) found. True once he rode in the ride and is now off it.
    bool Update(int riding, bool rideBegun, uint64_t now) {
        if (!rideBegun) {
            rode_ = false;  // before the ride (the camp, the ridge) or a checkpoint put it back
            offSince_ = 0;
            return false;
        }
        if (riding == 1) {
            rode_ = true;
            offSince_ = 0;
            return false;
        }
        if (riding != 0 || !rode_) return false;
        if (!offSince_) offSince_ = now ? now : 1;
        return now - offSince_ >= kOwnDismountSettleMs;
    }
    bool rode() const { return rode_; }
    void Reset() { *this = SaddleWatch{}; }

private:
    bool rode_ = false;
    uint64_t offSince_ = 0;
};

struct Found {
    Trigger trigger = Trigger::None;
    std::string why;  // for the log
};

// What starts the black, once armed: the dismount (m_gp_invasion Active); the grant's markers
// as a fallback (m_gp_invasion Active too, so a whole-graph change does not count); or
// m_gp_invasion no longer Active (the beach is over without either: stamp anyway, loudly).
// `skippedLately`: a held-A skip ran within kSkipLatchMs; with the ride begun (a ride marker
// active or complete, m_gp_invasion Active) it is the trigger too (the skip to the ride, above).
// `ownDismount`: SaddleWatch said the player got off the horse during the ride.
inline Found FindTrigger(const std::vector<Row>& rows, bool skippedLately = false,
                         bool ownDismount = false) {
    Found f;
    int n = 0, done = 0;
    const int32_t state = storystamp::detail::MissionState(
        rows, storystamp::kMissions[storystamp::kInvasion].id, &n, &done);
    if (n == 0 || state == storystamp::kUnread) return f;
    if (state == storystamp::kActive) {
        if (const char* m = DismountMarker(rows)) {
            f.trigger = Trigger::Dismount;
            f.why = std::string("the dismount at the ride: ") + m;
        } else if (const char* own = ownDismount ? RideMarker(rows) : nullptr) {
            f.trigger = Trigger::OwnDismount;
            f.why = std::string("the player got off the horse during the ride (") + own +
                    "): starting here, not at the archer's shot";
        } else if (const char* g = GrantMarker(rows)) {
            f.trigger = Trigger::Grant;
            f.why = std::string("the grant (no dismount seen): ") + g + " complete";
        } else if (const char* ride = skippedLately ? RideMarker(rows) : nullptr) {
            char b[200];
            std::snprintf(b, sizeof(b),
                          "a cutscene skipped (held A) to the ride: %s (m_gp_invasion has %d rows "
                          "complete): starting here, not at the dismount",
                          ride, done);
            f.trigger = Trigger::Skip;
            f.why = b;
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
inline constexpr float kFadeInSeconds = 3.0f;   // the owner, bout 256: "make it 3 seconds"
inline constexpr uint64_t kBlackSettleMs = 300;    // fully black this long before the stamp
inline constexpr uint64_t kStampMostMs = 45000;    // the backup (15 s at most), the runs, the check
inline constexpr uint64_t kPlaceMostMs = 60000;    // Jin ready in play, then the ground found
inline constexpr uint64_t kAdultRetryMs = 5000;    // not the grown Jin this long: stamp again, once
inline constexpr uint64_t kAdultMostMs = 20000;    // still not: fade in anyway, loudly
inline constexpr uint64_t kMostBlackMs = 110000;   // the whole black, whatever is under way
                                                   // (under fade::kMostHoldMs, the fade's own cap)
// The grown Jin's skeleton (HeroRig.h kGrownJoints; young Jin's in the training flashback has 634).
inline constexpr uint32_t kGrownJoints = 655;
// Jin stays on the shore (bout 256: placed, then 1.5 s later back where the dismount was, 257 m
// away, under the black): he must stay within kStrayCm of it for kStayMs before the view comes
// back; moved away, he is placed again (kMostReplaces times); kStayMostMs at most a watch.
inline constexpr float kStrayCm = 1500.0f;
inline constexpr uint64_t kStayMs = 2500;
inline constexpr uint64_t kStayMostMs = 10000;
inline constexpr int kMostReplaces = 3;
// The game's own fade (GameFade.h): held black after the stamp (bout 256: the dismount's black
// fill, its letting-go stamped away), it is let go under the mod's black, again every
// kGameClearEveryMs while it holds (kMostGameClears at most); kGameViewMostMs at most.
inline constexpr uint64_t kGameClearEveryMs = 500;
inline constexpr int kMostGameClears = 6;
inline constexpr uint64_t kGameViewMostMs = 4000;
// The game's stray pause (GamePause.h; 2026-12-11, stuck on the shore): a pause count with no
// reason of the game's, left by the warp the stamp set off, keeps play's input stopped (no walk,
// no sword). Let go while the view fades back in and for kPauseWatchMs after, at most every
// kPauseLetGoEveryMs (kMostPauseLetGos passes at most), only after a stamp that took.
inline constexpr uint64_t kPauseLetGoEveryMs = 250;
inline constexpr int kMostPauseLetGos = 8;
inline constexpr uint64_t kPauseWatchMs = 5000;
// The dismount after a skip (bout 260): the game's dismount button held kDismountPressMs, again
// every kDismountPressEveryMs while he still rides (kMostDismountPresses at most); on foot for
// kOffSettleMs (the dismount's animation) before he is placed; kDismountMostMs at most.
inline constexpr unsigned kDismountPressMs = 250;
inline constexpr uint64_t kDismountPressEveryMs = 1500;
inline constexpr int kMostDismountPresses = 4;
inline constexpr uint64_t kOffSettleMs = 1200;
inline constexpr uint64_t kDismountMostMs = 8000;

enum class Step { Watch, FadeOut, Stamp, Place, Stay, Adult, Restamp, GameView, FadeIn, Done, Dismount };
inline constexpr int kStepCount = 11;

inline const char* StepName(Step s) {
    switch (s) {
        case Step::Watch: return "watching for the dismount";
        case Step::FadeOut: return "fading to black";
        case Step::Stamp: return "stamping";
        case Step::Dismount: return "taking Jin off the horse";
        case Step::Place: return "moving Jin to the shore";
        case Step::Stay: return "watching Jin stay on the shore";
        case Step::Adult: return "checking he is the grown Jin";
        case Step::Restamp: return "stamping again";
        case Step::GameView: return "letting go of the game's own black";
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
    bool jinRead = true;     // Jin's place read (storyprobe::JinPlace)
    float jinFromShore = 0.0f;  // and how far it is from the shore (cm)
    bool gameBlack = false;  // the game's own fade holds the view black (GameFade.h HoldsBlack)
    int riding = 0;          // [Jin + 0xAE8]: 1 he rides, 0 on foot, -1 unread (StoryProbeGame JinRiding)
    int strayPauses = 0;     // the game's pauses with no reason of its own (GamePause.h Stray; -1 unread)
};

// What to do at this pass.
struct Act {
    bool fadeOut = false;    // fade::ToBlack(kFadeOutSeconds)
    bool stamp = false;      // start the stamp (backup, requests, read-back)
    bool restamp = false;    // stamp again what is not done now (no backup)
    bool place = false;      // placejin::Request to the shore
    bool placeWithMount = false;  // and the horse he rides moved with him (only when the
                                  // dismount failed: Step::Dismount)
    bool dismount = false;   // press the game's dismount button (input::HoldY(kDismountPressMs))
    bool fadeIn = false;     // fade::FromBlack(kFadeInSeconds)
    bool letGoGameBlack = false;  // gamefade::LetGo: the game's own held black let go
    bool letGoPauses = false;     // gamepause::LetGoStray: the game's stray pause let go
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
        return step_ == Step::FadeOut || step_ == Step::Stamp || step_ == Step::Dismount ||
               step_ == Step::Place ||
               step_ == Step::Stay || step_ == Step::Adult || step_ == Step::Restamp ||
               step_ == Step::GameView;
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
    int replaces() const { return replaces_; }      // Jin placed again after he was moved away
    bool strayed() const { return strayed_; }       // and still not on the shore after them
    int gameClears() const { return gameClears_; }
    int dismountPresses() const { return presses_; }  // the dismount button pressed this often
    bool dismounted() const { return dismounted_; }   // he rode and was taken off the horse
    bool dismountFailed() const { return dismountFailed_; }  // still riding: placed with the horse  // the game's own black let go this often
    bool gameBlackLeft() const { return gameBlackLeft_; }  // faded in with it still holding
    int pauseLetGos() const { return pauseLetGos_; }  // the game's stray pause let go this often
    // Done, after a stamp that took, within kPauseWatchMs: the game side still passes (Update) for
    // the game's stray pause.
    bool PauseWatch(uint64_t now) const {
        return step_ == Step::Done && took_ > 0 && now >= at_ && now - at_ < kPauseWatchMs;
    }
    // How long each step took so far (ms).
    uint64_t StepMs(Step s) const { return ms_[static_cast<int>(s)]; }

    // A new game after the title: watch again.
    void Reset() { *this = Sequence{}; }

    Act Update(const Seen& s) {
        Act a = Advance(s);
        if (a.place) a.placeWithMount = dismountFailed_;
        // The game's stray pause (GamePause.h): while the view comes back and a little after.
        const bool watch = step_ == Step::FadeIn || (step_ == Step::Done && s.now - at_ < kPauseWatchMs);
        if (watch && took_ > 0 && s.strayPauses > 0 && pauseLetGos_ < kMostPauseLetGos &&
            (pauseLetGos_ == 0 || s.now - lastPauseLetGo_ >= kPauseLetGoEveryMs)) {
            a.letGoPauses = true;
            ++pauseLetGos_;
            lastPauseLetGo_ = s.now;
        }
        return a;
    }

    Act Advance(const Seen& s) {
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
                // The dismount's own black (bout 256): nothing in the stamped story lets it go.
                LetGoGameBlack(&a, s);
                if (!s.shore) {
                    Go(Step::Adult, s.now);
                    return Adult(a, s, "stamped; noshore: Jin stays where he is");
                }
                return ToPlace(a, s, "stamped", false);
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
                Go(Step::Stay, s.now);
                stableSince_ = 0;
                a.why = ground_ ? "Jin is on the shore's ground: watching that he stays there"
                                : "Jin let go at the shore's height (no ground found): watching that he "
                                  "stays there";
                return a;
            case Step::Dismount:
                return Dismount(a, s);
            case Step::Stay:
                return Stay(a, s);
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
                return ToPlace(a, s, "stamped again", false);
            case Step::GameView:
                if (!s.gameBlack) {
                    a = FadeIn(a, s.now, nullptr);
                    std::snprintf(line_, sizeof(line_),
                                  "the game's own black let go (%d time%s): fading back in", gameClears_,
                                  gameClears_ == 1 ? "" : "s");
                    a.why = line_;
                    return a;
                }
                if (s.now - at_ >= kGameViewMostMs) {
                    gameBlackLeft_ = true;
                    std::snprintf(fail_, sizeof(fail_),
                                  "the game's own fade still holds the view black after letting it go %d "
                                  "times: fading in anyway",
                                  gameClears_);
                    return FadeIn(a, s.now, fail_);
                }
                if (s.now - lastClear_ >= kGameClearEveryMs) LetGoGameBlack(&a, s);
                return a;
            case Step::FadeIn:
                // Held again while the view comes back (a failure's fade-in after the stamp too).
                if (took_ > 0 && s.now - lastClear_ >= kGameClearEveryMs) LetGoGameBlack(&a, s);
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
        char b[832];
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
        char more[384];
        int n = 0;
        more[0] = '\0';
        if (replaces_ > 0) {
            n += std::snprintf(more + n, sizeof(more) - n, ", placed again %d time%s%s", replaces_,
                               replaces_ == 1 ? "" : "s",
                               strayed_ ? " (the game kept moving him: NOT on the shore)" : "");
        }
        if (presses_ > 0 && n < static_cast<int>(sizeof(more))) {
            n += std::snprintf(more + n, sizeof(more) - n, ", %s (%d dismount press%s)",
                               dismounted_       ? "taken off the horse"
                               : dismountFailed_ ? "NOT taken off the horse (placed with it)"
                                                 : "the dismount under way",
                               presses_, presses_ == 1 ? "" : "es");
        }
        if (gameClears_ > 0 && n < static_cast<int>(sizeof(more))) {
            n += std::snprintf(more + n, sizeof(more) - n, ", the game's own black let go %d time%s%s",
                               gameClears_, gameClears_ == 1 ? "" : "s",
                               gameBlackLeft_ ? " (STILL holding)" : "");
        }
        if (pauseLetGos_ > 0 && n < static_cast<int>(sizeof(more))) {
            n += std::snprintf(more + n, sizeof(more) - n,
                               ", the game's stray pause let go (%d pass%s; play's input was stopped)",
                               pauseLetGos_, pauseLetGos_ == 1 ? "" : "es");
        }
        std::snprintf(b, sizeof(b), "spirit start: %s in %.0f s (%s): stamp %d of %d took, %s%s%s%s%s%s",
                      failed_ ? "ENDED EARLY" : "done", seconds, Steps().c_str(), took_, asked_,
                      where, who, restamped_ ? ", stamped twice" : "", more, failed_ ? "; FAILED: " : "",
                      failed_ ? failure_.c_str() : "");
        return b;
    }

    // "fade out 1.3 s, stamp 4.0 s, place 2.1 s, stay 2.5 s, check 0.0 s, fade in 3.0 s": the steps
    // that ran.
    std::string Steps() const {
        static constexpr Step kShown[] = {Step::FadeOut, Step::Stamp,   Step::Dismount, Step::Place,
                                          Step::Stay,    Step::Adult,   Step::Restamp,
                                          Step::GameView, Step::FadeIn};
        static constexpr const char* kNames[] = {"fade out", "stamp", "dismount",    "place",
                                                 "stay",     "check", "stamp again", "game black",
                                                 "fade in"};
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
            if (s.gameBlack && took_ > 0) {
                // The view would come back black (bout 256): the game's own fade first.
                Go(Step::GameView, s.now);
                LetGoGameBlack(&a, s);
                std::snprintf(line_, sizeof(line_),
                              "%s%sthe grown Jin (%u joints); the game's own fade holds the view black: "
                              "letting it go, as a warp's start does",
                              before ? before : "", before ? "; " : "", s.heroJoints);
                a.why = line_;
                return a;
            }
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

    // To the place, through the dismount when he rides (bout 260: the skip left him in the saddle).
    // `before` says what came first; `again`: a place again from Stay.
    Act ToPlace(Act a, const Seen& s, const char* before, bool again) {
        if (s.riding == 1 && !dismountFailed_) {
            Go(Step::Dismount, s.now);
            offSince_ = 0;
            Press(&a, s);
            std::snprintf(line_, sizeof(line_),
                          "%s; Jin rides (the ride's cutscene skipped?): pressing the game's dismount "
                          "(press %d of %d) to take him off the horse, the horse stays where it is",
                          before, presses_, kMostDismountPresses);
            a.why = line_;
            return a;
        }
        Go(Step::Place, s.now);
        a.place = true;
        std::snprintf(line_, sizeof(line_), "%s; %s: %s Jin to the shore", before,
                      s.riding == 1  ? "he STILL rides (the dismount failed): the horse goes with him"
                      : s.riding == 0 ? "Jin is on foot"
                                      : "his ride did not read",
                      again ? "placing" : "moving");
        a.why = line_;
        return a;
    }

    // Jin taken off the horse (bout 260): the game's dismount pressed until he reads on foot for
    // kOffSettleMs, then the place without the horse. Still riding after kDismountMostMs: placed
    // with the horse (loudly), the old way.
    Act Dismount(Act a, const Seen& s) {
        if (s.riding == 0) {
            if (!offSince_) {
                offSince_ = s.now ? s.now : 1;
                std::snprintf(line_, sizeof(line_),
                              "Jin is off the horse ([Jin + 0xAE8] is 0) after %d press%s, %.1f s: "
                              "letting the dismount finish",
                              presses_, presses_ == 1 ? "" : "es", (s.now - at_) / 1000.0);
                a.why = line_;
                return a;
            }
            if (s.now - offSince_ < kOffSettleMs) return a;
            dismounted_ = true;
            Go(Step::Place, s.now);
            a.place = true;
            std::snprintf(line_, sizeof(line_),
                          "Jin on foot for %.1f s: moving him to the shore alone (the horse stays)",
                          (s.now - offSince_) / 1000.0);
            a.why = line_;
            return a;
        }
        offSince_ = 0;  // riding again, or unread
        if (s.now - at_ >= kDismountMostMs) {
            dismountFailed_ = true;
            Go(Step::Place, s.now);
            a.place = true;
            a.loud = true;
            std::snprintf(fail_, sizeof(fail_),
                          "Jin is %s after %d dismount presses in %.1f s: moving him to the shore WITH "
                          "the horse",
                          s.riding == 1 ? "STILL riding" : "unread (his ride)", presses_,
                          (s.now - at_) / 1000.0);
            a.why = fail_;
            return a;
        }
        if (s.riding == 1 && presses_ < kMostDismountPresses &&
            s.now - lastPress_ >= kDismountPressEveryMs) {
            Press(&a, s);
            std::snprintf(line_, sizeof(line_), "Jin still rides: pressing the game's dismount again "
                          "(press %d of %d)", presses_, kMostDismountPresses);
            a.why = line_;
        }
        return a;
    }

    void Press(Act* a, const Seen& s) {
        a->dismount = true;
        ++presses_;
        lastPress_ = s.now;
    }

    // Jin stays on the shore (bout 256: the game moved him back). Away: placed again, at most
    // kMostReplaces times; there for kStayMs: on to the grown-Jin check.
    Act Stay(Act a, const Seen& s) {
        if (!s.jinRead) {
            if (s.now - at_ < kStayMostMs) return a;
            Go(Step::Adult, s.now);
            return Adult(a, s, "Jin's place did not read while watching him: going on");
        }
        if (s.jinFromShore > kStrayCm) {
            stableSince_ = 0;
            if (replaces_ < kMostReplaces) {
                ++replaces_;
                std::snprintf(stay_, sizeof(stay_),
                              "the game moved Jin %.0f m away from the shore (%d of %d)",
                              s.jinFromShore / 100.0f, replaces_, kMostReplaces);
                return ToPlace(a, s, stay_, true);
            }
            strayed_ = true;
            Go(Step::Adult, s.now);
            std::snprintf(stay_, sizeof(stay_),
                          "Jin is still NOT on the shore (%.0f m away) after placing him again %d times",
                          s.jinFromShore / 100.0f, replaces_);
            return Adult(a, s, stay_);
        }
        if (!stableSince_) stableSince_ = s.now ? s.now : 1;
        if (s.now - stableSince_ < kStayMs && s.now - at_ < kStayMostMs) return a;
        Go(Step::Adult, s.now);
        std::snprintf(stay_, sizeof(stay_), "Jin stayed on the shore (%.0f m from it) for %.1f s",
                      s.jinFromShore / 100.0f, (s.now - stableSince_) / 1000.0);
        return Adult(a, s, stay_);
    }

    // The game's own held black let go now (counted, at most kMostGameClears), when it holds.
    void LetGoGameBlack(Act* a, const Seen& s) {
        if (!s.gameBlack || gameClears_ >= kMostGameClears) return;
        a->letGoGameBlack = true;
        ++gameClears_;
        lastClear_ = s.now;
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
    int replaces_ = 0, gameClears_ = 0, pauseLetGos_ = 0;
    uint64_t lastPauseLetGo_ = 0;
    bool strayed_ = false, gameBlackLeft_ = false;
    uint64_t stableSince_ = 0, lastClear_ = 0;
    int presses_ = 0;
    bool dismounted_ = false, dismountFailed_ = false;
    uint64_t offSince_ = 0, lastPress_ = 0;
    std::string failure_;
    char line_[320] = {};
    char fail_[160] = {};
    char stay_[160] = {};
};

}  // namespace tsv::spiritstart
