// Offline checks for the view's follow of Jin's turn in the game's kill moves
// (src/game/MoveFollow.h, 2026-12-15):
// 1. head_view.txt's move_follow words, and the head view's parser skipping them.
// 2. The kinds that are followed.
// 3. A small turn is never followed (no head-locked rotation).
// 4. A big turn that settles: one snap of the whole remainder, the view then on his heading.
// 5. A fast spin: snaps only past twice the threshold, and kGapMs between snaps.
// 6. The hand-back: the tail, no snap back, the stats; a new move in the tail goes on.
// 7. Off: nothing; turned off in a follow: it ends at once.
// 8. A rebase (the view faced him again), the wrap at 180 deg, an unread heading.
// 12-18 (2026-12-16, "assassinations point me backwards"): the heading math (wrap, sign, the
//    gaze against the room's heading), genjutsu's swap replayed, a gaze backwards in the move and
//    at the hand-back, no turn applied twice, the tail held, the HEADINGS line, move_follow_back.
// 21-26 (2026-12-22, "the view can feel off as it comes back"): the view never turned by a kill
//    (KillReturn.h), the body turned to it in the blink, chained and interrupted kills, half a
//    circle, the player's own turns, the log's watch.

#include <cmath>
#include <cstdio>
#include <cstring>

#include "game/CameraMath.h"
#include "game/Headwear.h"
#include "game/KillReturn.h"
#include "game/MoveFollow.h"
#include "game/NativeFinisher.h"
#include "game/NativeTurn.h"

using namespace tsv::movefollow;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL: %s\n", name);
    }
}

bool Close(float a, float b, float tolerance = 0.01f) { return std::fabs(a - b) <= tolerance; }

constexpr float kRad = 0.0174532925f;

// Runs images 11 ms apart (90 fps), with his heading from `at` (degrees) by the ms since the
// start. Returns the view's total snap (degrees); `snaps` counts them, `ended` whether it ended.
template <typename F>
float Run(Follower& f, const Settings& s, uint64_t from, uint64_t to, bool moving, F at,
          int* snaps = nullptr, bool* ended = nullptr, bool* started = nullptr) {
    float total = 0.0f;
    for (uint64_t t = from; t <= to; t += 11) {
        const Step step = f.Update(moving, at(t) * kRad, 0.011f, 1000 + t, s);
        if (step.snap != 0.0f) {
            total += step.snap / kRad;
            if (snaps) ++*snaps;
        }
        if (ended && step.ended) *ended = true;
        if (started && step.started) *started = true;
    }
    return total;
}

// A player in the room: the view's heading `room` (what the mod turns), the headset's own turn in
// the room `head` (what the player turns); the gaze is their sum. Each image his heading and the
// player's head from the functions (degrees, by ms since the start); every snap turns the room.
struct Player {
    float room = 0.0f;
    float gaze(float head) const { return Wrap((room + head) * kRad) / kRad; }
};

template <typename J, typename H>
float Sim(Follower& f, const Settings& s, Player& p, uint64_t from, uint64_t to, bool moving, J jin,
          H head, int* snaps = nullptr, bool* ended = nullptr) {
    float total = 0.0f;
    for (uint64_t t = from; t <= to; t += 11) {
        const Step step =
            f.Update(moving, jin(t) * kRad, 0.011f, 1000 + t, s, p.gaze(head(t)) * kRad);
        if (step.snap != 0.0f) {
            p.room = Wrap((p.room + step.snap / kRad) * kRad) / kRad;
            total += step.snap / kRad;
            if (snaps) ++*snaps;
        }
        if (ended && step.ended) *ended = true;
    }
    return total;
}

float Apart(float a, float b) { return std::fabs(Wrap((a - b) * kRad) / kRad); }

// The drawn body through a kill as TurnJin makes it (CameraProbe.cpp): the game's gate, the
// hand-back, the turn. `old`: as it was before KillReturn.h.
struct Body {
    tsv::nativefinisher::FinisherGate gate;
    tsv::nativeturn::BodyHeading heading;
    tsv::killreturn::BodyReturn back;
    tsv::killreturn::SharedTurn shared;
    bool old = false;
    float drawn = 0.0f;   // degrees, world
    float mostStep = 0.0f;  // the most it turned in one image, degrees
    int steps = 0, late = 0;
    explicit Body(bool o = false) : old(o) { gate.SetSmooth(true); }

    void Image(uint64_t now, bool move, float root, float gaze, uint64_t at,
               tsv::nativeturn::BodyMode mode, float dt) {
        float turn = heading.Update(root * kRad, gaze * kRad, mode, false, dt);
        gate.Update(move, false, dt);
        float shown = turn * gate.control();
        if (!old) {
            const auto out = back.Update(gate.finishing(), gate.control(), at, now, dt);
            if (out.step) turn = heading.FaceNow(root * kRad, gaze * kRad);
            steps += out.step;
            late += out.late;
            shown = shared.Update(turn, out.own);
        }
        const float next = root + shown / kRad;
        mostStep = std::fmax(mostStep, Apart(next, drawn));
        drawn = next;
    }
};

}  // namespace

