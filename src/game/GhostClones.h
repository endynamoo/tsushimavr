#pragma once

#include <cstddef>
#include <cstdint>

#include "game/GhostHost.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// Ghost Host's visible clones (ghost_host.txt "visible" and "visible probe"; GhostHost.h has
// the rules, build/housekeeping/captures/GHOST-HOST-VISIBLE-RESEARCH-2026-12-08.md the
// research). Each ghosted enemy gets a real person of the game's: a new member of a roster the
// horde's hooks keep (MoreEnemies.cpp MakeClone), turned to Jin's side when it appears
// (faction Japanese written to +0x3670, the hero relationship Buddy through the game's own
// setter +0x69F4B0), led to the ghost's anchor in front of the enemy (RoomMove.cpp Lead), and
// asked one of its own weapon's attacks at that enemy on each echoed swing (+0x873320, reason
// 123, a target spec of its own). A ghost whose clone could not be made, died or went, is the
// invisible echo, as before. Everything is logged, as nothing of it has been seen in the game.
namespace tsv::ghostclones {

// base: the game's image. Checks the bytes of every function it calls; without them, no
// clone is ever made (the log says which).
void Install(uintptr_t base);

// Any thread: `person` is one of the clones now (RealHit's ally check, Ghost Host's list).
bool IsClone(uintptr_t person);

// The camera update (RealHit.cpp GhostHostStep), the game's thread.
// On the cast: "visible probe" logs what a clone would be made from; "visible" starts them.
void Begin(const ghosthost::Config& c, uintptr_t jin, const uintptr_t* foes, int n, uint64_t now);
// Each frame while the spell is up: clones for new ghosts, the ones that appeared turned, all
// led to their anchors.
void Step(const ghosthost::Config& c, uintptr_t jin, const uintptr_t* foes, int n, uint64_t now);
// An echoed swing: each clone that is up is asked an attack at its enemy. Returns how many the
// game took.
int Swing(const ghosthost::Config& c, uint32_t number);
// The clone standing for `foe`, up and alive, or 0 (the echo's ray starts at it then).
uintptr_t CloneFor(uintptr_t foe);
// The spell ends: every clone is taken out of its roster again.
void End(const char* why);

// The game's thread: `person` (one of the mod's, made in a hostile roster) turned to Jin's side
// as a clone is (faction Japanese unless its roster overrides it, hero relationship Buddy by the
// game's setter): the Spirit Dog (SpiritDog.h). False if the code is not as expected or both
// failed; `said` says what was done, for the log.
bool TurnToJin(uintptr_t person, char* said, size_t size);

// Any thread (BlockHit's hit request): `attacker` swung `weapon` at Jin. Its current ability's
// key is learned for his archetype (GhostHost.h AttackKeys).
void NoteAttack(uintptr_t attacker, uintptr_t weapon);

// A person's side as the game has it, read only (the follower probe, FollowerProbe.h).
struct SideRead {
    bool person = false;         // it is one, and the reads went through
    int32_t faction = -1;        // +0x3670
    int32_t relation = -1;       // +0x367C, the hero relationship (0 Buddy, 1 BuddyIndependent, 2 Enemy)
    int32_t team = -1;           // the roster's team id ([[+0x3E90]+0x28]+0x24C)
    int32_t archetype = -1;
    int towards = -1;            // the game's RELATIONSHIP_TOWARDS to `other`: 1 allied, 2 hostile, 0 none
    int side = -1;               // the game's side test (1, 2)
    bool enemySide = false;      // that side is the enemies'
};
SideRead ReadSide(uintptr_t person, uintptr_t other);
// Whether the relationship query and TurnToJin were found as expected.
bool SidesReady();

// One attack asked of `person` at `foe`, as the clones are asked on each swing (a follower's,
// FollowersGame.cpp): its archetype's learned key when its weapon has it, else an attack of its own weapon's.
// `asker` (0 to kMostAskers - 1): the caller's place for the target spec, kept between asks. `turn` picks
// among the attacks. 1 the game took it, 0 it said no, -1 not asked or it threw (`said`: which). The
// game's thread.
inline constexpr int kMostAskers = 8;
int AskAttack(int asker, uintptr_t person, uintptr_t foe, uint32_t turn, char* said, size_t size);
// The asker's target let go of (its follower is gone, or has nobody to fight).
void DropAttack(int asker);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P3): its install.
feature::Feature& TableRow();

}  // namespace tsv::ghostclones
