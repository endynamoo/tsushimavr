// Offline checks for the climbing signal (src/game/NativeClimb.h).
//
//   build\bin\native_climb_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "game/Broken.h"
#include "game/GameMove.h"
#include "game/NativeClimb.h"
#include "game/NativeFinisher.h"

using namespace tsv::nativeclimb;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok, float value = 0.0f) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s value=%.5f\n", name, value);
    }
}

}  // namespace

// Finishers: the game takes his body, gives it back, and never keeps it past kLongest.
// The game's own moves (GameMove.h), with each kind's timing.
void TestGameMove() {
    using namespace tsv::gamemove;
    {
        GameMove m;
        m.Start(Kind::DodgeDash, 1000, 150.0f);
        Check("move: a dash strike waits past 0.8 s",
              m.Update(1850, 150.0f) == Event::Nothing && m.running());
        Check("move: and lands at 0.85 s", m.Update(1860, 87.6f) == Event::Landed &&
                                              m.landedAfter() == 860);
        Check("move: it plays out", m.Update(2800, 87.6f) == Event::Nothing && m.running());
        Check("move: then the player has him", m.Update(2900, 87.6f) == Event::Done && !m.running());
        Check("move: the dash moves Jin itself", !ProfileOf(Kind::DodgeDash).pulls);
        Check("jin: downed at no health is not dead (bout 202)", !tsv::gamemove::JinDead(true, 2, 0.0f));
        Check("jin: alive at no health is not dead", !tsv::gamemove::JinDead(true, 0, 0.0f));
        Check("jin: the game's dead is dead", tsv::gamemove::JinDead(true, 3, 0.0f));
        Check("jin: unread life: no health is dead", tsv::gamemove::JinDead(false, 0, 0.0f));
        Check("jin: unread life: health is alive", !tsv::gamemove::JinDead(false, 0, 1.0f));
    }
    {
        GameMove m;
        m.Start(Kind::Finisher, 1000, 10.0f);
        Check("move: a finisher that misses", m.Update(1460, 10.0f) == Event::Missed && !m.running());
    }
    // Jin's action after X (bouts 13 to 22, the state records): in every landing it changed
    // within 68 ms, in no miss within 119 ms.
    {
        const auto play = [](int64_t before, int64_t after, uint32_t changeMs, uint32_t landMs,
                             float health, uint64_t* endedAt) {
            GameMove m;
            m.Start(Kind::Finisher, 1000, health, before);
            for (uint64_t t = 1000; t <= 1000 + 2000; t += 2) {  // the camera update
                const uint64_t in = t - 1000;
                const int64_t action = in >= changeMs ? after : before;
                const float now = in >= landMs ? 0.0f : health;
                const Event e = m.Update(t, now, action);
                if (e != Event::Nothing) {
                    *endedAt = in;
                    return e;
                }
            }
            *endedAt = 0;
            return Event::Nothing;
        };
        uint64_t at = 0;
        // bout 13, swing 28: 0x3C7 to 0x40C by 55 ms, the kill at 250 ms.
        Check("start: a finisher whose X started lands",
              play(0x3C7, 0x40C, 55, 250, 13.44f, &at) == Event::Landed && at == 250);
        // The slowest landing: changed by 68 ms (bout 16, swing 190).
        Check("start: the slowest start still lands",
              play(0x2F0, 0x30F, 68, 250, 14.83f, &at) == Event::Landed);
        // bout 22, swing 182: LB down, nothing changed, the old way 450 ms of nothing.
        Check("start: X that started nothing is handed back at 150 ms",
              play(0x500, 0x500, 9999, 9999, 6.12f, &at) == Event::NotStarted && at == 150);
        // bout 15, swing 122: the action changed only between 119 and 182 ms (LB let go).
        Check("start: a change after 150 ms is too late",
              play(0x768, 0x76A, 182, 9999, 0.35f, &at) == Event::NotStarted && at == 150);
        // X started something that never lands: the game's move, given kStartedLandMs.
        Check("start: a start that does not land is a miss only after kStartedLandMs",
              play(0x100, 0x101, 40, 9999, 9.0f, &at) == Event::Missed && at > kStartedLandMs);
        // bout 23, 13:52:00: a guard-broken enemy, his action changed 16 ms after X, the
        // paired move had not landed at 450 ms (then a hit into it, and a crash). It waits.
        Check("start: a started paired move is not handed back at 450 ms",
              play(0x300, 0x301, 16, 900, 13.74f, &at) == Event::Landed && at == 900);
        // Bout 24: LB let go first, X kLetGoForXMs later. Leaving the guard changes Jin's
        // action before X; that is not the move starting, and nothing is timed before X.
        {
            GameMove late;
            late.Start(Kind::Finisher, 1000 + kLetGoForXMs, 12.0f, 0x200, true);
            Check("let go: nothing before X", late.Update(1000, 12.0f, 0x300) == Event::Nothing &&
                                                  late.Update(1150, 12.0f, 0x300) == Event::Nothing);
            // At X his action is 0x300 (out of the guard), and X changes it to 0x340.
            Check("let go: the action is read again at X",
                  late.Update(1000 + kLetGoForXMs, 12.0f, 0x300) == Event::Nothing &&
                      late.actionAfter() == -1);
            Check("let go: X that starts nothing is still caught",
                  late.Update(1000 + kLetGoForXMs + 151, 12.0f, 0x300) == Event::NotStarted);
            GameMove lands;
            lands.Start(Kind::Finisher, 1000 + kLetGoForXMs, 12.0f, 0x200, true);
            lands.Update(1000 + kLetGoForXMs, 12.0f, 0x300);
            lands.Update(1000 + kLetGoForXMs + 40, 12.0f, 0x340);
            Check("let go: then it lands",
                  lands.Update(1000 + kLetGoForXMs + 260, 0.0f, 0x340) == Event::Landed);
            // Bout 133 (4 of 7 finishers from a guard): X and the game's reply to it came
            // before the first update past X, so that update already read X's action. The
            // last action before X is the one X must change: it started, and lands.
            GameMove race;
            race.Start(Kind::Finisher, 1000 + kLetGoForXMs, 23.67f, 0x2800, true);
            race.Update(1050, 23.67f, 0x2900);  // out of the guard
            race.Update(1150, 23.67f, 0x2900);
            Check("let go: X's action in the first update past X is a start",
                  race.Update(1000 + kLetGoForXMs + 12, 23.67f, 0x2908) == Event::Nothing &&
                      race.actionAfter() >= 0);
            Check("let go: and it is not handed back at 150 ms",
                  race.Update(1000 + kLetGoForXMs + 160, 23.67f, 0x2908) == Event::Nothing);
            Check("let go: it lands at 293 ms",
                  race.Update(1000 + kLetGoForXMs + 293, 0.0f, 0x2908) == Event::Landed);
            // A genuine nothing: the same action before and after X.
            GameMove still;
            still.Start(Kind::Finisher, 1000 + kLetGoForXMs, 9.0f, 0x2800, true);
            still.Update(1100, 9.0f, 0x2900);
            still.Update(1000 + kLetGoForXMs + 5, 9.0f, 0x2900);
            Check("let go: X that changed nothing is still handed back",
                  still.Update(1000 + kLetGoForXMs + 151, 9.0f, 0x2900) == Event::NotStarted);
        }
        // Unreadable: as before, only the 450 ms.
        GameMove blind;
        blind.Start(Kind::Finisher, 1000, 9.0f, kUnknown);
        Check("start: without his action, no early end",
              blind.Update(1300, 9.0f, kUnknown) == Event::Nothing &&
                  blind.Update(1460, 9.0f, kUnknown) == Event::Missed);
        GameMove lost;
        lost.Start(Kind::Finisher, 1000, 9.0f, 0x200);
        Check("start: an action that cannot be read now is not 'nothing started'",
              lost.Update(1200, 9.0f, kUnknown) == Event::Nothing);
        GameMove seen;
        seen.Start(Kind::Finisher, 1000, 9.0f, 0x200);
        seen.Update(1030, 9.0f, 0x210);
        Check("start: when it changed is kept", seen.actionAfter() == 30 &&
                                                    seen.Update(1200, 9.0f, 0x210) ==
                                                        Event::Nothing);
        Check("start: only the finisher is checked early",
              ProfileOf(Kind::Finisher).startMs == 150 && ProfileOf(Kind::Counter).startMs == 0 &&
                  ProfileOf(Kind::DodgeDash).startMs == 0 &&
                  ProfileOf(Kind::Execution).startMs == 0 &&
                  ProfileOf(Kind::EndSuffering).startMs == 0);
        GameMove dash;
        dash.Start(Kind::DodgeDash, 1000, 150.0f, 0x10);
        Check("start: the dash strike starts late (190 to 285 ms) and is not cut",
              dash.Update(1200, 150.0f, 0x10) == Event::Nothing &&
                  dash.Update(1300, 150.0f, 0x14) == Event::Nothing &&
                  dash.Update(1547, 100.0f, 0x14) == Event::Landed);
        Check("start: the offset", kJinAction == 0x16D0);
    }
    // Mushin's dive (bout 210, the owner's pick): landed by the game's own hit, its start
    // checked, X instead when nothing started, stretched when Jin is slowed.
    {
        Check("dive: a Mushin kind", IsMushin(Kind::MushinDive) && IsMushin(Kind::Mushin) &&
                                         !IsMushin(Kind::DodgeDash));
        Check("dive: no pull of both (Jin moves himself), its start checked",
              !ProfileOf(Kind::MushinDive).pulls && ProfileOf(Kind::MushinDive).startMs == 300);
        Check("dive: ends with Jin's move, as Mushin's X does now",
              EndsWithJinsMove(Kind::MushinDive) && EndsWithJinsMove(Kind::Mushin));
        Check("dive: the game's own hit counts, the mod's not",
              GameOwnHit(0x03C00041) && !GameOwnHit(0x19C00841));
        GameMove hit;
        hit.Start(Kind::MushinDive, 1000, 12.5f, 0x10, false, 1.0f, -1);
        hit.NoteStarted(1001);
        Check("dive: blocked (health the same) but the game's hit came: landed",
              hit.Update(1300, 12.5f, 0x14, 1, true) == Event::Landed && hit.landedByHit() &&
                  hit.landedAfter() == 300);
        GameMove kill;
        kill.Start(Kind::MushinDive, 1000, 12.5f, 0x10, false, 1.0f, -1);
        Check("dive: health down is landed as before, not by the hit",
              kill.Update(1337, 0.0f, 0x14, 2) == Event::Landed && !kill.landedByHit());
        GameMove refused;
        refused.Start(Kind::MushinDive, 1000, 12.5f, 0x10, false, 1.0f, -1);
        Check("dive: nothing started in 300 ms: NotStarted (X instead)",
              refused.Update(1200, 12.5f, 0x10, -1) == Event::Nothing &&
                  refused.Update(1300, 12.5f, 0x10, -1) == Event::NotStarted &&
                  refused.actionAfter() < 0);
        GameMove started;
        started.Start(Kind::MushinDive, 1000, 12.5f, 0x10, false, 1.0f, -1);
        started.NoteStarted(1000);
        Check("dive: started in the ask's frame: no NotStarted",
              started.Update(1400, 12.5f, 0x10, 1) == Event::Nothing && started.actionAfter() >= 0);
        // Its move began (from -1 before the ask) and ended with nothing landed: a miss, early.
        Check("dive: its move over with nothing landed: missed",
              started.Update(1500, 12.5f, 0x10, 5) == Event::Nothing &&
                  started.Update(1600, 12.5f, 0x10, -1) == Event::Nothing &&
                  started.Update(1760, 12.5f, 0x10, -1) == Event::Missed &&
                  started.missedByJinsMove());
        // A dive asked in a counter window (2026-12-08): the dodge's own end (Jin's action
        // changes) is not its start, and "nothing started" waits for the asks' end.
        GameMove windowed;
        windowed.Start(Kind::MushinDive, 1000, 12.5f, 0x20BA, false, 1.0f, -1);
        windowed.WaitForNoteStart();
        Check("window: not NotStarted at 300 ms while it asks",
              windowed.waitsForNote() && windowed.Update(1300, 12.5f, 0x20BA, -1) == Event::Nothing);
        Check("window: the dodge's end (his action changes) is not the dive's start",
              windowed.Update(1450, 12.5f, 0x20C0, -1) == Event::Nothing &&
                  windowed.actionAfter() < 0);
        windowed.GiveUpStart();
        Check("window: the asks over with nothing started: NotStarted (X)",
              windowed.Update(1560, 12.5f, 0x20C0, -1) == Event::NotStarted &&
                  windowed.actionAfter() < 0);
        GameMove windowedYes;
        windowedYes.Start(Kind::MushinDive, 1000, 12.5f, 0x20BA, false, 1.0f, -1);
        windowedYes.WaitForNoteStart();
        windowedYes.Update(1200, 12.5f, 0x20BA, -1);
        windowedYes.NoteStarted(1480);
        Check("window: started at +480 ms (the dodge let go): landed at +800",
              windowedYes.Update(1500, 12.5f, 0x20C4, 1) == Event::Nothing &&
                  windowedYes.Update(1800, 0.0f, 0x20C4, 2) == Event::Landed &&
                  windowedYes.actionAfter() == 480);
        windowed.Start(Kind::MushinDive, 1000, 12.5f, 0x10, false, 1.0f, -1);
        Check("window: a new Start forgets it (the plain 300 ms check again)",
              !windowed.waitsForNote() &&
                  windowed.Update(1300, 12.5f, 0x10, -1) == Event::NotStarted);
        GameMove slow;
        slow.Start(Kind::MushinDive, 1000, 12.5f, 0x10, false, 10.0f, -1);
        Check("dive: slowed ten times (jin 0): its times are ten times longer",
              slow.profile().startMs == 3000 && slow.profile().landMs == 12000 &&
                  slow.stretch() == 10.0f &&
                  slow.Update(1300, 12.5f, 0x10, -1) == Event::Nothing);
        // The Iai Flash's counter (Iai.h, 2026-12-07): the parry counter's timing, asked by key
        // as the dive (its start checked), no pull, never a Mushin strike, not stopped by LB.
        const Profile iai = ProfileOf(Kind::IaiCounter);
        Check("iai: the counter's profile",
              std::strcmp(iai.name, "Iai counter") == 0 && iai.landMs == 800 &&
                  iai.afterMs == 1200 && !iai.pulls && iai.startMs == 300 &&
                  iai.endMinMs == 800 && iai.endMaxMs == 1800);
        Check("iai: the counter's landing and end as the game's own counter",
              iai.landMs == ProfileOf(Kind::Counter).landMs &&
                  iai.endMinMs == ProfileOf(Kind::Counter).endMinMs &&
                  iai.endMaxMs == ProfileOf(Kind::Counter).endMaxMs);
        Check("iai: ends with Jin's move, not a Mushin strike",
              EndsWithJinsMove(Kind::IaiCounter) && !IsMushin(Kind::IaiCounter));
        Check("iai: asked by key as the dive, X is not",
              AskedByKey(Kind::IaiCounter) && AskedByKey(Kind::MushinDive) &&
                  !AskedByKey(Kind::Mushin) && !AskedByKey(Kind::Counter));
        Check("iai: LB does not stop it (no X)",
              !GuardStopsX(Kind::IaiCounter, true, 0) && !GuardStopsX(Kind::IaiCounter, false, 10));
        GameMove refusedIai;
        refusedIai.Start(Kind::IaiCounter, 1000, 80.0f, 0x10, false, 1.0f, -1);
        Check("iai: nothing started in 300 ms: NotStarted (the fallback)",
              refusedIai.Update(1200, 80.0f, 0x10, -1) == Event::Nothing &&
                  refusedIai.Update(1300, 80.0f, 0x10, -1) == Event::NotStarted &&
                  refusedIai.actionAfter() < 0 && refusedIai.landedAfter() == 0);
        GameMove landsIai;
        landsIai.Start(Kind::IaiCounter, 1000, 80.0f, 0x10, false, 1.0f, -1);
        landsIai.NoteStarted(1000);
        Check("iai: started in the ask's frame, landed 250 ms after",
              landsIai.Update(1250, 30.0f, 0x14, 2) == Event::Landed &&
                  landsIai.landedAfter() == 250 && landsIai.actionAfter() >= 0);
        GameMove missIai;
        missIai.Start(Kind::IaiCounter, 1000, 80.0f, 0x10, false, 1.0f, -1);
        missIai.NoteStarted(1000);
        Check("iai: its move over with nothing landed: missed, the body handed back",
              missIai.Update(1200, 80.0f, 0x14, 3) == Event::Nothing &&
                  missIai.Update(1400, 80.0f, 0x14, -1) == Event::Nothing &&
                  missIai.Update(1560, 80.0f, 0x14, -1) == Event::Missed &&
                  missIai.missedByJinsMove() && missIai.landedAfter() == 0);
        GameMove other;
        other.Start(Kind::Finisher, 1000, 50.0f, 0x10);
        Check("finisher: the stretch is 1 unless given", other.stretch() == 1.0f &&
                                                             other.profile().landMs == 450);
        Check("finisher: a game's hit with no health change lands it too",
              other.Update(1050, 50.0f, 0x14, kMoveStateUnknown, true) == Event::Landed);
        // Bout 212: after a kill the body was held 2.4 s (his action never changed). Now a
        // Mushin strike ends as Jin's own move ends after its hit (kMushinAfterMs at least).
        for (const Kind kind : {Kind::Mushin, Kind::MushinDive}) {
            GameMove chain;
            chain.Start(kind, 1000, 12.5f, 0x10, false, 1.0f, -1);
            chain.SetEndByAction(true);
            chain.NoteStarted(1000);
            const bool landed = chain.Update(1297, 0.0f, 0x14, 4) == Event::Landed;
            const bool held = chain.Update(1400, 0.0f, 0x14, 5) == Event::Nothing &&
                              chain.Update(1450, 0.0f, 0x14, -1) == Event::Nothing &&
                              chain.Update(1550, 0.0f, 0x14, -1) == Event::Nothing;
            const bool over = chain.Update(1610, 0.0f, 0x14, -1) == Event::Done;
            Check("chain: a Mushin strike ends as Jin's move ends, not 2.4 s later",
                  landed && held && over && chain.endedByMove() && !chain.endedByAction());
            GameMove soon;
            soon.Start(kind, 1000, 12.5f, 0x10, false, 1.0f, -1);
            soon.NoteStarted(1000);
            soon.Update(1297, 0.0f, 0x14, -1);
            Check("chain: but not before kMushinAfterMs after the hit",
                  soon.Update(1450, 0.0f, 0x14, -1) == Event::Nothing &&
                      soon.Update(1610, 0.0f, 0x14, -1) == Event::Done);
        }
        GameMove finisher;
        finisher.Start(Kind::Finisher, 1000, 50.0f, 0x10);
        finisher.SetEndByAction(true);
        finisher.Update(1250, 0.0f, 0x14, 4);
        Check("chain: a finisher keeps its own end (by his action)",
              finisher.Update(1700, 0.0f, 0x14, -1) == Event::Nothing &&
                  finisher.Update(2000, 0.0f, 0x14, -1) == Event::Nothing);
        Check("chain: Mushin's X no longer waits 2 s to miss",
              ProfileOf(Kind::Mushin).landMs == 1200 && ProfileOf(Kind::Mushin).endMaxMs == 1600);
    }
    // Jin's own move ends with nothing landed: the move missed, and the body goes back then
    // (docs/JANK-LIST.md; GameMove.h kMoveOverMs). `steps`: Jin's move state from each time
    // on (ms after X), as the 'move: JIN ... state' lines had it.
    {
        struct Step {
            uint32_t at;
            int32_t state;
        };
        const auto play = [](Kind kind, std::initializer_list<Step> steps, uint32_t landMs,
                             uint64_t* endedAt, bool* byMove) {
            GameMove m;
            m.Start(kind, 1000, 20.0f, 0x100);
            int32_t state = kMoveStateUnknown;
            for (uint64_t t = 1000; t <= 1000 + 4000; t += 5) {  // the camera update
                const uint64_t in = t - 1000;
                for (const Step& s : steps) {
                    if (in >= s.at) {
                        state = s.state;
                    }
                }
                const int64_t action = in >= 15 ? 0x101 : 0x100;
                const Event e = m.Update(t, in >= landMs ? 0.0f : 20.0f, action, state);
                if (e != Event::Nothing && e != Event::Landed) {
                    *endedAt = in;
                    *byMove = m.missedByJinsMove();
                    return e;
                }
            }
            *endedAt = 0;
            *byMove = false;
            return Event::Nothing;
        };
        uint64_t at = 0;
        bool byMove = false;
        // Bout 95, 14:26:44.84: the finisher went at another enemy; Jin's move 0, 1, 2 at
        // +0.17 s, 4 and 5 at +0.64, -1 at +1.16; the mod gave the body back at +1.75.
        Check("over: a finisher whose move ended is handed back 150 ms later",
              play(Kind::Finisher, {{0, -1}, {170, 1}, {640, 5}, {1160, -1}}, 99999, &at,
                   &byMove) == Event::Missed &&
                  byMove && at == 1310,
              static_cast<float>(at));
        // Bout 108, 19:04:57.84: a dash strike; the move before X still ran (5), ended 19 ms
        // after X, the strike's own move started 1 ms later, and ended at +0.86 s.
        Check("over: the move before X ending just after it is not the end",
              play(Kind::DodgeDash, {{0, 5}, {19, -1}, {20, 1}, {356, 5}, {861, -1}}, 99999, &at,
                   &byMove) == Event::Missed &&
                  byMove && at == 1015,
              static_cast<float>(at));
        // Even if the strike's own move started only later than kMoveOverMs after that.
        Check("over: never before kMoveOverFloorMs",
              play(Kind::DodgeDash, {{0, 5}, {19, -1}, {300, 1}, {900, -1}}, 99999, &at,
                   &byMove) == Event::Missed &&
                  byMove && at == 1050,
              static_cast<float>(at));
        // Bouts 88 and 89: his move ended 0.22 s after X: back at the floor, not at 1.76 s.
        Check("over: an early end waits for the floor",
              play(Kind::Finisher, {{0, -1}, {10, 1}, {220, -1}}, 99999, &at, &byMove) ==
                      Event::Missed &&
                  byMove && at == kMoveOverFloorMs,
              static_cast<float>(at));
        // A landing comes while his move runs: it lands, and plays out as before.
        GameMove lands;
        lands.Start(Kind::Finisher, 1000, 20.0f, 0x100);
        lands.Update(1015, 20.0f, 0x101, 1);
        Check("over: a landing is a landing",
              lands.Update(1250, 0.0f, 0x101, 2) == Event::Landed &&
                  lands.Update(1600, 0.0f, 0x101, -1) == Event::Nothing && lands.running());
        // A moment of -1 (shorter than kMoveOverMs) between two phases is not the end.
        Check("over: a short gap is not the end",
              play(Kind::Finisher, {{0, -1}, {10, 1}, {500, -1}, {600, 1}, {1400, -1}}, 99999, &at,
                   &byMove) == Event::Missed &&
                  byMove && at == 1550,
              static_cast<float>(at));
        // Not read: as before, kStartedLandMs.
        Check("over: an unread move state changes nothing",
              play(Kind::Finisher, {}, 99999, &at, &byMove) == Event::Missed && !byMove &&
                  at > kStartedLandMs,
              static_cast<float>(at));
        // No move of his seen starting since X: no end by it.
        Check("over: a move never seen running is not over",
              play(Kind::Finisher, {{0, -1}}, 99999, &at, &byMove) == Event::Missed && !byMove &&
                  at > kStartedLandMs,
              static_cast<float>(at));
        // Only the move that ran before X, ending after it: not this move's end.
        Check("over: the move before X is not X's",
              play(Kind::Finisher, {{0, 4}, {200, -1}}, 99999, &at, &byMove) == Event::Missed &&
                  !byMove && at > kStartedLandMs,
              static_cast<float>(at));
        Check("over: only the finisher, the counter and the dash strike",
              play(Kind::EndSuffering, {{0, 1}, {300, -1}}, 99999, &at, &byMove) !=
                      Event::Nothing &&
                  !byMove && !EndsWithJinsMove(Kind::Execution) &&
                  !EndsWithJinsMove(Kind::Standoff) && EndsWithJinsMove(Kind::Counter));
        // X that started nothing: still NotStarted at 150 ms, whatever the move state says.
        GameMove idle;
        idle.Start(Kind::Finisher, 1000, 20.0f, 0x100);
        idle.Update(1100, 20.0f, 0x100, 3);
        Check("over: NotStarted first",
              idle.Update(1151, 20.0f, 0x100, -1) == Event::NotStarted);
        Check("over: the offset", kMoveStateOffset == 0x500);
    }
    // LB down keeps the game's X from doing anything (14 of the 15 misses).
    {
        Check("guard: LB down (a block, 590 ms before X) stops the finisher",
              GuardStopsX(Kind::Finisher, true, 0));
        Check("guard: and the execution", GuardStopsX(Kind::Execution, true, 0));
        Check("guard: LB just let go still does",
              GuardStopsX(Kind::Finisher, false, 0) && GuardStopsX(Kind::Finisher, false, 149));
        Check("guard: LB up 1.5 s (bout 22, swing 175, landed) does not",
              !GuardStopsX(Kind::Finisher, false, 1530) &&
                  !GuardStopsX(Kind::Finisher, false, kAfterGuardMs));
        Check("guard: never down does not", !GuardStopsX(Kind::Finisher, false, ~0ULL));
        Check("guard: the counter, the dash and the end of suffering are left alone",
              !GuardStopsX(Kind::Counter, true, 0) && !GuardStopsX(Kind::DodgeDash, true, 0) &&
                  !GuardStopsX(Kind::EndSuffering, true, 0));
    }
    {
        GameMove m;
        m.Start(Kind::Finisher, 1000, 10.0f);
        m.Update(1250, 0.0f);
        Check("move: a kill holds the whole animation", m.Update(2700, 0.0f) == Event::Nothing);
        Check("move: then ends", m.Update(2900, 0.0f) == Event::Done);
    }
    {
        GameMove m;
        m.Start(Kind::Counter, 1000, 60.0f);
        Check("move: the safety net", m.Update(1000 + kLongestMs + 1, 60.0f) != Event::Nothing &&
                                          !m.running());
        GameMove idle;
        Check("move: nothing without a start", idle.Update(5000, 1.0f) == Event::Nothing);
    }
    // The execution: X into a broken guard, with the finisher's pull, and a little longer
    // to land than the 250 to 262 ms of every logged finisher.
    {
        const Profile execution = ProfileOf(Kind::Execution);
        Check("execution: pulls the two together", execution.pulls);
        Check("execution: waits longer than any finisher took",
              execution.landMs > 262 && execution.landMs >= ProfileOf(Kind::Finisher).landMs);
        Check("execution: but not as long as the dash", execution.landMs < 1300);
        GameMove m;
        m.Start(Kind::Execution, 1000, 78.0f);
        Check("execution: not landed at 0.45 s", m.Update(1450, 78.0f) == Event::Nothing);
        Check("execution: an attack that does not kill lands",
              m.Update(1500, 36.0f) == Event::Landed && m.landedAfter() == 500);
        Check("execution: and plays out", m.Update(2150, 36.0f) == Event::Nothing && m.running());
        Check("execution: then the player has him", m.Update(3150, 36.0f) == Event::Done);
        GameMove missed;
        missed.Start(Kind::Execution, 1000, 78.0f);
        Check("execution: one that misses gives the player's hit",
              missed.Update(1000 + execution.landMs + 1, 78.0f) == Event::Missed);
        GameMove killed;
        killed.Start(Kind::Execution, 1000, 36.0f);
        killed.Update(1258, 0.0f);
        Check("execution: a kill plays its whole animation", killed.Update(2800, 0.0f) == Event::Nothing && killed.Update(2900, 0.0f) == Event::Done);
    }
    // Which move a real hit becomes.
    {
        Kind kind = Kind::Standoff;
        Check("choose: a plain hit is the player's own",
              !Choose(false, false, true, false, false, &kind) && kind == Kind::Standoff);
        Check("choose: a cut into a broken guard that does not kill is too",
              !Choose(false, false, false, true, false, &kind));
        Check("choose: a stab into a broken guard is the execution",
              Choose(false, false, true, true, false, &kind) && kind == Kind::Execution);
        Check("choose: even one that would kill",
              Choose(false, false, true, true, true, &kind) && kind == Kind::Execution);
        Check("choose: a cut that would kill is the finisher",
              Choose(false, false, false, true, true, &kind) && kind == Kind::Finisher);
        Check("choose: the slow motion comes first",
              Choose(true, false, true, true, true, &kind) && kind == Kind::Counter);
        Check("choose: after a dodge, the dash",
              Choose(true, true, true, true, false, &kind) && kind == Kind::DodgeDash);
        Check("choose: a stab into a suffering enemy ends his suffering",
              Choose(false, false, true, false, true, &kind, true) &&
                  kind == Kind::EndSuffering);
        Check("choose: before the slow motion and a broken guard",
              Choose(true, true, true, true, true, &kind, true) && kind == Kind::EndSuffering);
        kind = Kind::Standoff;
        Check("choose: a cut into him ends it too (bout 36: easier)",
              Choose(false, false, false, false, true, &kind, true) &&
                  kind == Kind::EndSuffering);
    }
    // Ending the suffering (bout 21: life state 2 at 0 health for 27 s, 3 once dead).
    {
        Check("suffering: downed with no health", Suffering(kDowned, 0.0f));
        Check("suffering: not alive, nor dead, nor with health",
              !Suffering(0, 0.0f) && !Suffering(kDead, 0.0f) && !Suffering(kDowned, 8.0f) &&
                  !Suffering(-1, 0.0f));
        Check("suffering: a NaN health counts as none", Suffering(kDowned, std::nanf("")));
        Check("suffering: its value is 1 until he is dead",
              MoveValue(Kind::EndSuffering, 0.0f, kDowned) == 1.0f &&
                  MoveValue(Kind::EndSuffering, 0.0f, kDead) == 0.0f &&
                  MoveValue(Kind::Execution, 36.0f, kDead) == 36.0f);
        const Profile end = ProfileOf(Kind::EndSuffering);
        Check("suffering: its own profile, no pull",
              std::strcmp(end.name, "end-suffering") == 0 && !end.pulls && end.landMs > 547);
        GameMove m;
        m.Start(Kind::EndSuffering, 1000, MoveValue(Kind::EndSuffering, 0.0f, kDowned));
        Check("suffering: waits while he lies there",
              m.Update(1300, MoveValue(Kind::EndSuffering, 0.0f, kDowned)) == Event::Nothing);
        Check("suffering: lands when he dies (547 ms in bout 21)",
              m.Update(1547, MoveValue(Kind::EndSuffering, 0.0f, kDead)) == Event::Landed &&
                  m.landedAfter() == 547);
        Check("suffering: and holds the animation to its end",
              m.Update(1547 + 1500, 0.0f) == Event::Nothing &&
                  m.Update(1547 + end.afterMs + 1, 0.0f) == Event::Done);
        GameMove far;
        far.Start(Kind::EndSuffering, 1000, 1.0f);
        Check("suffering: X too far from him misses",
              far.Update(1000 + end.landMs + 1, 1.0f) == Event::Missed);
        GameMove refused;
        refused.Start(Kind::EndSuffering, 1000, 1.0f);
        refused.Cancel();
        Check("suffering: a refused X ends it at once, with no event",
              !refused.running() && refused.Update(1100, 1.0f) == Event::Nothing);
    }
}

