#pragma once

#include <cstdint>
#include <functional>
#include <string>

#include "game/Followers.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

namespace tsv::bolt {
struct Scene;
}  // namespace tsv::bolt

// The followers in play (followers.txt; the rules Followers.h, the hand commands FollowerCommands.h,
// docs/FOLLOWERS.md): each a copy of a friendly person of the game's own, made through the spawn system
// (its caller Party), looked at where it came out, far from the player, and only then brought along; led
// (RoomMove.h Lead), ordered, asked to strike (GhostClones.h AskAttack), made again 5 s after a load or
// when their group is unloaded, and let go only through spawnsys::Release. Kept beside the territory
// book's files (<slot>.followers), so a load takes the party back with the book and the villages' Food.
// Nothing here writes the game's save.
namespace tsv::followers {

// --- For the Talk page (docs/FOLLOWERS.md "For the Talk page") ----------------------------------------------
//
// Whether somebody can be hired now, and why not (player-facing, one line). False until a copied person was
// seen to come out allied, in this session or one before (Followers.h Proof). Any thread. Asking it also
// has the game's thread look who is near for the next 3 s, so a page that shows it asks each time it is
// drawn; the first answer is "asking around".
struct Answer {
    bool ok = false;
    std::string why;  // "" when ok
};
Answer HireAvailable();
// Sends for `count` straw men from `village` (the territory book's id) at Morale.h's price. It returns at
// once with `asked` (fewer than `count` when the Food, the party or the willing do not reach) or with ask 0
// and `why`. They come once the player is back in play, 5 to 60 s later, one by one; the Food is taken for
// each only as they arrive allied, by this module (EconomyGame.h HireFrom): the page never takes any. Any
// thread.
Hired Hire(uint64_t village, int count);
// The last hire as it stands: `came` counts up, `over` when everyone has come or not. Any thread.
Hired LastHire();
// Called on the game's thread when a hire is over (after its banner).
void ListenHires(std::function<void(const Hired&)> listener);

// The party (Dialogue.h Facts: party, partyMost, fallen). -1 with followers.txt off. Any thread.
int PartyCount();
int PartyMost();
int Fallen();
// Sends everyone home, or one (their place in the party, 0 on). Any thread.
void Dismiss(int index = -1);

// --- For the parts it lives beside ---------------------------------------------------------------------------

// A copy of a friendly person came out allied or hostile (the follower probe's answer, and its own). Kept
// in tsushimavr_followers.ini. Any thread.
void NoteSide(Source source, bool allied, const char* from);
// `person` is one of the followers here now, seen allied (RealHit's ally check, the list of enemies near:
// DebugTools.cpp). Their team component may still say the enemies' (bout 384's clones: "side 2"). Any thread.
bool Owns(uintptr_t person);
// The game's damage function (HitLog.cpp's hook, any thread): counts the followers' hits for the log and
// sends away one who struck the player.
void OnDamage(uintptr_t target, uintptr_t hit);

// The XR thread, each input frame (HeadTracking.cpp, after the fist gate): the hand commands.
struct XrHands {
    bool blocked = false;      // a menu or the like has the hands
    bool grip[2] = {};         // the player's own, as no stance keeps it
    float trigger[2] = {};
    bool inReach[2] = {};      // a grip there takes something the input thread knows of
    bool heldOff[2] = {};      // the gesture guard
    bool prompt = false;
};
struct XrOut {
    bool takes[2] = {};        // that hand's grip takes nothing else
    uint8_t hands = 0;         // the hands making a command now (GestureGuard.h Owner::Command)
    float pulse[2] = {};       // a buzz
    uint64_t pulseNs = 0;
};
XrOut XrUpdate(const XrHands& in);

// The pointing hand's line, into the scene of light lines (CameraProbe.cpp, once a stereo pair).
void AddToScene(uint64_t now, bolt::Scene* scene);

// The feature table's row (src/feature/Features.cpp): followers.txt, each image.
feature::Feature& TableRow();

}  // namespace tsv::followers
