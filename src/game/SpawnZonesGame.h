#pragma once

#include <string>

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// Spawn zones, the game side (zones.txt; the rules in SpawnZones.h, the research and design in
// docs/SPAWN-ZONES.md). Two mid hooks in the systemic manager's state 6 (+0x9FD649: the zone's
// 4x4 written into manager+0x1E0; +0x9FD696: the proxy +0x9FAC70 returned swapped for a free one
// of the zone's kind), byte-checked first; the game's point checks, AI, streaming and clean-up
// stay its own. The zones' states run on the game's thread (every image, four times a second);
// zones.txt, the marks and the zone book (one file per game slot, beside the territory book) on
// the control thread.
namespace tsv::spawnzones {

// The war table's "Mark" row (WarTableGame.cpp): a zone at the onryō's place and
// facing is added to zones.txt at the next image, as Ctrl+F7 does. Any thread.
void AskMark();

// fortress_react.txt `dead` (FortressReactGame.cpp, its file read): the bodies wanted round each
// stronghold (fortify level 3), the battlefield dead (SpawnZones.h BattlefieldSpots); 0 none. Any
// thread.
void SetBattlefieldDead(int bodies);

// The follower probe (FollowerProbe.h, docs/MACRO-PROBES.md): one group of the game's own of an encounter
// kind (0 Japanese, 1 JapaneseTertiary, 11 RoninOnly), in place of the next group the game draws by
// itself: at that spot, checked by the game and out of the onryō's view, with a free proxy of the
// kind (the swap the zones and the roads make). One group an ask; nothing with no ask. Any thread.
struct GroupAsk {
    enum class State : uint8_t { None, Waiting, Placed };
    State state = State::None;
    int encounter = -1;
    float at[3] = {};      // Placed: its spot (world cm)
    int noProxy = 0;       // draws passed over: no free proxy of the kind
    bool hooked = false;   // the swap's hooks are in and zones.txt is on
};
void AskGroup(int encounter);
void DropGroupAsk();
GroupAsk GroupAskNow();

// The feature table's row (src/feature/Features.cpp): the hooks' install, zones.txt's read and
// the book's files (control thread), every image (the game's thread).
feature::Feature& TableRow();

}  // namespace tsv::spawnzones