// Broken guards (Broken.h), with the values recorded on 2026-12-02.
void TestBroken() {
    using namespace tsv::broken;
    Check("broken: 0 of 50 block points, alive (the one recorded break)",
          IsBroken(Guard{50.0f, 0.0f, 78.0f}) && IsBroken(Guard{50.0f, 0.0f, 36.0f}));
    Check("broken: whole block points are not",
          !IsBroken(Guard{50.0f, 50.0f, 36.0f}) && !IsBroken(Guard{100.0f, 100.0f, 150.0f}));
    Check("broken: worn down is not yet",
          !IsBroken(Guard{75.0f, 46.25f, 2.0f}) && !IsBroken(Guard{100.0f, 37.5f, 24.0f}) &&
              !IsBroken(Guard{50.0f, 0.5f, 10.0f}));
    Check("broken: below 0 is", IsBroken(Guard{50.0f, -12.5f, 30.0f}));
    Check("broken: the dead read 0 and are not", !IsBroken(Guard{25.0f, 0.0f, 0.0f}));
    Check("broken: people with no block points are not", !IsBroken(Guard{0.0f, 0.0f, 50.0f}));
    Check("broken: unreadable is not",
          !IsBroken(Guard{}) && !IsBroken(Guard{std::nanf(""), 0.0f, 10.0f}) &&
              !IsBroken(Guard{50.0f, std::nanf(""), 10.0f}) &&
              !IsBroken(Guard{50.0f, 0.0f, std::nanf("")}));
    const float recorded[4] = {78.0f, 25.0f, 50.0f, 0.0f};  // +0x1974 .. +0x1980
    const Guard guard = FromBytes(recorded);
    Check("broken: read in the game's order",
          guard.health == 78.0f && guard.most == 50.0f && guard.left == 0.0f && IsBroken(guard));
    Check("broken: the offsets", kHealth == 0x1974 && kMostBlock == 0x197C && kBlock == 0x1980 &&
                                     kBlock - kHealth == 3 * sizeof(float));

    // Wearing a guard down (guard_break.txt).
    const auto near = [](float a, float b) { return std::fabs(a - b) < 0.01f; };
    Check("wear: a slow blow wears the least share",
          near(Wear(100.0f, 1000.0f, false, false, true), 14.0f) &&
              near(Wear(50.0f, 600.0f, false, false, true), 7.0f));
    Check("wear: a hard one the most", near(Wear(100.0f, 4000.0f, false, false, true), 35.0f) &&
                                           near(Wear(175.0f, 9000.0f, false, false, true),
                                                61.25f));
    Check("wear: in between, by speed", near(Wear(100.0f, 2500.0f, false, false, true), 24.5f));
    Check("wear: a stab drives more", near(Wear(100.0f, 1000.0f, true, false, true), 17.5f));
    Check("wear: so do both hands", near(Wear(100.0f, 4000.0f, false, true, true), 43.75f) &&
                                        near(Wear(100.0f, 4000.0f, true, true, true), 54.6875f));
    Check("wear: a touch that was not meant wears nothing",
          Wear(100.0f, 3000.0f, false, false, false) == 0.0f);
    Check("wear: nor a bad speed", Wear(100.0f, std::nanf(""), false, false, true) == 0.0f &&
                                       Wear(100.0f, 0.0f, true, true, true) == 0.0f &&
                                       Wear(100.0f, -500.0f, false, false, true) == 0.0f);
    Check("wear: nor no guard", Wear(0.0f, 4000.0f, false, false, true) == 0.0f &&
                                    Wear(std::nanf(""), 4000.0f, false, false, true) == 0.0f);
    // Swings until one breaks the guard, as RealHit does: wear, or break below kBreakBelow.
    const auto swings = [](Guard guard, float speed, bool thrust, bool twoHands) {
        int count = 0;
        while (count < 20) {
            ++count;
            const float wear = Wear(guard.most, speed, thrust, twoHands, true);
            if (Breaks(guard, wear)) {
                return count;
            }
            guard.left = Left(guard, wear);
        }
        return count;
    };
    // The guards recorded: 25 and 37.5 (bout 17, Normal), 50, 75 and 175 (bout 20, Hard).
    bool hard = true, middling = true, slow = true, stabs = true, both = true;
    for (const float most : {25.0f, 37.5f, 50.0f, 75.0f, 100.0f, 175.0f}) {
        const Guard guard{most, most, 100.0f};
        hard = hard && swings(guard, 4000.0f, false, false) == 3 &&
               swings(guard, 5761.0f, false, false) == 3;
        middling = middling && swings(guard, 2500.0f, false, false) == 4;
        slow = slow && swings(guard, 1000.0f, false, false) == 7;
        stabs = stabs && swings(guard, 4000.0f, true, false) == 3;
        both = both && swings(guard, 4000.0f, true, true) == 2;
    }
    Check("wear: three hard cuts break any guard", hard);
    Check("wear: four middling ones", middling);
    Check("wear: seven slow ones", slow);
    Check("wear: three hard stabs", stabs);
    Check("wear: two hard stabs with both hands", both);
    Check("wear: bout 20, 14.88 of 75 left: a hard cut breaks it",
          Breaks(Guard{75.0f, 14.88f, 73.0f}, Wear(75.0f, 5761.0f, false, false, true)));
    Check("break: less than a tenth left breaks it",
          Breaks(Guard{50.0f, 7.0f, 63.0f}, 2.5f) && !Breaks(Guard{50.0f, 7.0f, 63.0f}, 1.5f));
    Check("break: not a guard that is gone, or none",
          !Breaks(Guard{37.5f, 0.0f, 63.0f}, 10.0f) && !Breaks(Guard{0.0f, 0.0f, 63.0f}, 10.0f));
    Check("break: not with no wear", !Breaks(Guard{37.5f, 3.0f, 63.0f}, 0.0f) &&
                                         !Breaks(Guard{37.5f, 3.0f, 63.0f}, std::nanf("")));
    Check("break: the breaking hit takes all that is left",
          BreakingBlock(Guard{75.0f, 12.5f, 63.0f}, 10.0f) >= 12.5f &&
              BreakingBlock(Guard{50.0f, 2.0f, 63.0f}, 25.0f) == 25.0f);
    Check("wear: never below 0, never above the most",
          Left(Guard{50.0f, 5.0f, 10.0f}, 60.0f) == 0.0f &&
              Left(Guard{50.0f, 50.0f, 10.0f}, -20.0f) == 50.0f);
    Check("wear: a bad amount changes nothing",
          Left(Guard{50.0f, 30.0f, 10.0f}, std::nanf("")) == 30.0f);
}

