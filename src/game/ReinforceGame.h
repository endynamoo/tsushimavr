#pragma once

#include <cstdint>
#include <string>

#include "game/Reinforce.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// Heat and the relief director, the game side (reinforce.txt; the rules in Heat.h and Reinforce.h,
// the design in docs/MACRO-LOOP.md 3 and 8, WP3). NOT SHIPPED until its headset pass: off without
// reinforce.txt (an empty file is on). On the game's thread, four times a second while in play:
//   - the contested place: the nearest place the Mongols hold (the territory book: occupied, being
//     cleared or retaken) within liberation.txt's `clear` m of the samurai, kept until the samurai
//     is `leave` m away or it falls;
//   - its heat (Heat.h) from the sneak meters (SneakNotice.h TakeNoticed), its alarm
//     (FortressGame.h AlarmNear), the open kills near it (the spawn system's death feed, a kill
//     open when an enemy near is aware of the samurai or the place is alarmed), the horn
//     (SneakNotice.h TakeCalls), the gait inside it and the party (SetParty; 0 until followers);
//   - the director (Reinforce.h Tick): no alarm, no relief; the clock; the waves from a) held
//     places near (their encounters alarmed), b) members added out of view to the place's own
//     rosters, c) members added to a roster far out on the side away from the approach, then
//     alarmed; the members through the spawn system's guarded caller Relief (the cap, the
//     frame-rate guard and the budget, a few at a time);
//   - when it falls (the book's move to freed): the verdicts Unseen, Swift and Unbroken, logged,
//     kept for VerdictFor and shown in the ink banner; relief still on the road is released.
// Writes nothing itself: the alarm through the fortress loop's setter, the members through the
// spawn system.
namespace tsv::reinforce {

// reinforce.txt in `dir` (the game folder), live. Control thread, twice a second.
void ReadSwitch(const std::wstring& dir);

// Every image of the main view, the game's thread.
void NoteImage(bool gameplay, bool menu);

// The hand-off flag for the fixed waves (WP1: FortressReact's level-3 counter wave, the fortress
// loop's Counter): the director sends the waves (reinforce.txt on and not `probe`). Any thread.
bool Directs();

// The followers in the party (WP6; 0 until then): straw-men and Legends fighting (not on Hide).
// Any thread.
void SetParty(int straw, int legends);

// The gear's perks (WP2's totals; 0 until read): Muffled and Rally (0 to 0.9), Swift (seconds added
// to the first relief's delay). Any thread.
void SetPerks(float muffled, float rally, float swiftS);

// A place's heat now (0 to 100), or as it was left after its fight (the last 16 places); 0 for a
// place never contested. For WP1's book (heatMilli) and the raids' threat. Any thread.
float HeatOf(uint64_t id);

// The verdicts of the last fall of `id` (the last 8 kept). False: none known. Any thread.
bool VerdictFor(uint64_t id, Verdict* out);

// The feature table's row (src/feature/Features.cpp).
feature::Feature& TableRow();

}  // namespace tsv::reinforce
