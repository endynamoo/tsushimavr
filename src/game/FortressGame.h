#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// The fortress loop's first slice, the game side (fortress.txt; the rules in Fortress.h, the
// player's page docs/FORTRESS.md, the research and the design in
// build/housekeeping/captures/FORTRESS-SYSTEMS-2026-12-08.md). A dev switch, off without its
// file; with `probe` (or an empty file) it only reads and logs.
namespace tsv::fortress {

// fortress.txt in `dir` (the game folder), live; writes the game thread's lines to the log.
// Control thread, twice a second.
void ReadSwitch(const std::wstring& dir);

// Every image of the main view (as occupation::NoteImage has them): the readings, the events
// and the counter-attack's waves run here, on the game's thread.
void NoteImage(bool gameplay, bool menu);

// The challenge (ChallengeGame.h): the game's own alarm (its setter, level 2, as ENSURE_ALARMED
// calls it) raised on every encounter whose rosters hold one of `people`, so they come at Jin
// and fight as the game has them. Needs no fortress.txt. The game's thread only.
struct AlarmResult {
    bool ready = false;   // the game's code is as expected
    int found = 0;        // of `people`, found in an encounter's roster
    int raised = 0;       // encounters raised now
    int already = 0;      // encounters already alarmed
    const char* why = ""; // not ready: why
};
AlarmResult RaiseAlarmFor(const uintptr_t* people, int n);

// fortress_react.txt (FortressReactGame.cpp): the encounters with a hostile member standing within
// `cm` (flat) of `at` (world cm). An encounter's +0x2A0 list holds roster MEMBERS (read as rosters
// before 12-18, which found no encounter at all: CAMPS-AND-FORTRESSES.md 4). AlarmNear: the highest
// alarm among them (0..3), -1 for none or the code not as expected. RaiseAlarmNear: each of them
// below `level` (2 alarmed, 3 critical) raised to it through the game's setter. The game's thread
// only.
int AlarmNear(const float at[3], float cm);
AlarmResult RaiseAlarmNear(const float at[3], float cm, int level);

// The alarm of a place of the territory book as everything acts on it (AlarmHold.h PlaceAlarm): held,
// so a level read for a moment does not count. One state per place (`id`), shared by the relief
// director, the territory's Unseen and Swift, and fortress_react's sight and death verdicts: whoever
// asks first reads the game (at most every 0.4 s of play per place), the others get that read. Dropped
// at a load. `at` (cm) and `cm` as for AlarmNear. The game's thread only.
struct PlaceAlarmRead {
    bool known = false;      // a level counts
    int held = -1;           // the level that counts (-1 none yet, or no encounter near)
    int read = -1;           // as last read
    int aware = 0;           // living fighters of its encounters who know of the samurai now (the
                             // game's awareness state 3; 0 when that code is not as expected)
    uint32_t flaps = 0;      // changes so far that did not hold: the last one's level, and how long
    int flapLevel = -1;
    uint64_t flapMs = 0;
};
PlaceAlarmRead HeldAlarm(uint64_t id, const float at[3], float cm);

// --- The garrison by mission (docs/MACRO-LOOP.md 2.2, CAMPS-AND-FORTRESSES.md "minimal change" 1) --
//
// Every roster with a hostile fighter standing (MoreEnemies.h HostileRostersNear, the whole world),
// its owning task word (+0xD8) resolved to its mission (+0x6CD560's walk, its code checked). A
// marked camp's liberation mission is the territory book's id of the camp, so the camp's garrison is
// byMission[id]. The game's thread only; once per territory tick.
struct MissionGarrison {
    int rosters = 0;   // its rosters with a fighter standing
    int standing = 0;  // hostile fighters standing in them (the mod's own members not counted)
    float at[3] = {};  // one of them (cm)
};
struct GarrisonReading {
    bool ready = false;     // the code is this build's and the task graph is up
    bool complete = false;  // every hostile roster fitted (else an absent mission says nothing)
    int rosters = 0;        // hostile rosters read
    int unresolved = 0;     // of them, whose word did not resolve to a mission
    const char* why = "";   // not ready: why
    std::map<uint64_t, MissionGarrison> byMission;
};
GarrisonReading GarrisonsByMission(const float jin[3]);

// The relief director's hand-off (reinforce.txt, WP3: docs/MACRO-LOOP.md 3.2.6): while handed off,
// fortress.txt's counter-attack waves after a liberation and fortress_react's level-3 counter wave
// step aside (logged once each). Raids keep their own counter-attack. Any thread.
void HandOffWaves(bool toRelief);
bool WavesHandedOff();

// --- Raids (raids.txt, RaidsGame.cpp, docs/RAIDS.md): the counter-attack and the retake, for a
// raid. The game's thread only (RaidsGame's image call runs after this row's).

// Keeps the fortress reader running for raids even with fortress.txt off (its own lines then
// stay quiet).
void WantRaids(bool on);

struct RaidOrder {
    uint64_t id = 0;     // the raided place (territory::Place::id)
    float pos[3] = {};   // its place (cm): matched to a fortress when `id` is not one's key
    bool real = false;   // send the waves (else they are only logged)
    int waves = 2, size = 4;
    uint32_t gapMs = 30000;
    float holdM = 150.0f;
};
// Starts a raid's counter-attack on the fortress at the place, its first wave at once. False
// (and logged) when no fortress near Jin matches it.
bool StartRaid(const RaidOrder& order);
// Drops a raid's counter-attack (a load, or the raid ended).
void EndRaid(uint64_t id);

struct RaidNews {
    uint64_t id = 0;   // the RaidOrder's id
    int step = 0;      // 1 a wave, 2 held, 3 lost (fortress::Step)
    int made = 0;      // a wave: attackers made (0 none, -1 only logged)
};
std::vector<RaidNews> TakeRaidNews();

// A lost raid's camp put back under Mongol control on the map (the re-occupation, through the
// task graph's gate), when nothing else holds the gate. `real` false: only logged.
void RetakeForRaid(uint64_t id, const float pos[3], bool real);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P2):
// fortress.txt's read, and every image.
feature::Feature& TableRow();

}  // namespace tsv::fortress