void TestFinisher() {
    using tsv::nativefinisher::FinisherGate;
    for (const float fps : {60.0f, 72.0f, 144.0f}) {
        const float dt = 1.0f / fps;
        FinisherGate gate;
        for (int i = 0; i < 60; ++i) gate.Update(false, false, dt);
        Check("finisher: nothing, the player's body", !gate.finishing() && gate.control() == 1.0f);
        for (int i = 0; i < static_cast<int>(fps); ++i) gate.Update(true, false, dt);
        Check("finisher: the game has his body in one second",
              gate.finishing() && gate.control() == 0.0f, gate.control());
        gate.Update(false, false, dt);
        Check("finisher: it ends with the sign", !gate.finishing() && gate.control() < 0.2f);
        for (int i = 0; i < static_cast<int>(2 * fps); ++i) gate.Update(false, false, dt);
        Check("finisher: and the player has it back", gate.control() == 1.0f, gate.control());
        for (int i = 0; i < static_cast<int>(10 * fps); ++i) gate.Update(true, false, dt);
        Check("finisher: never longer than 8 s", !gate.finishing() && gate.control() > 0.99f,
              gate.control());
        gate.Update(false, false, dt);
        gate.Update(true, false, dt);
        Check("finisher: the next one starts again", gate.finishing());
        gate.Update(true, true, dt);
        Check("finisher: riding ends it at once", !gate.finishing() && gate.control() == 1.0f);
        gate.Update(true, false, dt);
        gate.Update(true, false, 1.0f);
        Check("finisher: so does a gap", !gate.finishing() && gate.control() == 1.0f);
        FinisherGate bad;
        bad.Update(true, false, std::nanf(""));
        Check("finisher: not a number changes nothing", !bad.finishing() && bad.control() == 1.0f);
    }
    {
        tsv::nativefinisher::FinisherGate turnGate;
        for (int i = 0; i < 120; ++i) {
            turnGate.Update(true, false, 1.0f / 60.0f);
        }
        Check("finisher: the player keeps half the turn of his hands",
              std::fabs(turnGate.turn() - tsv::nativefinisher::FinisherGate::kKeepTurn) < 0.01f &&
                  turnGate.control() == 0.0f);
        tsv::nativefinisher::FinisherGate plain;
        Check("finisher: all of it otherwise", plain.turn() == 1.0f);
    }
    // The smooth ease (bout 65): no jump at its start, all the game's by the landing.
    for (const float fps : {60.0f, 72.0f, 144.0f}) {
        const float dt = 1.0f / fps;
        FinisherGate gate;
        gate.SetSmooth(true);
        gate.Update(true, false, dt);
        Check("finisher smooth: the first image barely moves", gate.control() > 0.97f,
              gate.control());
        float last = gate.control();
        bool falls = true;
        for (int i = 0; i < static_cast<int>(0.25f * fps) + 1; ++i) {
            gate.Update(true, false, dt);
            falls = falls && gate.control() <= last;
            last = gate.control();
        }
        Check("finisher smooth: the game's by 0.25 s", falls && gate.control() == 0.0f,
              gate.control());
        Check("finisher smooth: the player keeps none of his hands' turn", gate.turn() == 0.0f,
              gate.turn());
        gate.Update(false, false, dt);
        Check("finisher smooth: it ends with the sign, and eases back",
              !gate.finishing() && gate.control() < 0.01f, gate.control());
        for (int i = 0; i < static_cast<int>(0.65f * fps); ++i) gate.Update(false, false, dt);
        Check("finisher smooth: half back at 0.65 s", std::fabs(gate.control() - 0.5f) < 0.08f,
              gate.control());
        for (int i = 0; i < static_cast<int>(0.7f * fps); ++i) gate.Update(false, false, dt);
        Check("finisher smooth: all back by 1.35 s", gate.control() == 1.0f, gate.control());
        gate.Update(true, false, dt);
        gate.Update(true, true, dt);
        Check("finisher smooth: riding ends it at once", gate.control() == 1.0f);
    }
    // A pair of ours (CombatArbiter.h): the game gets his body faster, and gives it back as
    // after a finisher.
    for (const float fps : {60.0f, 72.0f, 144.0f}) {
        const float dt = 1.0f / fps;
        FinisherGate gate;
        gate.SetSmooth(true);
        gate.SetQuickLetGo(true);
        gate.Update(true, false, dt);
        Check("finisher pair: no jump at its start either", gate.control() > 0.9f, gate.control());
        for (int i = 0; i < static_cast<int>(0.15f * fps) + 1; ++i) gate.Update(true, false, dt);
        Check("finisher pair: the game's by 0.15 s", gate.control() == 0.0f, gate.control());
        FinisherGate slow;
        slow.SetSmooth(true);
        for (int i = 0; i < static_cast<int>(0.15f * fps) + 2; ++i) slow.Update(true, false, dt);
        Check("finisher pair: faster than a finisher", slow.control() > 0.05f, slow.control());
        gate.SetQuickLetGo(false);  // the arbiter gives the body back
        gate.Update(false, false, dt);
        for (int i = 0; i < static_cast<int>(0.65f * fps); ++i) gate.Update(false, false, dt);
        Check("finisher pair: the same take-back, half at 0.65 s",
              std::fabs(gate.control() - 0.5f) < 0.08f, gate.control());
        // The player's new swing broke out of the pair: his arms back by 0.2 s.
        FinisherGate broke;
        broke.SetSmooth(true);
        broke.SetQuickLetGo(true);
        for (int i = 0; i < static_cast<int>(fps); ++i) broke.Update(true, false, dt);
        broke.SetQuickLetGo(false);
        broke.SetQuickTakeBack(true);
        broke.Update(false, false, dt);
        Check("finisher pair: a break-out eases too (no jump)", broke.control() < 0.2f,
              broke.control());
        for (int i = 0; i < static_cast<int>(0.2f * fps); ++i) broke.Update(false, false, dt);
        Check("finisher pair: a break-out gives the arms back by 0.2 s",
              broke.control() == 1.0f, broke.control());
        FinisherGate old;
        old.SetQuickLetGo(true);  // the old feel has its own let-go
        for (int i = 0; i < static_cast<int>(fps); ++i) old.Update(true, false, dt);
        Check("finisher pair: the old feel is as it was", old.control() == 0.0f &&
                                                             std::fabs(old.turn() - FinisherGate::kKeepTurn) < 0.01f);
    }
}

