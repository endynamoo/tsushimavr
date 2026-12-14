#pragma once

#include <cstdint>
#include <string>

#include "game/Equipment.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// equipment.txt (Equipment.h, docs/EQUIPMENT-PERSISTENCE.md): the game's side of equipment
// persistence. NxSave's slot write (+0x473F90, vtable slot 9) and read (+0x4731E0, slot 10) are
// hooked: each save of a slot writes a record of what Jin had and where, keyed by the save's
// bytes, beside the save (<the player's save folder>\TsushimaVR Equipment\); each read of a slot
// finds that record and plans what Jin has on him, applied 3 s into play. The kit goes through
// JinArms (CameraProbe.cpp ApplyKit), the tanto in the world is put back where it lay when Jin
// comes near (DriveTanto). Every save, read, plan, apply and restore is logged ("equipment: ").
namespace tsv::equipment {

// base: the game's image; dir: the game folder (ending in '\'). Checks the bytes and hooks.
void Install(uintptr_t base, const std::wstring& dir);

// The control thread: equipment.txt (logs a change), and live.equip on its timer.
void ReadSwitch(const std::wstring& dir);
Mode CurrentMode();

// The pose's thread, every image: what the game shows of Jin's things now.
struct Frame {
    uintptr_t jin = 0;  // CHero, 0 not known (not in play)
    bool dead = false;
    uint64_t now = 0;   // GetTickCount64
    uint32_t loads = 0; // the load signals so far (a load, a death's reload, fast travel: the give-backs)
    Snapshot seen;
};
void Update(const Frame& f);

// What Jin has on him by the record (the arms kit's part; no_katana.txt applies on top). Both
// until a load's record says not. Any thread.
Owned OwnedNow();
// True once after OwnedNow changed (the pose's thread applies the kit at once).
bool TakeOwnedChanged();

// A thing of Jin's in the world to put back where it lay (the tanto: DriveTanto). True once per
// request, with its place; then NoteRestored says how it went.
struct PutBack {
    float m[16] = {};
    bool stuck = false;
    float depth = 0.0f;
    int surface = -1;
    bool flying = false;  // saved in the air: it falls from there
};
bool TakePutBack(const char* kind, PutBack* out);
void NoteRestored(const char* kind, bool ok, const char* why);

// The game's slot reads and writes as NxSave's hooks saw them (whatever equipment.txt says),
// for the territory book (TerritoryGame.cpp: one book file beside each slot). Any thread.
struct SlotFeed {
    bool hooked = false;      // both hooks are in
    uint32_t reads = 0, writes = 0;  // successful slot reads and writes so far
    std::string lastRead, lastWritten;  // their slot names (auto.sav, manual_0001.sav ...)
};
SlotFeed SlotFeedNow();

// equip-loot (docs/EQUIPMENT-LOOT.md 6): another part's file kept beside each save's record, as
// <key><ext> in the records' folder (the gear inventory: GearGame, ".gear.json"), removed with
// it. `save` gives its text when the game writes a slot ("": none written); `load` takes it when
// the game reads one (`text` nullptr: none for that save; `apply` false: equipment.txt probe, log
// only; `key` the save's key). Both run in the save hooks (the game's save thread) with
// equipment's own lock held: they must never call back into equipment. Nothing with
// equipment.txt off. At most 4; false when full.
struct Attachment {
    const wchar_t* ext = L"";
    const char* name = "";
    std::string (*save)() = nullptr;
    void (*load)(const std::string* text, bool apply, const std::string& key) = nullptr;
};
bool Attach(const Attachment& a);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P3): its install.
feature::Feature& TableRow();

}  // namespace tsv::equipment
