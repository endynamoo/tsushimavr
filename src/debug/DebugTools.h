#pragma once

// The mod's newer diagnostics, each behind a switch file of the launcher's Debug tab
// (docs/DEBUG-TOOLS.md). They only read the game, from a thread of their own, and log plain
// lines, rate-limited:
//   sync_marks.txt   "mark: N" every second (with the frames presented), and a line whenever a
//                    switch file in the game folder comes or goes: to line a video up with the log.
//   enemy_census.txt every second, the enemies near Jin: class, health, guard points, life, move
//                    and pair state, the wave's role and order, distance, whether he is in Jin's
//                    ring of incoming attacks or his attack target; a count line, and a row for
//                    each one whose row changed.
//   jin_states.txt   Jin's move, pair and partner, life, horse, and whether an enemy's pair holds
//                    him, as they change, with his health, action, speed and target: who has his
//                    body in a fight, on foot or riding.
//   miss_mark.txt    L3 after a swing that should have hit: the last 1.5 s of the blade (images,
//                    tip speed, rays, refusals), the nearest enemy, and a verdict.
// The enemies come from the directors' waves (NoteDirector), Jin's ring of incoming attacks,
// his attack target and his pair partner: those in a fight with him.

#include <cstdint>
#include <string>

#include "game/NpcTrace.h"

namespace tsv::debugtools {

// After the game's other probes (supported build only); Stop before they go.
void Start(const std::wstring& dir);
void Stop();

// From MoreAttackers' wave hooks (the game thread): a director that started a wave.
void NoteDirector(uintptr_t director);

// From the virtual pad (ViGEmGamepad.cpp), as L3 goes down: a miss mark, if miss_mark.txt is on.
void OnMissButton();

// The miss marker's feed, from realhit::Update (the camera thread). Cheap when miss_mark.txt is
// off. One call a blade image, then the rays cast for it and any refusal in it.
// `tipSpeed`: the swing's own tip speed (Jin's space); `run`: Jin's speed (cm/s).
void SwingImage(const float hilt[3], const float tip[3], float tipSpeed, bool active, bool spent,
                uint32_t swing, float run);
void SwingRays(int rays, bool hit);
// `why` must be a string literal (it is kept, not copied).
void SwingRefused(const char* why, uintptr_t target);

// The living enemies near Jin (the wave directors' members and his attack ring, as the census
// finds them, whether or not its switches are on): their places (feet, the game's space), at
// most `most`. For the arrow's aim help (ArrowAssist.h).
int EnemyPlaces(float (*out)[3], int most);

// The same living enemies for a standoff's start and cues (Standoff.cpp): where each is from
// Jin on the flat (cm), his AI's behaviour flags ([person+0xB8]+0x218, AllowStandOff 0x20000),
// and whether he is in Jin's ring of incoming attacks and not waiting there. Only those the
// roster finds: the wave directors' members and Jin's ring, target and partner, so enemies who
// have not noticed Jin may be missing [to check in the headset]. Returns how many, at most
// `most`; `*everyone` gets how many people the roster had, dead or alive.
struct NearFoe {
    float dx = 0.0f, dy = 0.0f;
    bool flagsKnown = false;
    uint32_t flags = 0;
    bool attacking = false;
    uintptr_t who = 0;  // the person (Mushin's dash target)
    float dz = 0.0f;       // his feet above Jin's, cm (AllFoesNear)
    bool aware = true;     // in the census (he fights Jin); AllFoesNear: false for the others
    int32_t archetype = -1;
};
int NearFoes(NearFoe* out, int most, int* everyone);

// EVERY living hostile person within `radius` cm of Jin on the flat, aware of him or not:
// archers on watch and groups that have not noticed him too (AllFoes.h has the source, the
// rules and how sure each is). The census's people first (aware), then the others the game
// put in the world (unaware). The standoff's start and dash chain and Mushin's dash use it.
// Any thread; a few hundred guarded reads.
struct FoeCount {
    int listed = 0;     // returned
    int aware = 0;      // of them, in the census
    int unaware = 0;    // of them, not in the census
    int roster = 0;     // the census had this many, dead or alive
    int world = 0;      // characters the game has in its world now (the hooks' set)
    bool hooked = false;  // the world's hooks are in (else only the census)
};
int AllFoesNear(NearFoe* out, int most, float radius, FoeCount* count);

// One person now (the kunai's target, KunaiArc.h): false when `who` is no longer a person (freed,
// or another kind of thing now). `at` his feet (cm, the game's space); `down` whether he is down
// or dead (life state 2 or 3, or no health). Any thread; a few guarded reads. A CHorse (a horse,
// or a bear: AnimalKind.h) counts too since 2026-12-18, so a kunai or an arrow keeps following
// an animal it took (EnemyAITargets.h); the lists that feed the other callers hold people only.
bool PersonNow(uintptr_t who, float at[3], bool* down);

// The animals and horses the game has in its world within `radius` cm of Jin on the flat (the
// add and take hooks' set, AllFoes.h), living or not, as read: for EnemyAI's target list
// (EnemyAIGame.cpp), which judges them. Empty without the world's hooks. `ridden`: the one Jin
// rides now; `heroHorse`: a CHorse whose IS_HERO_HORSE byte is set. Any thread.
struct NearBeast {
    uintptr_t who = 0;
    float dx = 0.0f, dy = 0.0f, dz = 0.0f;  // from Jin's feet, cm
    int32_t archetype = -1;
    bool horseClass = false;  // a CHorse (else a CStep)
    bool heroHorse = false;
    bool ridden = false;
    float health = -1.0f;
    int32_t life = -9;
};
int BeastsNear(NearBeast* out, int most, float radius, int* world);

// The same world list, the other side: Jin's living allies within `radius` cm on the flat
// (AllFoes.h JudgeAlly: of side 1 or 2 and not the hostile one). For the horde's count of the
// beach (IntroHorde.h), whose samurai are in none of its tracked rosters. Empty without the
// world's hooks. Any thread.
int AlliesNear(NearFoe* out, int most, float radius, FoeCount* count);

// Whether the game has `who` in its world now (the add and take hooks' set, AllFoes.h). False
// without the hooks. For legends_enemies.txt (LegendsEnemiesGame.cpp), which writes to a
// swapped enemy only while the game still has him. Any thread.
bool InWorld(uintptr_t who);

// Jin's own horse in the game's world (a CHorse whose IS_HERO_HORSE byte is set, AnimalKind.h),
// the nearest to `around` (world cm) within `radius` on the flat; 0 when none, or without the
// world's hooks. For the auto mount (AutoMount.h) before his first ride, or after the horse he
// rode last left the world. Any thread; a guarded read of each character.
uintptr_t HeroHorseInWorld(const float around[3], float radius);

// Whether `who` is in a fight with Jin as the same roster finds it: a wave director's member,
// in Jin's ring of incoming attacks, his attack target or his pair partner. For the tanto's
// assassination (Tanto.h), which is never on an enemy aware of Jin. Any thread.
bool InFight(uintptr_t who);

// battlefield.txt `probe` (game/NpcTrace.h): while on, the add-to-world hook keeps the game's
// stack (return addresses and their functions, unwound by the game's own .pdata) of every
// character it adds. Read only; off by default. Any thread.
void TraceAdds(bool on);
// The newest stack kept for `person` (false: added while the trace was off, or no hook).
// `total` (optional): stacks kept so far. Any thread.
bool AddedBy(uintptr_t person, npctrace::Added* out, uint64_t* total);
// Whether the add and take hooks are in.
bool WorldHooked();

}  // namespace tsv::debugtools