// The game's move ends by Jin's action after it lands (SetEndByAction, bout 65).
void TestEndByAction() {
    using namespace tsv::gamemove;
    const Profile finisher = ProfileOf(Kind::Finisher);
    Check("end: no sooner than before less 0.7 s, no later than 0.8 s more (bouts 68, 69: 1.5 to 1.7 s)",
          finisher.endMinMs + 700 >= finisher.afterMs &&
              finisher.endMaxMs <= finisher.afterMs + 800 &&
              finisher.endMinMs < finisher.endMaxMs);
    {
        GameMove m;
        m.SetEndByAction(true);
        m.Start(Kind::Finisher, 1000, 10.0f, 0x100);
        m.Update(1020, 10.0f, 0x101);
        Check("end: lands", m.Update(1250, 0.0f, 0x101) == Event::Landed);
        Check("end: the move's own actions before kEndFloorMs",
              m.Update(1350, 0.0f, 0x102) == Event::Nothing &&
                  m.Update(1250 + kEndFloorMs - 1, 0.0f, 0x103) == Event::Nothing);
        Check("end: the same action holds", m.Update(1250 + finisher.endMinMs + 100, 0.0f, 0x103) ==
                                                Event::Nothing);
        Check("end: a new one hands back",
              m.Update(1250 + finisher.endMinMs + 120, 0.0f, 0x104) == Event::Done &&
                  m.endedByAction() && !m.running());
    }
    {
        GameMove m;
        m.SetEndByAction(true);
        m.Start(Kind::Finisher, 1000, 10.0f, 0x100);
        m.Update(1020, 10.0f, 0x101);
        m.Update(1250, 0.0f, 0x101);
        Check("end: no change holds until endMaxMs",
              m.Update(1250 + finisher.endMaxMs, 0.0f, 0x101) == Event::Nothing);
        Check("end: then ends by its time",
              m.Update(1250 + finisher.endMaxMs + 1, 0.0f, 0x101) == Event::Done &&
                  !m.endedByAction());
    }
    {
        GameMove m;
        m.SetEndByAction(true);
        m.Start(Kind::Finisher, 1000, 10.0f);
        m.Update(1250, 0.0f);
        Check("end: an action that cannot be read waits for endMaxMs",
              m.Update(1250 + finisher.endMaxMs, 0.0f) == Event::Nothing &&
                  m.Update(1250 + finisher.endMaxMs + 1, 0.0f) == Event::Done);
    }
}