int main() {
    // 1. The words.
    {
        Settings s = Parse("");
        Check("default on", s.on && Close(s.turnDeg, 45.0f) && s.fade);
        s = Parse("on\nmove_follow off\n");
        Check("move_follow off", !s.on);
        s = Parse("move_follow_turn 90 move_follow_fade off # move_follow off\n");
        Check("turn 90, no fade, the comment skipped", s.on && Close(s.turnDeg, 90.0f) && !s.fade);
        int bad = 0;
        s = Parse("move_follow_turn 5 move_follow maybe", &bad);
        Check("out of range and not understood keep the defaults",
              bad == 2 && s.on && Close(s.turnDeg, 45.0f));
        Check("IsWord", IsWord("move_follow") && IsWord("move_follow_turn") &&
                            IsWord("move_follow_fade") && IsWord("move_follow_mid") && !IsWord("follow"));
        const tsv::headwear::HeadView hv =
            tsv::headwear::ParseHeadView("on move_follow off move_follow_turn 60 move_follow_fade on");
        Check("the head view skips them", hv.on && hv.unknown == 0);
    }
    // 2. The kinds.
    {
        using tsv::gamemove::Kind;
        Check("kills followed", Follows(Kind::Finisher) && Follows(Kind::Execution) &&
                                    Follows(Kind::Assassination) && Follows(Kind::Backstab) &&
                                    Follows(Kind::EndSuffering) && Follows(Kind::TantoImpale) &&
                                    Follows(Kind::KageKubi));
        Check("others not", !Follows(Kind::Counter) && !Follows(Kind::DodgeDash) &&
                                !Follows(Kind::Standoff) && !Follows(Kind::Mushin) &&
                                !Follows(Kind::MushinDive) && !Follows(Kind::IaiCounter));
    }
    const Settings s = Parse("move_follow_mid on");  // the snaps of a whole move, checked below
    {
        // Still, the default (bout 374: "Animation needs to blink only twice"): a kill that turns him 100
        // and back never snaps in the middle, and the hand-back comes with the move's end.
        const Settings still = Parse("");
        Check("still: the default, and `move_follow_mid on` is not", still.Still() && !s.Still() && !(still == s));
        Check("still: with the view on his eyes it follows as before", !Parse("move_back_cm 0").Still());
        Follower f;
        Player p;
        int snaps = 0;
        bool ended = false;
        Sim(f, still, p, 0, 1500, true, [](uint64_t t) { return t < 700 ? t / 7.0f : 100.0f; },
            [](uint64_t) { return 0.0f; }, &snaps, &ended);
        StillEye e;
        const float jin[2] = {0.0f, 0.0f}, his[2] = {100.0f, 0.0f};
        float at[3] = {};
        Check("still eye: none before a move", !e.At(jin, his, at));
        e.Begin(jin, his, 0.0f, 160.0f, still);
        Check("still eye: behind the middle of the two, along the gaze",
              e.At(jin, his, at) && std::fabs(at[0] - (50.0f - still.viewBackCm - kPairBackCm)) < 0.01f &&
                  std::fabs(at[1]) < 0.01f && std::fabs(at[2] - 160.0f - still.viewUpCm) < 0.01f);
        const float round[2] = {60.0f, 50.0f};
        float there[3] = {};
        Check("still eye: it stands while they turn", e.At(round, his, there) && there[0] == at[0] && there[1] == at[1]);
        const float gone[2] = {300.0f, 0.0f}, hisGone[2] = {400.0f, 0.0f};
        Check("still eye: a pair that goes off takes it along",
              e.At(gone, hisGone, there) && std::fabs(there[0] - at[0] - (300.0f - kLeash)) < 0.5f);
        e.Begin(jin, nullptr, 0.0f, 160.0f, still);
        Check("still eye: nobody known: half a metre ahead", e.At(jin, nullptr, at) && std::fabs(at[0] - (50.0f - still.viewBackCm - kPairBackCm)) < 0.01f);
        e.End();
        Check("still eye: over", !e.At(jin, his, at));
        Check("still: no snap in the move", snaps == 0 && !ended && f.active());
        Sim(f, still, p, 1511, 1533, false, [](uint64_t) { return 100.0f; }, [](uint64_t) { return 0.0f; }, &snaps, &ended);
        Check("still: handed back with the end, the view never turned", snaps == 0 && ended && !f.active() && p.room == 0.0f);
        Check("still: how far apart is still measured", Close(f.stats().endApartDeg, 100.0f, 0.5f) &&
                                                            Close(f.stats().snappedDeg, 0.0f));
    }
    // 3. A small turn (30 deg) is never followed.
    {
        Follower f;
        int snaps = 0;
        bool started = false, ended = false;
        const float total = Run(f, s, 0, 1500, true,
                                [](uint64_t t) { return 10.0f + 30.0f * std::fmin(1.0f, t / 500.0f); },
                                &snaps, &ended, &started);
        Check("small: started", started && f.active());
        Check("small: no snap", snaps == 0 && total == 0.0f);
        Run(f, s, 1511, 2000, false, [](uint64_t) { return 40.0f; }, &snaps, &ended);
        Check("small: ended after the tail", ended && !f.active());
        Check("small: stats", Close(f.stats().turnedDeg, 30.0f, 0.1f) &&
                                  Close(f.stats().leftDeg, 30.0f, 0.1f) && f.stats().snaps == 0);
    }
    // 4. A 170 deg turn over 0.6 s, then still: one snap of the whole remainder once settled.
    {
        Follower f;
        int snaps = 0;
        const auto at = [](uint64_t t) { return -20.0f + 170.0f * std::fmin(1.0f, t / 600.0f); };
        float total = Run(f, s, 0, 2000, true, at, &snaps);
        Check("big: snapped", snaps >= 1);
        Check("big: the view on his heading", Close(total, 170.0f, 0.5f));
        Check("big: nothing left", Close(f.stats().turnedNowDeg, 170.0f, 0.5f));
        // No snap while he turns fast under twice the threshold: the first snap waited for
        // twice 45 (90) or the settle.
        Check("big: few snaps", snaps <= 2);
        bool ended = false;
        total += Run(f, s, 2011, 2600, false, [&](uint64_t) { return at(2000); }, &snaps, &ended);
        Check("big: no snap back at the hand-back", ended && Close(total, 170.0f, 0.5f));
        Check("big: stats", Close(f.stats().snappedDeg, 170.0f, 0.5f) &&
                                Close(f.stats().leftDeg, 0.0f, 0.5f) &&
                                Close(f.stats().mostTurnDeg, 170.0f, 0.5f));
    }
    // 5. A fast spin (360 deg/s for 1 s): snaps only at 90 or more left, kGapMs apart.
    {
        Follower f;
        Settings fast = s;
        uint64_t lastSnap = 0;
        bool gapOk = true, sizeOk = true;
        int snaps = 0;
        for (uint64_t t = 0; t <= 1000; t += 11) {
            const Step step = f.Update(true, Wrap(360.0f * t / 1000.0f * kRad), 0.011f, 5000 + t, fast);
            if (step.snap != 0.0f) {
                ++snaps;
                if (lastSnap && 5000 + t - lastSnap < kGapMs) gapOk = false;
                if (std::fabs(step.snap / kRad) < 90.0f - 0.5f) sizeOk = false;
                lastSnap = 5000 + t;
            }
        }
        Check("spin: some snaps", snaps >= 2 && snaps <= 4);
        Check("spin: kGapMs apart", gapOk);
        Check("spin: only big ones while fast", sizeOk);
    }
    // 6. A second move in the tail goes on with the same follow.
    {
        Follower f;
        bool started = false, ended = false;
        Run(f, s, 0, 300, true, [](uint64_t) { return 0.0f; }, nullptr, &ended, &started);
        Run(f, s, 311, 500, false, [](uint64_t) { return 0.0f; }, nullptr, &ended);
        Check("tail: still on in the tail", f.active() && !ended);
        bool again = false;
        Run(f, s, 511, 800, true, [](uint64_t) { return 0.0f; }, nullptr, &ended, &again);
        Check("tail: a new move goes on", f.active() && !again && !ended);
    }
    // 7. Off, and turned off in a follow.
    {
        Follower f;
        Settings off = s;
        off.on = false;
        int snaps = 0;
        bool started = false;
        Run(f, off, 0, 1000, true, [](uint64_t t) { return 180.0f * t / 1000.0f; }, &snaps,
            nullptr, &started);
        Check("off: nothing", !started && snaps == 0 && !f.active());
        Run(f, s, 0, 100, true, [](uint64_t) { return 0.0f; });
        const Step step = f.Update(true, 100.0f * kRad, 0.011f, 2000, off);
        Check("off in a follow: ends at once, no snap", step.ended && step.snap == 0.0f && !f.active());
    }
    // 8. Rebase, the wrap, an unread heading.
    {
        Follower f;
        Run(f, s, 0, 100, true, [](uint64_t) { return 170.0f; });
        // Across +-180: from 170 to -150 is +40, under the threshold.
        int snaps = 0;
        Run(f, s, 111, 900, true, [](uint64_t) { return -150.0f; }, &snaps);
        Check("wrap: 170 to -150 is 40 deg, no snap", snaps == 0 &&
                                                         Close(f.stats().turnedNowDeg, 40.0f, 0.1f));
        f.Rebase(-150.0f * kRad);
        Run(f, s, 911, 1500, true, [](uint64_t) { return -150.0f + 30.0f; }, &snaps);
        Check("rebase: measured from there", snaps == 0 && Close(f.stats().turnedNowDeg, 30.0f, 0.1f));
        const Step nan = f.Update(true, NAN, 0.011f, 3000, s);
        Check("unread: no snap, still on", nan.snap == 0.0f && f.active());
        Follower g;
        const Step none = g.Update(true, NAN, 0.011f, 1000, s);
        Check("unread at the start: not started", !none.started && !g.active());
    }

    // 9. The start's alignment by the player's gaze: the headset test of 2026-12-15 13:21-13:24.
    //    The logged "apart" was against the room's heading (63.8 deg in all three backstabs); the
    //    gaze (his heading plus 'turn:' view-root just after) was within 21 deg: no alignment.
    {
        struct Case { const char* name; float jin; float viewRoot; };
        const Case cases[] = {{"13:21:21 finisher", -102.7f, -6.0f},
                              {"13:23:58 backstab", -111.5f, 7.0f},
                              {"13:24:21 backstab", -108.6f, 5.0f},
                              {"13:24:28 backstab", -55.5f, -21.0f}};
        for (const Case& c : cases) {
            Follower f;
            const Step step = f.Update(true, c.jin * kRad, 0.011f, 1000, s, (c.jin + c.viewRoot) * kRad);
            char name[96];
            std::snprintf(name, sizeof(name), "replay %s: gaze near him, no snap", c.name);
            Check(name, step.started && step.snap == 0.0f &&
                            Close(f.stats().startApartDeg, -c.viewRoot, 0.1f));
            // Against the room's heading (63.8) it would have spun the player round: never used.
            Follower g;
            const Step wrong = g.Update(true, c.jin * kRad, 0.011f, 1000, s, 63.8f * kRad);
            std::snprintf(name, sizeof(name), "replay %s: the room's heading would snap", c.name);
            Check(name, std::fabs(wrong.snap / kRad) >= 45.0f);
        }
        // A front kill where the game turned him 120 deg before the hook saw the move.
        Follower f;
        const Step step = f.Update(true, 30.0f * kRad, 0.011f, 1000, s, -90.0f * kRad);
        Check("front: aligned at start by 120", step.started && Close(step.snap / kRad, 120.0f, 0.1f) &&
                                                   Close(f.stats().alignedDeg, 120.0f, 0.1f) &&
                                                   f.stats().snaps == 1);
        // Then his turn since the start is followed as before, the gap kept after the alignment.
        int snaps = 0;
        Run(f, s, 11, 300, true, [](uint64_t) { return 30.0f + 60.0f; }, &snaps);
        Check("front: the gap after the alignment", snaps == 0);
        Run(f, s, 311, 1000, true, [](uint64_t) { return 30.0f + 60.0f; }, &snaps);
        Check("front: then the turn since the start", snaps == 1 &&
                                                         Close(f.stats().snappedDeg, 180.0f, 0.5f));
        // No gaze known: no alignment.
        Follower g;
        Check("no gaze: no alignment", g.Update(true, 0.0f, 0.011f, 1000, s).snap == 0.0f);
    }
    // 10. The head lead.
    {
        HeadLead lead;
        float out[3];
        const float neck[3] = {0.0f, 0.0f, 150.0f};
        float headAt[3] = {0.0f, 0.0f, 160.0f};
        float moved = lead.Update(true, headAt, neck, 0.0f, 0.011f, out);
        Check("lead: nothing at the start", Close(moved, 0.0f));
        // He bends: the head 20 cm forward and 10 down from the neck (heading 0: forward +X).
        headAt[0] = 20.0f;
        headAt[2] = 150.0f;
        for (int i = 0; i < 30; ++i) moved = lead.Update(true, headAt, neck, 0.0f, 0.011f, out);
        Check("lead: eased in, the bend taken", Close(out[0], 20.0f, 0.05f) && Close(out[2], -10.0f, 0.05f) &&
                                                   Close(moved, std::sqrt(500.0f), 0.05f));
        // He turns 90 deg with the same bend in his frame: the lead turns with him, no more.
        const float turned[3] = {0.0f, 20.0f, 150.0f};
        lead.Update(true, turned, neck, 90.0f * kRad, 0.011f, out);
        Check("lead: in his frame", Close(out[0], 0.0f, 0.05f) && Close(out[1], 20.0f, 0.05f) &&
                                        Close(out[2], -10.0f, 0.05f));
        // A wild read is held to kLeadMostCm.
        const float far[3] = {300.0f, 0.0f, 160.0f};
        moved = lead.Update(true, far, neck, 0.0f, 0.011f, out);
        Check("lead: at most kLeadMostCm", Close(moved, kLeadMostCm, 0.05f));
        // The move lets go: the last held, eased out over kLeadOutS, then forgotten.
        lead.Update(true, headAt, neck, 0.0f, 0.011f, out);
        moved = lead.Update(false, headAt, neck, 0.0f, 0.1f, out);
        Check("lead: easing out", moved > 0.0f && moved < std::sqrt(500.0f));
        for (int i = 0; i < 10; ++i) moved = lead.Update(false, headAt, neck, 0.0f, 0.1f, out);
        Check("lead: gone", Close(moved, 0.0f) && !lead.busy());
        // A new move takes its own reference.
        const float other[3] = {5.0f, 0.0f, 158.0f};
        moved = lead.Update(true, other, neck, 0.0f, 0.011f, out);
        Check("lead: a new reference", Close(moved, 0.0f));
        // An unread head while following: nothing new, the last kept.
        const float bad[3] = {NAN, 0.0f, 0.0f};
        moved = lead.Update(true, bad, neck, 0.0f, 0.011f, out);
        Check("lead: unread kept", std::isfinite(moved));
    }
    // 11. The words: move_follow_head.
    {
        Check("head default on", Parse("").head);
        Check("head off", !Parse("move_follow_head off").head && IsWord("move_follow_head"));
        Check("the head view skips it", tsv::headwear::ParseHeadView("move_follow_head off").unknown == 0);
    }

    // 12. The heading math: wrap, sign, the gaze and the room's heading.
    {
        Check("wrap 190 is -170", Close(Wrap(190.0f * kRad) / kRad, -170.0f, 0.01f));
        Check("wrap -190 is 170", Close(Wrap(-190.0f * kRad) / kRad, 170.0f, 0.01f));
        Check("wrap 540 is +-180", Close(std::fabs(Wrap(540.0f * kRad) / kRad), 180.0f, 0.01f));
        Check("wrap NaN is 0", Wrap(NAN) == 0.0f);
        Check("gaze turn: 17 onto 108 is +91 (left)",
              Close(GazeTurn(108.0f * kRad, 17.0f * kRad) / kRad, 91.0f, 0.01f));
        Check("gaze turn: 108 onto 17 is -91 (right)",
              Close(GazeTurn(17.0f * kRad, 108.0f * kRad) / kRad, -91.0f, 0.01f));
        Check("gaze turn: across 180 the short way (170 onto -170 is +20)",
              Close(GazeTurn(-170.0f * kRad, 170.0f * kRad) / kRad, 20.0f, 0.01f));
        Check("gaze turn: unknown is none", GazeTurn(NAN, 1.0f) == 0.0f && GazeTurn(1.0f, NAN) == 0.0f);
        // The room's heading for a gaze: the headset's turn in the room kept.
        const float room = RoomForGaze(108.0f * kRad, -52.2f * kRad, 38.6f * kRad) / kRad;
        Check("room for gaze: the headset's -90.8 kept",
              Close(Wrap((room - 90.8f) * kRad) / kRad, 108.0f, 0.05f));
        Check("room for gaze: no gaze, the target", Close(RoomForGaze(1.0f, NAN, 0.3f), 1.0f, 1e-5f));
    }
    // 13. Genjutsu's swap replayed (tsushimavr.2.log 09:43:07): the room's heading 38.6, the
    //     headset turned -90.8 in the room, Jin placed facing 107.8 at the swap.
    {
        const float head = -90.8f, was = 38.6f, facing = 107.8f;
        // The old way: the room's heading on him, the gaze 91 deg off ("the player's gaze 17.0").
        Check("swap, the old way: the gaze 91 deg off", Close(Apart(facing + head, facing), 90.8f, 0.05f));
        const float room = RoomForGaze(facing * kRad, (was + head) * kRad, was * kRad) / kRad;
        Check("swap: the gaze on him", Apart(room + head, facing) < 0.05f);
        // Then the game's kill from behind turns him a little more (108 -> 123): no snap needed.
        Follower f;
        Player p;
        p.room = room;
        int snaps = 0;
        Sim(f, s, p, 0, 3000, true,
            [&](uint64_t t) { return facing + 15.0f * std::fmin(1.0f, t / 1000.0f); },
            [&](uint64_t) { return head; }, &snaps);
        Check("swap: the kill followed with no snap, the gaze on him",
              snaps == 0 && Apart(p.gaze(head), 122.8f) < 16.0f);
    }
    // 14. No turn applied twice: he turns +110 over the move (09:43:07's backstab), the player's
    //     head still: the view turns 110 in all, the gaze ends on him, the backwards check never
    //     adds to the turn snaps.
    {
        Follower f;
        Player p;
        p.room = 24.0f;
        int snaps = 0;
        bool ended = false;
        const auto jin = [](uint64_t t) { return 24.0f + 110.0f * std::fmin(1.0f, t / 1200.0f); };
        const auto still = [](uint64_t) { return 0.0f; };
        float total = Sim(f, s, p, 0, 3400, true, jin, still, &snaps);
        total += Sim(f, s, p, 3411, 4000, false, [&](uint64_t) { return jin(3400); }, still,
                     &snaps, &ended);
        // What the view took plus what is left under the threshold is his turn: once, not twice.
        Check("twice: the view turned his turn, once",
              Close(total + f.stats().leftDeg, 110.0f, 1.0f) && total > 45.0f && total < 111.0f);
        Check("twice: the gaze within the threshold of him at the end",
              ended && Apart(p.gaze(0.0f), 134.0f) < 45.0f &&
                  Close(Apart(p.gaze(0.0f), 134.0f), std::fabs(f.stats().leftDeg), 1.0f));
        Check("twice: no end snap", Close(f.stats().endAlignedDeg, 0.0f));
        // The same with the sign the other way, across +-180.
        Follower g;
        Player q;
        q.room = 170.0f;
        const auto right = [](uint64_t t) { return 170.0f - 130.0f * std::fmin(1.0f, t / 900.0f); };
        total = Sim(g, s, q, 0, 3000, true, right, still);
        total += Sim(g, s, q, 3011, 3600, false, [&](uint64_t) { return right(3000); }, still);
        Check("twice: the other way, -130 once",
              Close(total + g.stats().leftDeg, -130.0f, 1.0f) && total < -45.0f &&
                  total > -131.0f && Apart(q.gaze(0.0f), 40.0f) < 45.0f);
    }
    // 15. The gaze backwards in the move (tsushimavr.9.log 14:46:07: view-root -151 deg, no snap):
    //     aligned at once, and his turn after is measured from there.
    {
        Follower f;
        Player p;
        p.room = -91.3f;
        int snaps = 0;
        // The player's head turns 151 deg right over 0.5 s, 1 s in; he stands at -91.3, then
        // turns +60 at 2 s.
        const auto head = [](uint64_t t) {
            return t < 1000 ? 0.0f : -151.0f * std::fmin(1.0f, (t - 1000) / 500.0f);
        };
        const auto jin = [](uint64_t t) {
            return -91.3f + (t < 2000 ? 0.0f : 60.0f * std::fmin(1.0f, (t - 2000) / 300.0f));
        };
        Sim(f, s, p, 0, 1990, true, jin, head, &snaps);
        Check("backwards: one alignment", snaps == 1 && f.stats().backSnaps == 1 &&
                                              f.stats().lastWhy == 'B');
        Check("backwards: the gaze within backDeg of him",
              Apart(p.gaze(head(1990)), jin(1990)) < 90.0f);
        Sim(f, s, p, 2001, 3500, true, jin, head, &snaps);
        // His +60 with the gaze 61 aside: past backDeg (aligned) or followed, one snap either way.
        Check("backwards: then his turn once more, not twice",
              snaps == 2 && Apart(p.gaze(head(3500)), jin(3500)) < 90.0f);
        // A look aside under backDeg (60 deg) is the player's own: never snapped.
        Follower g;
        Player q;
        int none = 0;
        Sim(g, s, q, 0, 2000, true, [](uint64_t) { return 0.0f; },
            [](uint64_t t) { return t < 500 ? 0.0f : 60.0f; }, &none);
        Check("backwards: a look aside of 60 kept", none == 0);
    }
    // 16. The hand-back aligns a gaze backwards from his heading at the let-go; one aside is kept.
    {
        Follower f;
        Player p;
        bool ended = false;
        int snaps = 0;
        Sim(f, s, p, 0, 1000, true, [](uint64_t) { return 0.0f; }, [](uint64_t) { return 0.0f; });
        // The player turns round in the tail (no check there), the end aligns it.
        Sim(f, s, p, 1011, 1600, false, [](uint64_t) { return 0.0f; },
            [](uint64_t t) { return t < 1100 ? 0.0f : 150.0f; }, &snaps, &ended);
        Check("end: aligned", ended && snaps == 1 && f.stats().lastWhy == 'E' &&
                                  Close(f.stats().endAlignedDeg, -150.0f, 0.5f) &&
                                  Close(f.stats().endApartDeg, -150.0f, 0.5f));
        Check("end: the gaze on him", Apart(p.gaze(150.0f), 0.0f) < 0.5f &&
                                          Close(f.stats().endGazeDeg, 0.0f, 0.5f));
        Follower g;
        Player q;
        int aside = 0;
        Sim(g, s, q, 0, 1000, true, [](uint64_t) { return 0.0f; }, [](uint64_t) { return 0.0f; });
        Sim(g, s, q, 1011, 1600, false, [](uint64_t) { return 0.0f; },
            [](uint64_t) { return 50.0f; }, &aside, &ended);
        Check("end: 50 aside kept", aside == 0 && Close(g.stats().endApartDeg, -50.0f, 0.5f));
        // Turned off: no alignment at the end.
        Follower h;
        Settings off = s;
        Run(h, s, 0, 100, true, [](uint64_t) { return 0.0f; });
        off.on = false;
        const Step step = h.Update(true, 0.0f, 0.011f, 2000, off, 170.0f * kRad);
        Check("end: off, no alignment", step.ended && step.snap == 0.0f);
    }
    // 17. The tail holds his heading at the let-go: the body turning to the view after the move
    //     is not chased (it would turn the view away from the body turning to it).
    {
        Follower f;
        Player p;
        int snaps = 0;
        bool ended = false;
        Sim(f, s, p, 0, 1000, true, [](uint64_t) { return 30.0f; }, [](uint64_t) { return -30.0f; });
        Sim(f, s, p, 1011, 1600, false, [](uint64_t t) { return 30.0f - 60.0f * std::fmin(1.0f, (t - 1011) / 200.0f); },
            [](uint64_t) { return -30.0f; }, &snaps, &ended);
        Check("tail: not chased", ended && snaps == 0 && Close(f.stats().endHisDeg, 30.0f, 0.1f) &&
                                      Close(f.stats().turnedDeg, 0.0f, 0.1f));
    }
    // 18. The HEADINGS line and move_follow_back.
    {
        Follower f;
        Player p;
        const auto jin = [](uint64_t t) { return 24.0f + 110.0f * std::fmin(1.0f, t / 1200.0f); };
        Sim(f, s, p, 0, 3000, true, jin, [](uint64_t) { return 17.0f - 24.0f; });
        Sim(f, s, p, 3011, 3600, false, [&](uint64_t) { return jin(3000); },
            [](uint64_t) { return 17.0f - 24.0f; });
        char line[512];
        Headings(f.stats(), line, sizeof(line));
        Check("headings: start, snaps and end in one line",
              std::strstr(line, "start his 24 gaze -7") && !std::strstr(line, "snaps none") &&
                  std::strstr(line, "; end his 134") && !std::strchr(line, '\n'));
        char tiny[16];
        Headings(f.stats(), tiny, sizeof(tiny));
        Check("headings: a small buffer is cut, ended", std::strlen(tiny) < sizeof(tiny));
        Check("back default 90", Close(Parse("").backDeg, 90.0f));
        Check("back 120", Close(Parse("move_follow_back 120").backDeg, 120.0f));
        int bad = 0;
        Check("back 30 refused", Close(Parse("move_follow_back 30", &bad).backDeg, 90.0f) && bad == 1);
        Check("back is a word, skipped by the head view",
              IsWord("move_follow_back") &&
                  tsv::headwear::ParseHeadView("move_follow_back 120").unknown == 0);
    }

    // 19. The move's view (owner 12:20 "back it up a bit so the tilt is slightly down"): the
    //     words, the offset and the room's pitch, the ease within the fade, exactly gone after.
    {
        Settings d = Parse("");
        Check("view: defaults 40 back, 20 up, 12 down",
              Close(d.viewBackCm, 65.0f) && Close(d.viewUpCm, 8.0f) && Close(d.viewTiltDeg, 12.0f));
        int bad = 0;
        d = Parse("move_back_cm 50 move_up_cm 25 move_tilt_deg 15", &bad);
        Check("view: words", bad == 0 && Close(d.viewBackCm, 50.0f) && Close(d.viewUpCm, 25.0f) &&
                                 Close(d.viewTiltDeg, 15.0f));
        d = Parse("move_back_cm 200 move_tilt_deg -5 move_up_cm x", &bad);
        Check("view: out of range kept", bad == 3 && Close(d.viewBackCm, 65.0f) &&
                                             Close(d.viewTiltDeg, 12.0f) && Close(d.viewUpCm, 8.0f));
        Check("view: words skipped by the head view",
              IsWord("move_back_cm") && IsWord("move_up_cm") && IsWord("move_tilt_deg") &&
                  tsv::headwear::ParseHeadView("move_back_cm 40 move_up_cm 20 move_tilt_deg 12").unknown == 0);
        // Facing +Y (90 deg): back is -Y, the forward goes down by the tilt, the left stays level.
        float v[16] = {0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1, 0, 100, 200, 150, 1};
        ApplyMoveView(v, 90.0f * kRad, 40.0f, 20.0f, 12.0f * kRad);
        Check("view: back along his heading and up",
              Close(v[12], 100.0f, 0.01f) && Close(v[13], 160.0f, 0.01f) && Close(v[14], 170.0f, 0.01f));
        Check("view: forward pitched 12 down, the same heading",
              Close(std::atan2(-v[2], std::hypot(v[0], v[1])) / kRad, 12.0f, 0.01f) &&
                  Close(std::atan2(v[1], v[0]) / kRad, 90.0f, 0.01f));
        Check("view: the left axis level (no roll)", Close(v[6], 0.0f, 1e-5f) && Close(v[4], -1.0f, 1e-5f));
        Check("view: still orthonormal",
              Close(v[0] * v[8] + v[1] * v[9] + v[2] * v[10], 0.0f, 1e-5f) &&
                  Close(v[8] * v[8] + v[9] * v[9] + v[10] * v[10], 1.0f, 1e-5f));
        // A headset looking 40 deg down already: the room's pitch adds, the head's own kept.
        const float p = 40.0f * kRad;
        float h[16] = {std::cos(p), 0, -std::sin(p), 0, 0, 1, 0, 0, std::sin(p), 0, std::cos(p), 0, 0, 0, 0, 1};
        ApplyMoveView(h, 0.0f, 0.0f, 0.0f, 12.0f * kRad);
        Check("view: the head's pitch kept, the room's added",
              Close(std::atan2(-h[2], std::hypot(h[0], h[1])) / kRad, 52.0f, 0.01f));
        float same[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 5, 6, 7, 1};
        ApplyMoveView(same, 0.3f, 0.0f, 0.0f, 0.0f);
        Check("view: all zero changes nothing", same[0] == 1.0f && same[12] == 5.0f && same[14] == 7.0f);
        // The ease: nothing before the fade is black (40 ms), all by 120 ms, then exactly 0 after.
        MoveViewEase e;
        bool changed = false;
        float w = e.Update(true, 0.011f, &changed);
        Check("ease: the change seen, nothing yet", changed && w == 0.0f);
        float at35 = 0.0f, at125 = 0.0f;
        for (int ms = 11; ms <= 130; ms += 11) {
            w = e.Update(true, 0.011f, &changed);
            if (ms <= 35) at35 = w;
            if (ms >= 121 && at125 == 0.0f) at125 = w;
        }
        Check("ease: still under the fade's black", at35 == 0.0f && at125 == 1.0f && w == 1.0f);
        e.Update(false, 0.011f, &changed);
        Check("ease out: the change seen", changed);
        for (int i = 0; i < 12; ++i) w = e.Update(false, 0.011f, &changed);
        Check("ease out: exactly gone", w == 0.0f && !changed);
        // Wanted again half way out: from where it is, no jump.
        e.Update(true, 0.011f);
        for (int i = 0; i < 12; ++i) e.Update(true, 0.011f);
        e.Update(false, 0.011f);
        for (int i = 0; i < 7; ++i) e.Update(false, 0.011f);
        const float mid = e.weight();
        const float back = e.Update(true, 0.011f);
        Check("ease: turned again mid-way, no jump", mid > 0.0f && mid < 1.0f && Close(back, mid, 1e-6f));
    }

    // 20. His head in the view (owner ~13:00): shown only while the view is moved, from inside the
    //     fade's black (not before 40 ms) until it is back (hidden again by 120 ms of the out-fade).
    {
        MoveViewEase e;
        bool shownEarly = false;
        int ms = 0;
        for (; ms <= 33; ms += 11) shownEarly |= MoveViewShowsHead(e.Update(true, ms ? 0.011f : 0.0f));
        Check("head: not shown before the fade is black", !shownEarly);
        for (; ms <= 132; ms += 11) e.Update(true, 0.011f);
        Check("head: shown while the view is backed up", MoveViewShowsHead(e.weight()));
        bool hiddenEarly = false;
        e.Update(false, 0.011f);
        for (int t = 11; t <= 33; t += 11) hiddenEarly |= !MoveViewShowsHead(e.Update(false, 0.011f));
        Check("head: still shown while the view is still out (fade going black)", !hiddenEarly);
        for (int t = 44; t <= 132; t += 11) e.Update(false, 0.011f);
        Check("head: hidden again once the view is back, inside the fade",
              !MoveViewShowsHead(e.weight()) && e.weight() == 0.0f);
    }

    using tsv::nativeturn::BodyMode;
    namespace kr = tsv::killreturn;
    // 21. No kill turns the view: any start, any turn, both ways round, past half a circle.
    {
        const Settings still;
        bool turned = false, ended = true;
        for (int apart = -180; apart <= 180; apart += 45) {
            for (int spin = -360; spin <= 360; spin += 60) {
                Follower f;
                Player p;
                bool over = false;
                const auto jin = [&](uint64_t t) {
                    return static_cast<float>(apart) + spin * std::fmin(1.0f, t / 900.0f);
                };
                const auto head = [](uint64_t) { return 0.0f; };
                Sim(f, still, p, 0, 1600, true, jin, head);
                Sim(f, still, p, 1611, 2200, false, jin, head, nullptr, &over);
                turned |= p.room != 0.0f || f.stats().snaps != 0;
                ended &= over;
            }
        }
        Check("still: no kill ever turns the view", !turned && ended);
    }
    // 22. Bout 405, 18:13:54: the gaze at -143, his root from -156 round by 120 (175 at most), handed
    //     back after 1.67 s, 30 images a second. The body is on the gaze inside the blink and stays;
    //     as it was, it came round in sight.
    for (int which = 0; which < 3; ++which) {
        const BodyMode after = which == 2 ? BodyMode::Game : which == 1 ? BodyMode::Standing : BodyMode::Walking;
        const auto root = [](float s) {
            return s < 1.0f ? -156.0f + 175.0f * s : s < 1.6f ? 19.0f - 92.0f * (s - 1.0f) : -36.0f;
        };
        const float gaze = -143.0f, dt = 0.033f;
        const uint64_t over = 1000 + 1670;
        Body now, was(true);
        for (Body* b : {&now, &was}) {
            for (int i = 0; i < 40; ++i) {
                b->Image(100 + i, false, -156.0f, gaze, 0, BodyMode::Standing, dt);
            }
        }
        float seenNow = 0.0f, seenWas = 0.0f, inMove = 0.0f;
        for (float s = 0.0f; s < 4.0f; s += dt) {
            const uint64_t t = 1000 + static_cast<uint64_t>(s * 1000.0f);
            const bool move = t < over;
            const uint64_t at = move ? 0 : over;
            for (Body* b : {&now, &was}) {
                b->Image(t, move, root(s), gaze, at, move ? BodyMode::Walking : after, dt);
            }
            if (move && s > 0.3f) inMove = std::fmax(inMove, Apart(now.drawn, root(s)));
            if (t >= over + 120 && t < over + 1200) {  // the black is over, before any later settling
                seenNow = std::fmax(seenNow, Apart(now.drawn, gaze));
                seenWas = std::fmax(seenWas, Apart(was.drawn, gaze));
            }
        }
        Check("hand-back: in the move the body is wholly the game's", inMove < 0.01f);
        Check("hand-back: turned once, in the black", now.steps == 1 && now.late == 0);
        Check("hand-back: on the gaze from then on", seenNow < 1.0f);
        Check("hand-back: it was not before", seenWas > 60.0f);
    }
    // 23. When the body is taken: a chained kill, one before the black, another move, a late one.
    {
        kr::BodyReturn b;
        Check("return: nothing handed back: the ease's share", b.Update(false, 0.4f, 0, 1000, 0.011f).own == 0.4f);
        b.Update(true, 0.0f, 0, 1500, 0.011f);
        Check("return: not in the fade before its black",
              !b.Update(false, 0.0f, 2000, 2020, 0.011f).step && b.Update(false, 0.1f, 2000, 2030, 0.011f).own == 0.1f);
        auto o = b.Update(false, 0.1f, 2000, 2055, 0.011f);
        Check("return: whole in the black", o.step && o.own == 1.0f);
        o = b.Update(false, 0.2f, 2000, 2066, 0.011f);
        Check("return: once, and it stays whole", !o.step && o.own == 1.0f);
        // Chained: the next kill's view goes in while the arms still come back.
        float before = 1.0f, most = 0.0f;
        for (int i = 0; i < 20; ++i) {
            o = b.Update(true, 0.0f, 0, 2300 + i * 11, 0.011f);
            most = std::fmax(most, before - o.own);
            before = o.own;
        }
        Check("return: a chained kill takes it without a jump", most < 0.08f && before == 0.0f);
        o = b.Update(false, 0.0f, 3000, 3060, 0.011f);
        Check("return: and gives it back in its own blink", o.step && o.own == 1.0f);
        // Over before its black came: the next kill's hand-back is the one that counts.
        kr::BodyReturn c;
        c.Update(false, 0.0f, 5000, 5010, 0.011f);
        Check("return: a kill at once after: no turn in it", !c.Update(true, 0.0f, 0, 5055, 0.011f).step);
        // Another of the game's moves holds him past the black (a pair right after the kill).
        kr::BodyReturn d;
        d.Update(true, 0.0f, 7000, 7060, 0.011f);
        o = d.Update(false, 0.3f, 7000, 7400, 0.011f);
        Check("return: too late to be hidden: the ease, and said", !o.step && o.late && o.own == 0.3f);
        Check("return: said once", !d.Update(false, 0.4f, 7000, 7411, 0.011f).late);
        // A gap (a load) in it: no step long after.
        kr::BodyReturn e;
        e.Update(false, 0.0f, 9000, 9010, 0.011f);
        Check("return: after a load, no turn", !e.Update(false, 1.0f, 9000, 12000, 0.6f).step);
    }
    // 24. Half a circle: his root goes on turning past it while the arms' ease has a part of the turn.
    {
        kr::SharedTurn t;
        float last = 0.0f, most = 0.0f;
        for (int i = 0; i <= 100; ++i) {
            const float turn = (150.0f + 0.6f * i) * kRad;  // 150 to 210
            const float own = 1.0f - 0.5f * i / 100.0f;
            const float shown = t.Update(kr::Wrap(turn), own) / kRad;
            if (i) most = std::fmax(most, Apart(shown, last));
            last = shown;
        }
        Check("shared: no jump past half a circle", most < 2.0f && Close(last, 105.0f, 0.5f));
        Check("shared: whole again, the same way", Apart(t.Update(-150.0f * kRad, 1.0f) / kRad, 210.0f) < 0.01f);
        Check("shared: none", t.Update(1.0f, 0.0f) == 0.0f && t.Update(NAN, 0.5f) == 0.0f);
    }
    // 25. The player's own turn in a kill: the game's camera swings 91 degrees by itself in a second.
    {
        tsv::cameramath::ViewHeading v;
        v.Update(-131.0f * kRad, false, 10.0f * kRad);
        const auto run = [&](float stick, float perImage) {
            const float from = v.Turn(0.0f);
            static float camera = -131.0f;
            for (int i = 0; i < 90; ++i) {
                camera += perImage;
                const float part = kr::PlayerPart(v.GameTurn(camera * kRad), stick, 0.011f);
                v.Update(camera * kRad, false, 0.0f);
                v.Turn(part);
            }
            return Wrap(v.Turn(0.0f) - from) / kRad;
        };
        Check("own turn: none without the stick", Close(run(0.0f, 1.0f), 0.0f, 0.01f));
        Check("own turn: none against the stick", Close(run(1.0f, 1.0f), 0.0f, 0.01f));
        Check("own turn: the stick's way counts", Close(run(1.0f, -1.0f), -90.0f, 0.1f));
        Check("own turn: a cut of the camera does not",
              std::fabs(kr::PlayerPart(120.0f * kRad, -1.0f, 0.011f)) / kRad < 4.1f);
        Check("own turn: before the first image, nothing", tsv::cameramath::ViewHeading().GameTurn(1.0f) == 0.0f);
    }
    // 26. The log's watch: when the body and the gaze agreed, and the way he went for the stick.
    {
        kr::ReturnWatch w;
        const float still[2] = {0.0f, 0.0f};
        Check("watch: off", !w.Update(5, 0.0f, 0.0f, false, 0.0f, still));
        w.Start(1000);
        bool done = false;
        for (uint64_t t = 1000; t <= 3010 && !done; t += 11) {
            const float body = t < 1055 ? 100.0f : 0.0f;
            const float s = t < 1300 ? 0.0f : (t - 1300) * 0.3f;
            const float at[2] = {-s * std::sin(5.0f * kRad), s * std::cos(5.0f * kRad)};
            done = w.Update(t, 0.0f, body * kRad, t >= 1300, 90.0f * kRad, at);
        }
        Check("watch: over after its time", done && !w.on());
        Check("watch: agreed in the blink", w.agreedMs >= 55 && w.agreedMs < 80 && w.mostSeenDeg == 0.0f);
        Check("watch: he went 5 deg off the stick's way", w.walkMs > 400 && Close(w.walkOffDeg, 5.0f, 0.1f));
        w.Start(5000);
        w.Update(5300, 0.0f, 100.0f * kRad, false, 0.0f, still);
        Check("watch: a body that comes round late is said", w.agreedMs == -1 && Close(w.mostSeenDeg, 100.0f, 0.1f));
    }

    std::printf("move_follow_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
