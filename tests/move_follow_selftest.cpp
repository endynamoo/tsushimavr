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

#include <cmath>
#include <cstdio>

#include "game/Headwear.h"
#include "game/MoveFollow.h"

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
                            IsWord("move_follow_fade") && !IsWord("follow"));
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
    const Settings s;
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

    std::printf("move_follow_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
