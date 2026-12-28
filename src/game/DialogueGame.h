#pragma once

#include <cstdint>
#include <string>

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// Talking to the people of a freed village, the game side (dialogue.txt; the rules Dialogue.h, how the game
// uses them DialoguePlay.h, the page InGameMenuTalk.h; docs/DIALOGUE.md). It finds who stands where the player
// is and looks, shows the prompt, opens the in-game menu's Talk page, tells it what is true, and carries out
// what is picked against the running economy, the villages' people, the smith's purse and the tales.
//
// When it is paid. The War page's Collect waits until the menu closes, because that page stops the game's time
// altogether, and with it the game's thread, whose work a payment is. A talk goes on from what was just paid
// (sell, then buy; feed, then hire), so it cannot wait. The Talk page therefore holds the game at a near stop
// (KeepPlayView, `stop`), as the samurai creator's page does: the game's camera keeps posing, the game's thread
// comes by about 40 times a second (bout 410, 12:08:25.018: 40.0 pairs/s with that page up; bout 400,
// 17:16:04.909: none under a full stop), and a request is carried out at its next image, looked at again there.
//
// Threads: the game's thread owns the talk's facts and every payment; the menu's (XR) thread draws the page and
// presses its answers; the control thread reads the switch, keeps the memory's files and marks tales (which
// writes a file). Nothing here writes the game's memory or its save.
namespace tsv::dialogue {

// The control thread, twice a second: dialogue.txt, what it joins (once), the tales, the log's lines.
void ReadSwitch(const std::wstring& dir);

// Every image of the main view, the game's thread, after the economy.
void NoteImage(bool gameplay, bool menu);

// --- The hands' side (HeadTracking.cpp PlayAutoInteract, the XR thread, each frame) ---

// Somebody is in reach, a talk is on, or a squeeze is still ours: XrTick wants to be called. Lock-free.
bool Wanted();
struct XrIn {
    float trigger = 0.0f;      // the player's own right trigger
    bool blocked = false;      // a menu, no play
    bool theirs = false;       // loot, a door, a way through, an activity or the horse is what it is for now
    bool blade = false;        // a blade in the hand
    bool busy = false;         // the bow, a gadget, a fist, riding
    bool fight = false;
    bool stripTaken = false;   // LOW HEALTH or DOWNED holds the banners' strip
    uint64_t gameText = 0;     // the text id of the game's own prompt here (logged: the talk and vendor rows of
                               // Walkup.h have none yet)
};
struct XrOut {
    bool took = false;   // the trigger is ours: kept from the game and from the other interactions
    bool tick = false;   // someone came into reach: a light tick in the right hand
};
XrOut XrTick(const XrIn& in);

// --- Hiring (docs/MACRO-LOOP.md 7: the followers) ---
//
// The followers' part sets this once it can bring a fighter. Until then the recruiter's Hire stays greyed with
// "nobody to send yet". `hire`: called on the game's thread, at a near stop, with no lock of this part held,
// AFTER the Food was taken and the fighter counted at the village (economy::HireFrom): bring `count` (1) from
// `village`. True: they are coming (one that never arrives is the followers' to give back: FighterGone and
// GiveFood). False: nobody comes; `why` in a few plain words; the Food is given back here.
struct Hiring {
    bool (*available)() = nullptr;
    int (*party)() = nullptr;   // how many follow the player now
    int (*most)() = nullptr;    // how many may
    bool (*hire)(uint64_t village, int count, int foodPrice, std::string* why) = nullptr;
};
void SetHiring(const Hiring& hiring);

// The feature table's row (src/feature/Features.cpp).
feature::Feature& TableRow();

}  // namespace tsv::dialogue