// What gives the body back early (the owner, bout 378: "I was in an animation too long").
void TestEndEarly() {
    using namespace tsv::gamemove;
    const auto landed = [](Kind kind) {
        GameMove m;
        m.SetEndByAction(true);
        m.Start(kind, 1000, 10.0f, 0x100);
        m.Update(1020, 10.0f, 0x101);
        m.Update(1437, 0.0f, 0x101);
        return m;
    };
    {
        // Bout 378, 13:33:45: the action changed 1124 ms after the landing; kept to 2812 ms then.
        GameMove m = landed(Kind::Finisher);
        Check("early: not yet", m.Update(2500, 0.0f, 0x101) == Event::Nothing);
        Check("early: at the action's change", m.Update(2561, 0.0f, 0x102) == Event::Done &&
                                                   m.endedBy() == EndedBy::Action);
    }
    for (const Kind kind : {Kind::Finisher, Kind::Backstab}) {
        GameMove m = landed(kind);
        AfterLanding over;
        over.weaponOver = true;
        Check("early: the weapon, not under the floor",
              m.Update(1437 + kEndFloorMs - 1, 0.0f, 0x101, kMoveStateUnknown, false, over) == Event::Nothing);
        Check("early: the weapon at rest", m.Update(1437 + kEndFloorMs, 0.0f, 0x101, kMoveStateUnknown, false, over) ==
                                                   Event::Done &&
                                               m.endedBy() == EndedBy::Weapon);
        GameMove p = landed(kind);
        AfterLanding wants;
        wants.wants = true;
        Check("early: the player", p.Update(2200, 0.0f, 0x101, kMoveStateUnknown, false, wants) == Event::Done &&
                                       p.endedBy() == EndedBy::Player);
    }
    {
        GameMove m;
        m.SetEndByAction(true);
        m.Start(Kind::Finisher, 1000, 10.0f, 0x100);
        AfterLanding both;
        both.weaponOver = both.wants = true;
        Check("early: never before it lands", m.Update(1200, 10.0f, 0x101, kMoveStateUnknown, false, both) == Event::Nothing);
        GameMove o = landed(Kind::Counter);
        Check("early: the other kinds as before", o.Update(1900, 0.0f, 0x101, kMoveStateUnknown, false, both) == Event::Nothing);
    }
    Check("wants: a stroke after the follow-through", WantsControl(950, 940, 0, 700, 900));
    Check("wants: not the stroke of before", !WantsControl(950, 480, 0, 700, 900));
    Check("wants: not yet", !WantsControl(650, 640, 900, 700, 900));
    Check("wants: the stick held", WantsControl(910, 0, 210, 700, 900) && !WantsControl(910, 0, 120, 700, 900));
    Check("wants: 0 is never", !WantsControl(2000, 1900, 900, 0, 0));
}

