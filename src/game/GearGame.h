#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "game/Gear.h"
#include "game/GearForge.h"
#include "render/GadgetMeshData.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// gear.txt (Gear.h, docs/LEGENDS-GEAR.md): the game's side of Legends gear in single player,
// architecture (a): the mod's own inventory, saved to tsushimavr_gear.json in the game folder.
// Nothing here writes the game's save or its inventory's augment list; the only game state it
// changes is Jin's kunai and smoke-bomb counts, through the game's own count adjust (the HUD
// follows), when a pouch is equipped, and the count setter's new value while a pouch is worn
// (Gear.h ClampCount).
//
//   drop     an enemy near Jin dies (the world's list of living foes, DebugTools.h AllFoesNear:
//            one who leaves it with no health while still in the world): his class
//            (HitsToKill.h) rolls a drop (Gear.h RollDrop); a pickup lies at his feet, drawn
//            with the mod's own gadget meshes, tinted by its rarity, and lit and marked by the
//            weapon finder; the force pull takes it as any weapon (WeaponObjects.h dynamic
//            entries). A katana rides on a GAME blade when there is one (GearLook.h): his own
//            sword, else a loose sword near; the game draws it, it is taken as an enemy weapon
//            (ForeignWeapon.h), and its highlight and marker take the rarity's colour. Without
//            one, the mod's marker (a kunai blade at 2.2x). The choice is logged per drop
//            ("gear: look of ...")
//   pickup   a grip pressed within 20 cm of one, or a force pull that claims it
//   equip    let go at its body slot: a kunai pouch at the kunai's place on the left forearm, a
//            smoke-bomb pouch at the smoke bomb's over the right shoulder (either at the gadget
//            place on the right chest), a katana at the katana's hilt or the left hip. The old
//            one drops at Jin's feet. A pouch for a gadget Jin has not unlocked is refused (a
//            bump; it drops)
//   stash    let go at the satchel on the right hip, or (equip-loot) within 40 cm of the chest
//            when not at its slot: into the inventory (24 pieces; docs/EQUIPMENT-LOOT.md), "New:
//            <item>" on the banner the first time; full: a bump, it drops. A grip
//            pressed there with an empty hand takes the last one out
//   effects  the katana's perk times the hits-to-kill floor (RealHit StrikeFloor); a pouch's clip
//            perk on Jin's count (equip fills it; the setter keeps it, ClampCount)
//   armour   a piece (docs/ARMOUR.md 4) is worn by letting go of it at the middle of the chest
//            (or the gadget place on the right chest), a helmet or a mask at the head. Its look
//            goes on DISPLAY ONLY (the game's SetDisplayedGearInSlot +0x590520; never the
//            cosmetic or tier setters, so the game's inventory and save are not written) and is
//            put back after the game's own refreshes. The first piece in a slot gives back Jin's
//            own (a pickup at his feet, to wear again). A look the game cannot show yet (a Legends
//            skin whose cosmetic id gear.txt does not have, a look not loaded) stays worn in the
//            mod's inventory and is logged "look pending probe"
// Every drop, pickup, equip, stash, refusal and save is logged ("gear: ...").
namespace tsv::gear {

// base: the game's image (for the probe's reads and the archetypes' flags).
void Install(uintptr_t base);

// The control thread: gear.txt (logs a change); the save is read once when on, and written
// here when the inventory changed.
void ReadSwitch(const std::wstring& dir);
bool On();

// The camera update's way to Jin's gadget counts (CameraProbe.cpp): read one (-1 not known),
// and set one through the game's own adjust (the HUD follows), else straight. Game thread.
struct CountAccess {
    int (*get)(int kind) = nullptr;
    bool (*set)(uintptr_t jin, int kind, int value) = nullptr;
};
void SetCountAccess(const CountAccess& access);

inline constexpr int kMostMeshes = 8;  // pickups drawn (the nearest), and the two in the hands
inline constexpr int kMostGround = 12;  // pickups kept in the world (the oldest go first)

struct Frame {
    uintptr_t jin = 0;           // CHero, 0 not known
    bool dead = false;           // Jin is dead (nothing is taken)
    float world[16] = {};        // Jin's root: rows forward, left, up, place (game cm)
    float grips[2][3] = {};      // each hand's grip in his model space
    bool valid[2] = {};
    bool gripHeld[2] = {};       // xr::GripHeld
    bool busy[2] = {};           // the hand holds the katana, the tanto, a gadget or the bow
    Places places;               // the body slots and the satchel, his model space
    // The player's view, his model space (GearDrop.h: a piece dropped from the VR menu appears in
    // front of it and falls). viewKnown false: Jin's forward is used.
    float eye[3] = {};
    float look[3] = {1.0f, 0.0f, 0.0f};    // the view's forward
    float lookUp[3] = {0.0f, 0.0f, 1.0f};  // the view's up
    bool viewKnown = false;
    bool groundRays = true;  // no_ground_rays.txt not there: the drop's ground is found by rays
};

// The camera update (the game's thread), each image: deaths, drops, the hands, the satchel and
// the probe. `out` gets the gear meshes to draw (world), at most `most`; returns how many.
int Update(const Frame& frame, gadgetmesh::Placed* out, int most);

// For the force pull (CameraProbe.cpp, the weapon system's dynamic entries): the pickups lying
// nearest `jin` (world), at most `most`. `from`/`to` its ends in the world, `place` its frame
// (rows x, y, z, place) for the highlight, `low`/`high` its extent along z.
struct Loose {
    uint32_t id = 0;
    float from[3] = {}, to[3] = {};
    float place[16] = {};
    float low = 0.0f, high = 0.0f;
    const char* name = "";  // the pull line's ("a kunai pouch")
    const char* lit = "";   // the highlight's
    float hue = 0.0f;       // the highlight's colour: its rarity (GearLook.h RarityHue)
};
int LooseNear(const float jin[3], Loose* out, int most);

// The highlight's colour for a loose game weapon a gear katana rides on (GearLook.h RarityHue),
// 0 when none does. Any thread.
float HueOfBlade(uintptr_t weapon);

// A press of hand `side` whose force pull claims pickup `id`: it flies to that hand.
void TakeByPull(int side, uint32_t id);

// RealHit's strike floor (any game thread): the worn katana's multiplier on an enemy of class
// `kind` (1: none, or gear off). Logs when it is not 1.
float FloorScale(hitskill::Kind kind);

// equip-loot (docs/EQUIPMENT-LOOT.md 1): a taken weapon of game type `type` coming into the hand
// (ForeignWeaponGame AskTake): its hit share x`*hit` and weight x`*mass` from the worn charms and
// the Back slot's kept weapon of that type. 1 and 1 with gear off. Any thread.
void TakenScale(int32_t type, float* hit, float* mass);

// The VR menu's body in the Legends Samurai's Ash armour (docs/ARMOUR.md 2; the menu character
// is a Legends Samurai, the owner 2026-12-09), display only on `actor` (the menu's own body):
// ChestSamurai with the Ash's cosmetic (gear.txt cosmetic:WarriorDamage01=<id>, found by
// armour_probe). The game's thread; cheap to call every frame (nothing is called when the look
// is already there, and a refresh is put back). False, logged once ("STUB, not shown: ..."), while
// the setter or the Ash's id is not known. Hide: the menu stops asking; the game's next refresh
// draws its own look.
bool ShowMenuSamurai(uintptr_t actor);
void HideMenuSamurai(uintptr_t actor);

// The inventory's count setter (the game's thread, inside the setter): what Jin's count of craft
// item `kind` becomes when the game wants `wanted` over `was`. Lock-free.
int ClampCount(int kind, int was, int wanted);

// --- The VR menu's Equipment page (InGameMenuEquipment.h, inventory.txt) -------------------

// A copy of the mod's inventory as it is now. False (and `out` untouched): gear.txt is off or its
// save is not read yet. Any thread.
bool MenuInventory(Inventory* out);

// The page's actions on piece `id` (by id: a page drawn a moment ago never acts on the wrong
// one), queued from any thread and run in Update on the game's thread through the same code as
// the hands: Wear (from the satchel; what it replaces goes into the satchel), Stash (worn, into
// the satchel), Drop (worn or in the satchel: it appears in front of the player's view at chest
// to waist height and falls to the ground, GearDrop.h). False: gear.txt off, or the queue is
// full. Each result is logged ("gear: ... from the VR menu"), ticked on the right hand, and kept
// for the page (LastMenuResult).
// equip-loot: Seen clears piece `id`'s "new" marker (it was opened on the page).
// Equipment v2 (perks.txt; GearForge.h): the smith's work, from the item's page: Upgrade (Ki +5),
// Reroll (perk `perk` a new stat and value), Revalue (perk `perk`'s value only), Salvage (into
// materials; the page asked twice). Paid through the forge bank (below); each result logged
// ("forge: ..."), kept for the page and shown on the banner.
enum class MenuAction : uint8_t { Wear, Stash, Drop, Seen, Upgrade, Reroll, Revalue, Salvage };
const char* MenuActionName(MenuAction a);
bool RequestFromMenu(MenuAction what, uint32_t id, int perk = 0);
std::string LastMenuResult();
// equip-loot: for the page, the game weapon types on you now (held or slung) and the back slot's
// weapon by name ("" none), as of the last image. Any thread.
void MenuOnYou(std::vector<int32_t>* present, std::string* onBack);

// --- Equipment v2: perks.txt, the forge's purse and its cap ---------------------------------
// perks.txt (on with no file; "off"): drops roll their secondary perks by rarity (1/1/2/2/3), and
// the smith's work (upgrade, reroll, salvage) is offered on the item pages. Off: one perk a drop,
// as before, and no smith's work; the perks already on your pieces stay and act. Any thread.
bool PerksOn();

// What the smith's work pays with and salvage gives to. Until the game's own counts can be paid
// from (the craft bank: docs/MACRO-LOOP.md 5.3, WP0-A then WP4), the mod's own LEDGER: its stock of
// the materials, kept in the gear save (Gear.h Inventory::stock). A later part sets its own bank
// here (SetForgeBank); a bank whose `read` is nullptr puts the ledger back. The calls come on the
// game's thread with the gear's lock held: a bank must not call back into the gear.
struct ForgeBank {
    const char* name = "the ledger";
    bool (*read)(forge::Purse* out) = nullptr;     // what it holds now; false: not known
    bool (*pay)(const forge::Cost& cost) = nullptr;   // all or nothing; false: nothing taken
    bool (*give)(const forge::Cost& cost) = nullptr;  // false: not given
    // The game's own save keeps what it holds (the craft bank), so a load takes a payment back. False:
    // the ledger, which stays as it is over a load that read a save with no gear file (EconomyPlay.h
    // PaidMemory keeps the villages from paying that stock twice).
    bool inGameSave = false;
};
void SetForgeBank(const ForgeBank& bank);

// For the pages: what the forge's purse holds now and its bank's name ("the ledger"); false while
// the gear is off or not read. Any thread.
bool MenuPurse(forge::Purse* out, std::string* bank);

// Materials given from outside the smith (EconomyGame.cpp: a village's stock, a held raid, a camp's
// cache), into the same purse the smith spends from: the bank above, so a later bank takes both over
// in one place. The game's thread, never with the book's or another part's lock held. `ok` false:
// nothing given (gear.txt off, its save not read yet, or the bank refused).
struct Given {
    bool ok = false;
    forge::Purse before, after;
    std::string bank;         // its name
    bool inGameSave = false;  // ForgeBank::inGameSave
};
Given GiveMaterials(const forge::Cost& items);
// A trade (the trader's shelf and swaps, DialogueGame.cpp): `get` into the same purse and `pay` out of it, both
// or neither: the goods first, so a bank that cannot take them has taken nothing (GearForge.h TradeThrough).
// The same thread and locks as GiveMaterials. `ok` false: nothing changed hands, and `why` says it in a few
// plain words.
Given TradeMaterials(const forge::Cost& pay, const forge::Cost& get, std::string* why);
// The worn gear's Plunder (Gear.h Totals::plunder: 0.25 for +25%); 0 with the gear off. Any thread.
float WornPlunder();
// How many times a save's own gear file replaced the inventory (the ledger with it). Any thread.
uint32_t LedgerLoads();

// The chapter's gear cap the upgrade stops at (docs/MACRO-LOOP.md 1.1; KiLevel's chapters, WP7).
// Until a part sets its source, 120 (the gear's most; the +30-over-the-drop limit still holds).
void SetGearCapSource(int (*cap)());
int GearCap();

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P2,
// P3): gear.txt's read, and its install.
feature::Feature& TableRow();

}  // namespace tsv::gear
