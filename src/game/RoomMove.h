#pragma once

#include <cstdint>

#include "game/Lunge.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// Room scale: moves Jin's real position. The logic is in RoomFollow.h.
//
// The game works out his next position (+0x220), and +0x93FA80 copies it over his current
// one (+0x120). The move is added to the next position just before that copy. It never
// changes his height: the game keeps him on the ground, and pushes him out of walls.
namespace tsv::roommove {

// base: the game's image. If the game's code is not as expected, nothing is ever moved.
void Install(uintptr_t base);
void Remove();
bool Ready();
// The game's own fight flag on Jin (+0x5AC & 0x20, the same the combat pace reads), as of the
// last time he went through the hook; false when he has not for 0.5 s. Any thread.
bool GameFight();
// Jin's own speed on the ground (cm/s, the game's step before the mod's, eased over ~0.1 s), or
// -1 when he has not been through the hook for 0.25 s. Any thread (the crouch at a run,
// Crouch.h Presser).
float JinSpeed();
// A fight as the combat pace takes it: the game's flag, or the last enemy who attacked or was
// hit (NoteFoe) within combatpace::kFightHold s and kFightReach cm of Jin. The flag alone
// missed the fights of bouts 174 and 183. Any thread (NativeDraw.h's put-away escape).
bool InFight();

// Jin, or 0. The hook runs for other objects too, and leaves them alone.
void SetJin(uintptr_t pawn);

// The arm-swing sprint (ArmSprint.h, arm_sprint.txt): his ground speed set to `stretch` x the
// base (ArmSprint.h StepBase: the game's sprint when read, else his run; 1: the game's own), while
// he runs or sprints on his own walk/run (no jump, dodge, roll, pair, dash, Mushin). `armSpeed` (m/s, 0: not sprinting) for the log's
// mapping. Without a new one, 1 after 0.15 s. Any thread (the pad's).
void SetArmSprint(float stretch, float armSpeed = 0.0f);
// combat_pace.txt: in a fight, Jin's slow combat walk is made his usual pace (CombatPace.h).
void SetPace(bool on);
// How far the move stick is pushed, 0 to 1. Without a new one, it is 0 after 0.1 s.
void SetStick(float amount);
// A person who has just attacked, or been hit by Jin. Within 15 m and 8 s, Jin is in a
// fight for the pace even if the game's flag is not set (combatpace::FoeNear).
void NoteFoe(uintptr_t person);
// `free`: on foot, and not climbing, rolling or in a finisher. `finishing`: the enemy in a
// finisher, or 0; the two float together until they meet.
void SetScene(bool free, uintptr_t finishing);
// Not riding or climbing: Mushin's focus makes his steps at his real speed (MushinLayers.h
// Travel), rolls and dodges included.
void SetOnFoot(bool onFoot);
// Any thread: the last SetOnFoot (the move solve, MoveSolveGame.cpp).
bool OnFoot();
// Any thread: a pair moved Jin in his last update (the pace's pair pause: his own pair state or
// one the combat arbiter follows); false when he has not been through the hook for 0.1 s.
bool PairMoves();
// Mushin's strike dash (MushinLayers.h DashZ): while it runs, where Jin will be (cm) and the
// dash's way (radians), for the camera update's ground ray; false when no dash runs. Any thread.
bool DashAim(float at[3], float* way);
// The camera update: the ground's height under Jin for the dash (the higher of the rays at him
// and ahead). Used for kGroundFreshMs.
void SetDashGround(float z);
// The mod's own dash (OwnDash.h DashPull): Jin alone is pulled to `foe` fast, in real time,
// until they meet; 0 ends it. RealHit's camera update.
// `fastest` (cm/s, 0: the dash's own) and `pullTime` (s, 0: the dash's): Kage-Kubi's blink.
void SetDash(uintptr_t foe, float fastest = 0.0f, float pullTime = 0.0f);
// The combat arbiter, each camera update: a pair it follows holds Jin (a pair of ours, or the
// game's own block or parry). Then, as while he is in any pair of the game's himself (read in
// the hook), the game's steps are left as they are: no pace and no room scale, which catches
// up after (CombatPace.h PairPause). Without a new one, it is false after 0.1 s.
void SetHeld(bool held);

// How far he still has to go (cm in the world, X and Y), or zero. Without a new one, it
// stops after 0.1 s. The legacy follow (room_scale.txt `legacy`).
void Ask(const float left[2]);

// room_scale.txt's mode: strict (the default) or the legacy follow (RoomFollow.h).
void SetStrict(bool strict);
// Strict: the player's neck from where it is over Jin (cm in the world, X and Y), as the
// camera measured it with the room already moved by `seenTotal` (State::total). Each update of
// the game moves him by what is still left of it, at once (RoomFollow.h UpdateStrict).
// Without a new one, nothing is moved after 0.1 s.
void AskStrict(const float lead[2], const double seenTotal[2]);

// The charged punch's launch (Launch.h, hand-to-hand H3; the game has no launch call): `person`
// is pushed `distance` cm along the way from Jin (`jin`) to him over `seconds`, eased out, in his
// own move commit (as the finisher pull), up to launch::kMost people at once. `fallback` (X, Y):
// the way if he stands on Jin. `what` names him for the log, `killed`: the punch killed him.
// Never Jin. The camera update; false if his place could not be read.
bool Launch(uintptr_t person, uintptr_t jin, const float fallback[2], float distance,
            float seconds, const char* what, bool killed);
// The camera update, each image: where to look for a wall ahead of each launched person
// (launch::WallRay), at most `most`; a wall met goes back through LaunchWall. A flight whose man
// has not been through the move commit for a second is ended here (its log line).
struct LaunchRay {
    uintptr_t person;
    float from[3];
    float to[3];
};
int LaunchRays(LaunchRay* out, int most);
void LaunchWall(uintptr_t person, const float at[3]);

// The attack lunge (Lunge.h, lunge.txt): Jin pushed along `r` in his own move commit, from his
// next update; it replaces one that still runs. Refused there (and said in the log) when he
// rides, climbs, is in a pair, a finisher or a dash, is not on the ground on his walk/run, or a
// room-scale wall is that way. RealHit's camera update.
void Lunge(const lunge::Request& r);
// The same swing got faster (Lunge.h Trigger's Raise): its push grows.
void LungeRaise(lunge::Source source, uint32_t number, float distance, float seconds, float speed);
// The lunge's wall ray (Lunge.h WallRay) met something at `at`: the push stops kStandOff short of it.
void LungeWall(lunge::Source source, uint32_t number, const float at[3]);

struct State {
    double total[2];  // how far he has really been moved, without what the game undid
    float added;      // cm, ever
    float pushed;     // cm of that the game undid
    bool blocked;     // by a wall
    uint32_t thread;
    bool game;        // a pair moves him now: room scale waits (SetHeld)
    float wall[2];    // while blocked: the way to the wall (unit, world X and Y)
    unsigned walls;   // walls met, ever (strict)
};
State Read();

// Ghost Host's visible clones (GhostHost.h LeadStep, GhostClones.cpp): `person` is led toward
// `to` (the world's X and Y, cm) in his own move commit, at a walk, or in one step from far
// away. Each call renews it; without one for half a second, he is left alone. Up to
// kMostLed people (false: every slot is another's, or not a place). Never Jin. Any thread. The followers
// (FollowersGame.cpp) are led the same way.
inline constexpr int kMostLed = 8;
bool Lead(uintptr_t person, const float to[2]);
void Unlead(uintptr_t person);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P3): its install and removal.
feature::Feature& TableRow();

}  // namespace tsv::roommove