int main() {
    TestFinisher();
    TestEndByAction();
    TestEndEarly();
    TestGameMove();
    TestBroken();
    for (const float fps : {60.0f, 72.0f, 144.0f}) {
        const float dt = 1.0f / fps;
        ClimbGate gate;
        float control = 1.0f, largest = 0.0f;
        const auto run = [&](float seconds, bool airborne, float reach) {
            for (int i = 0; i < static_cast<int>(seconds * fps + 0.5f); ++i) {
                gate.Update(airborne, reach, false, false, dt);
                largest = std::fmax(largest, std::fabs(gate.control() - control));
                control = gate.control();
            }
        };

        // The logged jumps, including the 11 seconds of jumping on the spot.
        run(1.0f, false, -50.0f);
        for (const float reach : {-19.0f, -4.0f, -18.0f, -9.0f, -24.0f}) {
            run(1.1f, true, reach);
            Check("a jump is not a climb", !gate.climbing() && control == 1.0f, control);
            run(0.1f, false, -50.0f);
        }
        // Reaching up on the ground (a gesture, a bow shot) is not a climb either.
        run(2.0f, false, 40.0f);
        Check("reaching up on the ground is not", !gate.climbing() && control == 1.0f);

        // The climb at 17:05:28: a jump, the grab, then the pull-up with low hands.
        run(0.3f, true, -50.0f);
        Check("not yet", !gate.climbing());
        run(0.3f, true, 30.0f);
        Check("the grab is a climb", gate.climbing());
        run(0.2f, true, 27.0f);
        Check("the game has his body", control < 0.02f, control);
        run(0.9f, true, -50.0f);
        Check("still climbing as he pulls up", gate.climbing() && control == 0.0f, control);

        // A moment on the ground between holds does not end it; landing does.
        run(0.3f, false, -40.0f);
        Check("a short touch does not end it", gate.climbing());
        run(0.4f, true, -20.0f);
        run(0.3f, false, -40.0f);
        Check("touches do not add up", gate.climbing());
        run(0.3f, false, -40.0f);
        Check("landing ends it", !gate.climbing());
        run(1.5f, false, -40.0f);
        Check("the player has his body again", control == 1.0f, control);
        Check("control never jumps", largest < 0.3f, largest);

        // Riding, gaps and bad readings.
        run(0.5f, true, 30.0f);
        gate.Update(true, 30.0f, false, true, dt);
        Check("riding ends it", !gate.climbing() && gate.control() == 1.0f);
        run(0.5f, true, 30.0f);
        gate.Update(true, -50.0f, false, false, 2.0f);
        Check("a gap starts again", !gate.climbing() && gate.control() == 1.0f);
        gate.Update(true, NAN, false, false, dt);
        Check("NaN is not a climb", !gate.climbing() && gate.control() == 1.0f);
        gate.Update(true, 30.0f, false, false, 0.0f);
        gate.Update(true, 30.0f, false, false, NAN);
        Check("bad time changes nothing", !gate.climbing() && gate.control() == 1.0f);
    }

    // Thatch: low hands, "on the ground", and the game's from start to finish. A hop
    // off it is the player's, and a grab that ends on it does not outlast it.
    for (const float fps : {60.0f, 72.0f, 144.0f}) {
        const float dt = 1.0f / fps;
        ClimbGate gate;
        float control = 1.0f, largest = 0.0f;
        const auto run = [&](float seconds, bool airborne, float reach, bool thatch) {
            for (int i = 0; i < static_cast<int>(seconds * fps + 0.5f); ++i) {
                gate.Update(airborne, reach, thatch, false, dt);
                largest = std::fmax(largest, std::fabs(gate.control() - control));
                control = gate.control();
            }
        };
        run(6.0f, false, -40.0f, true);
        Check("the game has him on thatch", gate.climbing() && control == 0.0f, control);
        run(0.05f, true, -40.0f, false);
        Check("a hop off is the player's", !gate.climbing());
        run(1.2f, true, -40.0f, false);
        Check("with all of him back", control == 1.0f, control);

        run(0.5f, true, 30.0f, false);
        Check("a grab", gate.climbing());
        run(1.0f, false, -40.0f, true);
        run(0.05f, true, -40.0f, false);
        Check("a grab onto thatch is over with it", !gate.climbing());
        Check("thatch control never jumps", largest < 0.3f, largest);
        run(0.5f, false, -40.0f, true);
        gate.Update(false, -40.0f, true, true, dt);
        Check("riding ends it on thatch too", !gate.climbing() && gate.control() == 1.0f);
    }

    // The hop: once for each time on thatch, only going down, and only where it is safe.
    for (const float fps : {60.0f, 72.0f, 144.0f}) {
        const float dt = 1.0f / fps;
        const auto hops = [&](HopGate& gate, float seconds, bool thatch, bool pushing,
                              float fall, float height, float away) {
            int count = 0;
            for (int i = 0; i < static_cast<int>(seconds * fps + 0.5f); ++i) {
                count += gate.Update(thatch, pushing, fall, height, away, dt) ? 1 : 0;
            }
            return count;
        };
        {
            HopGate gate;
            Check("not while still", hops(gate, 5.0f, true, false, 0.0f, 100.0f, 50.0f) == 0);
            Check("not going up", hops(gate, 2.0f, true, true, -120.0f, 100.0f, 50.0f) == 0);
            Check("not going sideways", hops(gate, 2.0f, true, true, 7.0f, 100.0f, 50.0f) == 0);
            Check("not without the stick", hops(gate, 2.0f, true, false, 110.0f, 100.0f, 50.0f) == 0);
            Check("going down hops once", hops(gate, 2.0f, true, true, 110.0f, 100.0f, 50.0f) == 1);
            Check("and not again on the same roof",
                  hops(gate, 5.0f, true, true, 110.0f, 100.0f, 50.0f) == 0);
            hops(gate, 0.1f, false, true, 110.0f, 100.0f, 50.0f);
            Check("nor after a flicker", hops(gate, 5.0f, true, true, 110.0f, 100.0f, 50.0f) == 0);
            hops(gate, 1.0f, false, false, 0.0f, 0.0f, 0.0f);
            Check("but next time, yes", hops(gate, 3.0f, true, true, 110.0f, 100.0f, 50.0f) == 1);
        }
        const auto safe = [&](float height, float away) {
            HopGate gate;
            return hops(gate, 3.0f, true, true, 110.0f, height, away) == 1;
        };
        Check("the recorded hops were safe", safe(283.0f, 100.0f) && safe(117.0f, 0.0f));
        Check("a short drop is safe", safe(0.0f, 0.0f) && safe(17.0f, 120.0f));
        Check("too high", !safe(301.0f, 50.0f) && !safe(900.0f, 50.0f));
        Check("below the last ground is unknown", !safe(-1.0f, 50.0f) && !safe(-338.0f, 50.0f));
        Check("too far from it", !safe(100.0f, 401.0f) && !safe(100.0f, -1.0f));
        Check("unreadable is not safe", !safe(NAN, 50.0f) && !safe(100.0f, NAN));
        {
            HopGate gate;
            Check("not while getting on", hops(gate, 0.4f, true, true, 110.0f, 100.0f, 50.0f) == 0);
            HopGate loaded;
            loaded.Update(true, true, 110.0f, 100.0f, 50.0f, 2.0f);
            Check("not right after a menu or load",
                  hops(loaded, 5.0f, true, true, 110.0f, 100.0f, 50.0f) == 0);
            HopGate bad;
            Check("not at an unreadable speed",
                  hops(bad, 3.0f, true, true, NAN, 100.0f, 50.0f) == 0);
            Check("bad time does nothing", !bad.Update(true, true, 110.0f, 100.0f, 50.0f, NAN));
        }
    }

    // Hiding his body: only where there are limits, only past them, and no flicker.
    {
        constexpr float kDeg = 0.0174532925f;
        const struct {
            const HideLimits* limits;
            float hide, show;
        } places[] = {{&kThatchLimits, 90.0f, 75.0f}, {&kSaddleLimits, 120.0f, 105.0f}};
        for (const auto& place : places) {
            for (const float side : {-1.0f, 1.0f}) {
                const auto at = [&](HideGate& gate, float degrees) {
                    return gate.Update(place.limits, side * degrees * kDeg);
                };
                HideGate gate;
                Check("facing his way shows him", !at(gate, 0.0f));
                Check("so does anything short of the limit", !at(gate, place.hide - 2.0f));
                Check("past it hides him", at(gate, place.hide + 2.0f));
                Check("and behind, across the seam",
                      at(gate, 179.0f) && at(gate, -179.0f) && at(gate, 190.0f));
                Check("no flicker between the limits",
                      at(gate, place.hide - 2.0f) && at(gate, place.hide + 1.0f) &&
                          at(gate, place.show + 2.0f));
                Check("facing back shows him", !at(gate, place.show - 2.0f));
                Check("and stays so between the limits", !at(gate, place.hide - 2.0f));
                at(gate, 170.0f);
                Check("leaving shows him", !gate.Update(nullptr, side * 170.0f * kDeg));
                Check("elsewhere never hides him", !gate.Update(nullptr, 180.0f * kDeg));
                at(gate, 170.0f);
                Check("a bad angle shows him", !gate.Update(place.limits, NAN));
            }
        }
        // A glance over the shoulder is free on the horse, though not on thatch.
        HideGate saddle, thatch;
        Check("a glance is free in the saddle", !saddle.Update(&kSaddleLimits, 110.0f * kDeg) &&
                                                    thatch.Update(&kThatchLimits, 110.0f * kDeg));
        // Going from one place to another does not carry a hidden state over.
        Check("thatch to saddle starts shown", !thatch.Update(&kSaddleLimits, 110.0f * kDeg));
    }

    // Rolls: a dodge, speed and low hips together, and nothing less.
    for (const float fps : {60.0f, 72.0f, 144.0f}) {
        const float dt = 1.0f / fps;
        RollGate gate;
        float largest = 0.0f, control = 1.0f;
        const auto run = [&](float seconds, bool dodged, float hips, float speed) {
            for (int i = 0; i < static_cast<int>(seconds * fps + 0.5f); ++i) {
                gate.Update(dodged, hips, speed, false, dt);
                largest = std::fmax(largest, std::fabs(gate.control() - control));
                control = gate.control();
            }
        };
        run(1.0f, true, 91.0f, 420.0f);
        Check("a quick dodge keeps the hands", !gate.rolling() && control == 1.0f);
        run(1.0f, true, 71.0f, 400.0f);
        Check("so does dodging while crouched", !gate.rolling() && control == 1.0f);
        run(1.0f, false, 43.0f, 311.0f);
        Check("a hard landing is not a roll", !gate.rolling() && control == 1.0f);
        run(1.0f, true, 52.0f, 30.0f);
        Check("nor is kneeling after B", !gate.rolling() && control == 1.0f);

        run(0.1f, true, 80.0f, 600.0f);
        run(0.3f, true, 34.0f, 716.0f);
        Check("a roll is", gate.rolling() && control < 0.01f, control);
        run(0.2f, false, 24.0f, 120.0f);
        Check("until he is up, even slowing down", gate.rolling() && control == 0.0f);
        run(0.1f, false, 80.0f, 417.0f);
        Check("getting up ends it", !gate.rolling());
        run(1.2f, false, 91.0f, 417.0f);
        Check("the hands come back", control == 1.0f, control);

        run(0.3f, true, 30.0f, 700.0f);
        run(1.6f, false, 30.0f, 0.0f);
        Check("it cannot get stuck", !gate.rolling());
        run(1.2f, false, 30.0f, 0.0f);
        Check("even if he stays low", control == 1.0f, control);
        Check("roll control never jumps", largest < 0.35f, largest);

        run(0.3f, true, 30.0f, 700.0f);
        gate.Update(true, 30.0f, 700.0f, true, dt);
        Check("riding or climbing ends it", !gate.rolling() && gate.control() == 1.0f);
        run(0.3f, true, 30.0f, 700.0f);
        gate.Update(true, 30.0f, 700.0f, false, 2.0f);
        Check("so does a gap", !gate.rolling() && gate.control() == 1.0f);
        gate.Update(true, NAN, 700.0f, false, dt);
        gate.Update(true, 30.0f, NAN, false, dt);
        Check("bad readings do not start it", !gate.rolling() && gate.control() == 1.0f);
        control = 1.0f;
        run(0.1f, true, 30.0f, 700.0f);
        gate.Update(true, NAN, 700.0f, false, dt);
        Check("a bad reading ends it", !gate.rolling());

        // Straight from a roll into a climb: the arms must not come back in between.
        RollGate rolled;
        ClimbGate climbed;
        float last = 1.0f, jump = 0.0f;
        for (int i = 0; i < static_cast<int>(1.5f * fps); ++i) {
            const float t = static_cast<float>(i) * dt;
            const bool hold = t >= 0.4f;  // he grabs a hold in mid-roll
            climbed.Update(hold, hold ? 30.0f : -50.0f, false, false, dt);
            rolled.Update(t < 0.4f, t < 0.45f ? 30.0f : 90.0f, 700.0f, false, dt);
            const float now = std::fmin(climbed.control(), rolled.control());
            jump = std::fmax(jump, std::fabs(now - last));
            if (t > 0.35f) {
                Check("the game keeps his arms from roll to climb", now < 0.5f, now);
            }
            last = now;
        }
        Check("from roll to climb without a jump", jump < 0.35f, jump);
        Check("and the climb ends up with them", last == 0.0f && climbed.climbing(), last);
    }

    std::printf("nativeclimb: self-test %s checks=%d failures=%d\n",
                g_failures ? "FAILED" : "PASSED", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
