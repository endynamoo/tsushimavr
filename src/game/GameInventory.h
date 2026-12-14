#pragma once

// The VR inventory's view of the game's own inventory (docs/VR-INVENTORY-RESEARCH.md sections 1
// and 5; the owner, 2026-12-14: "override the single player inventory system for our VR menu
// inventory system"). Read only: the mod never writes the game's inventory or its save from here.
//
// inventory.txt (shipped `on`):
//   on     the Equipment page (InGameMenuEquipment.h) shows the game's counts and slots, the mod's
//          gear can be worn, stashed and dropped from it, and the game's Gear tab (screen 32,
//          ItemsPage) is sent to it: one B, then our page
//   game   the same, but the game's Gear tab is left alone
//   probe  the snapshot and the Gear tab's redirect are logged only; the page is read only
//   off    nothing read; the page shows the mod's gear read only
//
// [static, build v1053.9.1110.1020] The inventory is one static object (+0x1CF52B0). Its gear
// bank (story +0xE70, Legends +0x3160, picked by the save-slot test +0x59A960) holds the gear
// kind worn in each of the 25 slots (+0x00 + slot*4, -1 empty), an acquired byte per gear kind
// (+0x64 + kind) and a tier per kind (+0x1190 + kind*4). The slot setter +0x52D770 and the tier
// setter +0x52CE50 share one shape: the test, the two banks, then `lea r14, [r14*4 + field]`.
// FollowSetter reads all of that out of their code, so a moved build still reads the right bytes;
// the Equip's write site (+0x8DDD91) gives the inventory's own address. The craft counts come
// through GadgetCounts.h's path (the game's count getter); Jin's most of each kind is the hero
// +0x40D8 + kind*4.
//
// Pure: no game or Windows code (tests/game_inventory_selftest.cpp). The game side is
// GameInventoryGame.cpp.

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <sstream>
#include <string>

#include "game/GadgetCounts.h"

namespace tsv::gameinv {

inline constexpr int kCraftKinds = 48;  // CIK 0..47: ammo, gadgets, materials, currencies
inline constexpr int kGearSlots = 25;   // GEARSLOTK
inline constexpr int kGearKinds = 336;  // GEARK

// --- The switch: inventory.txt -------------------------------------------------------------

inline constexpr const wchar_t* kSwitchFile = L"inventory.txt";

enum class Mode : uint8_t { On, Game, Probe, Off };

inline const char* ModeName(Mode m) {
    switch (m) {
        case Mode::On: return "on";
        case Mode::Game: return "game";
        case Mode::Probe: return "probe";
        case Mode::Off: return "off";
    }
    return "?";
}

// inventory.txt's text: one of the four words (the last wins), '#' a comment. No file or no word:
// `on`. `*unknown`: a word not understood.
inline Mode ParseMode(const std::string& text, bool* unknown = nullptr) {
    Mode m = Mode::On;
    if (unknown) *unknown = false;
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        std::istringstream in(line);
        std::string w;
        while (in >> w) {
            for (char& c : w) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
            if (w == "on") m = Mode::On;
            else if (w == "game") m = Mode::Game;
            else if (w == "probe") m = Mode::Probe;
            else if (w == "off") m = Mode::Off;
            else if (unknown) *unknown = true;
        }
    }
    return m;
}

inline bool Reads(Mode m) { return m != Mode::Off; }                     // the snapshot is read
inline bool Acts(Mode m) { return m == Mode::On || m == Mode::Game; }    // the page's actions
inline bool SendsGearTab(Mode m) { return m == Mode::On; }               // the Gear tab to ours

// --- Names (ours, for the page; the exe's own names are in the comments) --------------------

// CIK, the exe's names at .data +0x17C0540.
inline const char* CraftName(int kind) {
    static const char* const kNames[kCraftKinds] = {
        "Arrows",              // ArrowNormal
        "Fire arrows",         // ArrowFire
        "Heavy arrows",        // ArrowHeavy
        "Piercing arrows",     // ArrowPiercing
        "Explosive arrows",    // ArrowExplosive
        "Spirit arrows",       // ArrowSpirit
        "Darts",               // DartNormal
        "Hallucination darts", // DartHallucination
        "Weakening darts",     // DartWeakening
        "Poison darts",        // DartInstantPoison
        "Flash bombs",         // AmmoFlashBomb
        "Noisemakers",         // AmmoNoisemaker
        "Wind chimes",         // AmmoBell
        "Fire bombs",          // AmmoFireBomb
        "Concussion bombs",    // AmmoConcussionBomb
        "Kunai",               // AmmoThrowingDagger
        "Smoke bombs",         // AmmoSmokeBomb
        "Sticky bombs",        // AmmoStickyBomb
        "Fire blades",         // AmmoFireBlade
        "Bamboo",              // IngredCoreBamboo
        "Gunpowder",           // IngredCoreGunpowder
        "Oil",                 // IngredCoreOil
        "Ore",                 // IngredCoreOre
        "Toxin",               // IngredCoreToxin
        "Bear hide",           // IngredUpgradeBearHide
        "Boar hide",           // IngredUpgradeBoarHide
        "Bone",                // IngredUpgradeBone
        "Cloth",               // IngredUpgradeCloth
        "Deer hide",           // IngredUpgradeDeerHide
        "Feathers",            // IngredUpgradeFeather
        "Gold",                // IngredUpgradeGold
        "Steel",               // IngredUpgradeSteel
        "Green herb",          // IngredUpgradeGreenHerb
        "Sinew",               // IngredUpgradeSinew
        "Silver",              // IngredUpgradeSilver
        "Talons",              // IngredUpgradeTalon
        "Venom pouches",       // IngredUpgradeVenomPouch
        "Linen",               // IngredCoreLinen
        "Leather",             // IngredUpgradeLeather
        "Silk",                // IngredUpgradeSilk
        "Yew wood",            // IngredUpgradeYew
        "Wax tree wood",       // IngredUpgradeWaxTree
        "Supplies",            // Supplies (the money)
        "Hide",                // Hide
        "Flowers",             // Flowers (the dye money)
        "Test item",           // TestItem
        "Survival currency",   // SurvivalCurrency
        "New game+ flowers",   // NGPFlowers
    };
    return kind >= 0 && kind < kCraftKinds ? kNames[kind] : "?";
}

enum class CraftGroup : uint8_t { Ammo, Material, Money, Other };

inline CraftGroup GroupOf(int kind) {
    if (kind >= 0 && kind <= 18) return CraftGroup::Ammo;
    if ((kind >= 19 && kind <= 41) || kind == 43) return CraftGroup::Material;
    if (kind == 42 || kind == 44 || kind == 47) return CraftGroup::Money;
    return CraftGroup::Other;
}

inline constexpr int kSupplies = 42, kFlowers = 44;

// GEARSLOTK (docs/ARMOUR.md): the slot walker +0x8E20F0 loops over exactly these 25.
inline const char* SlotName(int slot) {
    static const char* const kNames[kGearSlots] = {
        "Helmet", "Half mask", "Mask", "Armour", "Charm 1", "Charm 2", "Charm 3", "Charm 4", "Charm 5",
        "Charm 6", "Tanto", "Katana", "Bow", "Grapple", "Ultimate", "Quiver", "Tool bag", "Scabbard",
        "Tanto scabbard", "Quick-fire", "Banner", "Saddle", "Saddlebag", "Role ability", "Mission ability"};
    return slot >= 0 && slot < kGearSlots ? kNames[slot] : "?";
}

inline constexpr int kSlotTanto = 10, kSlotKatana = 11, kSlotBow = 12;

// Our words for the game's weapons, tools and horse gear (GEARK 292..335); nullptr for the worn
// pieces and charms (the page shows the exe's name for those).
inline const char* GearKindText(int kind) {
    if (kind >= 292 && kind <= 293) return "your wooden sword";
    if (kind >= 294 && kind <= 300) return "your own katana";
    if (kind >= 301 && kind <= 305) return "your scabbard";
    if (kind == 306) return "your own tanto";
    if (kind == 307 || kind == 308) return "your half bow";
    if (kind >= 309 && kind <= 311) return "your longbow";
    if (kind == 312) return "the spirit bow";
    if (kind == 313) return "your grapple";
    if (kind == 314 || kind == 315) return "your blowgun";
    if (kind == 316 || kind == 317) return "your throwing kit";
    if (kind >= 318 && kind <= 321) return "a role ability";
    if (kind >= 322 && kind <= 327) return "an ultimate";
    if (kind == 328) return "your quiver";
    if (kind == 329) return "your tool bag";
    if (kind == 330) return "your quick-fire pouch";
    if (kind == 331) return "a Legends investment";
    if (kind == 332) return "your banner";
    if (kind == 333) return "your saddle";
    if (kind == 334) return "your horse's armour";
    if (kind == 335) return "your saddlebag";
    return nullptr;
}

// --- Where the gear bank is (followed from the setters' code) -------------------------------

// The slot setter +0x52D770(inventory, slot, kind) and the tier setter +0x52CE50(inventory,
// kind, tier): the same 99 bytes but the field's displacement (+91). The lea at +32 is the save-
// slot test's argument, the call at +42 the test (+0x59A960), the lea at +51 the bank when it
// says yes (Legends, +0x3160), the lea at +70 the bank when it says no (story, +0xE70).
inline constexpr uint32_t kSlotSetter = 0x52D770;
inline constexpr uint32_t kTierSetter = 0x52CE50;
inline constexpr char kSetterPattern[] =
    "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 48 89 7C 24 20 41 56 48 83 EC 20 48 8B D9 4C 63 "
    "F2 48 8D 0D ?? ?? ?? ?? 41 8B E8 E8 ?? ?? ?? ?? 84 C0 74 13 48 8D 8B ?? ?? ?? ?? 48 8B F1 48 8D "
    "BB ?? ?? ?? ?? EB 11 48 8D 8B ?? ?? ?? ?? 48 8B F9 48 8D B3 ?? ?? ?? ?? 4E 8D 34 B5 ?? ?? ?? ?? "
    "41 39 2C 0E";
inline constexpr size_t kSetterSize = 99;
inline constexpr size_t kSetterTest = 42;     // call the save-slot test (5 bytes)
inline constexpr size_t kSetterBankYes = 51;  // lea rcx, [rbx+disp32] (7 bytes)
inline constexpr size_t kSetterBankNo = 70;
inline constexpr size_t kSetterField = 87;    // lea r14, [r14*4+disp32] (8 bytes)

// The Equip's write (+0x8DDD91 in Equip +0x8DDD00): mov edx, [r15]; lea rcx, [rip+inventory];
// mov r8d, r12d; call the slot setter. Its lea gives the inventory's address.
inline constexpr uint32_t kEquipWrite = 0x8DDD91;
inline constexpr char kEquipWritePattern[] = "41 8B 17 48 8D 0D ?? ?? ?? ?? 45 8B C4 E8 ?? ?? ?? ??";
inline constexpr size_t kEquipWriteSize = 18;
inline constexpr size_t kEquipWriteLea = 3;    // 7 bytes
inline constexpr size_t kEquipWriteCall = 13;  // 5 bytes

// The acquired byte's place in a bank: SetGearAcquired's compare (+0x52D636, `cmp r15b, byte
// [r12+rax+0x64]`) when its bytes are there, else this.
inline constexpr int32_t kAcquiredField = 0x64;
inline constexpr uint32_t kAcquiredCompare = 0x52D636;
inline constexpr char kAcquiredComparePattern[] = "45 3A 7C 04 ??";

inline constexpr int32_t kHeroMost = 0x40D8;   // Jin's most of each craft kind (0: not his yet)
inline constexpr int32_t kBankBytes = 0x16D0;  // a gear bank read whole: slots .. tiers

struct Setter {
    bool found = false;
    uint32_t rva = 0;
    uint32_t test = 0;      // the save-slot test it calls
    int32_t bankYes = 0;    // the bank when the test says yes (Legends)
    int32_t bankNo = 0;     // else (story)
    int32_t field = 0;      // the field's place in the bank (slot 0, tier 0x1190)
};

// Follows a bank setter at `rva`. `fetch(rva, size)`: the image's bytes, or nullptr.
template <typename Fetch>
bool FollowSetter(uint32_t rva, Fetch&& fetch, Setter& out) {
    out = Setter{};
    const uint8_t* b = fetch(rva, kSetterSize);
    if (!gadgetcounts::Matches(b, kSetterPattern, kSetterSize)) return false;
    Setter s;
    s.rva = rva;
    s.test = gadgetcounts::Target(rva + kSetterTest, b + kSetterTest, 1, 5);
    s.bankYes = gadgetcounts::Int32At(b + kSetterBankYes + 3);
    s.bankNo = gadgetcounts::Int32At(b + kSetterBankNo + 3);
    s.field = gadgetcounts::Int32At(b + kSetterField + 4);
    // The second lea pair is the same two banks the other way round.
    if (gadgetcounts::Int32At(b + 61 + 3) != s.bankNo || gadgetcounts::Int32At(b + 80 + 3) != s.bankYes) return false;
    if (!gadgetcounts::SaneBank(s.bankYes) || !gadgetcounts::SaneBank(s.bankNo) || s.bankYes == s.bankNo ||
        s.field < 0 || s.field + kGearKinds * 4 > kBankBytes + 0x40) {
        return false;
    }
    s.found = true;
    out = s;
    return true;
}

// Everything the snapshot reads, as offsets from the image's base.
struct Layout {
    bool found = false;
    uint32_t inventory = 0;     // the inventory object
    uint32_t slotByte = 0;      // the save-slot byte the test reads
    uint8_t yesValue = 0;       // its value for the "yes" bank (Legends)
    int32_t bankYes = 0, bankNo = 0;
    int32_t slotField = 0;      // the worn kind per slot
    int32_t tierField = -1;     // the tier per kind (-1: not found; tiers not shown)
    int32_t acquiredField = kAcquiredField;
    uint32_t slotSetter = 0;    // for the slot-table hook (ItemGrantsGame.cpp)
    std::string why;            // not found: which step
};

// The slot setter at `slotRva`, the tier setter at `tierRva` (0: none), the Equip's write at
// `equipRva`, SetGearAcquired's compare at `acquiredRva` (0: the constant).
template <typename Fetch>
bool FollowLayout(uint32_t slotRva, uint32_t tierRva, uint32_t equipRva, uint32_t acquiredRva, Fetch&& fetch,
                  Layout& out) {
    out = Layout{};
    Setter slots;
    if (!FollowSetter(slotRva, fetch, slots) || slots.field != 0) {
        out.why = "the slot setter's code";
        return false;
    }
    const uint8_t* test = fetch(slots.test, gadgetcounts::kSlotTestSize);
    if (!gadgetcounts::Matches(test, gadgetcounts::kSlotTestPattern, gadgetcounts::kSlotTestSize)) {
        out.why = "the save-slot test's code";
        return false;
    }
    const uint8_t* write = fetch(equipRva, kEquipWriteSize);
    if (!gadgetcounts::Matches(write, kEquipWritePattern, kEquipWriteSize) ||
        gadgetcounts::Target(equipRva + kEquipWriteCall, write + kEquipWriteCall, 1, 5) != slotRva) {
        out.why = "the Equip's write";
        return false;
    }
    Layout l;
    l.slotSetter = slotRva;
    l.inventory = gadgetcounts::Target(equipRva + kEquipWriteLea, write + kEquipWriteLea, 3, 7);
    l.slotByte = gadgetcounts::Target(slots.test, test, 2, 7);
    l.yesValue = test[6];
    l.bankYes = slots.bankYes;
    l.bankNo = slots.bankNo;
    l.slotField = slots.field;
    Setter tiers;
    if (tierRva && FollowSetter(tierRva, fetch, tiers) && tiers.test == slots.test && tiers.bankYes == slots.bankYes &&
        tiers.bankNo == slots.bankNo && tiers.field > 0) {
        l.tierField = tiers.field;
    }
    if (acquiredRva) {
        const uint8_t* cmp = fetch(acquiredRva, 5);
        if (gadgetcounts::Matches(cmp, kAcquiredComparePattern, 5)) l.acquiredField = cmp[4];
    }
    if (!l.inventory || !l.slotByte) {
        out.why = "addresses of nothing";
        return false;
    }
    l.found = true;
    out = l;
    return true;
}

// The bank for the save-slot byte's value.
inline int32_t BankFor(const Layout& l, uint8_t slotByte) { return slotByte == l.yesValue ? l.bankYes : l.bankNo; }

// --- The snapshot ------------------------------------------------------------------------------

struct Snapshot {
    bool read = false;          // the gear bank was read
    bool countsRead = false;    // the counts were read
    bool legends = false;       // the Legends bank (the save-slot byte said so)
    int count[kCraftKinds];     // -1: not read
    int most[kCraftKinds];      // Jin's most (0 not his yet; -1 not read)
    int slot[kGearSlots];       // the gear kind worn (-1 empty)
    int tier[kGearSlots];       // the tier of what is worn (-1 not read)
    uint8_t acquired[kGearKinds];
    char name[kGearSlots][32];  // the exe's name of what is worn ("" not read)

    Snapshot() {
        for (int& c : count) c = -1;
        for (int& m : most) m = -1;
        for (int& s : slot) s = -1;
        for (int& t : tier) t = -1;
        std::memset(acquired, 0, sizeof(acquired));
        std::memset(name, 0, sizeof(name));
    }
    bool operator==(const Snapshot& o) const {
        return read == o.read && countsRead == o.countsRead && legends == o.legends &&
               std::memcmp(count, o.count, sizeof(count)) == 0 && std::memcmp(most, o.most, sizeof(most)) == 0 &&
               std::memcmp(slot, o.slot, sizeof(slot)) == 0 && std::memcmp(tier, o.tier, sizeof(tier)) == 0 &&
               std::memcmp(acquired, o.acquired, sizeof(acquired)) == 0;
    }
    bool operator!=(const Snapshot& o) const { return !(*this == o); }
};

// A count read from the game as the page shows it: -1 for a failed read or a number no inventory
// holds.
inline int SaneCount(bool read, int32_t v) { return read && v >= 0 && v <= 1000000 ? v : -1; }
// A worn kind: -1 for empty or nonsense.
inline int SaneKind(int32_t v) { return v >= 0 && v < kGearKinds ? v : -1; }

// Fills the gear part of `s` from a bank's bytes (kBankBytes of them, from the bank's start).
inline void FromBank(const uint8_t* bank, const Layout& l, Snapshot* s) {
    for (int i = 0; i < kGearSlots; ++i) {
        s->slot[i] = SaneKind(gadgetcounts::Int32At(bank + l.slotField + i * 4));
        s->tier[i] = -1;
        if (s->slot[i] >= 0 && l.tierField > 0 && l.tierField + kGearKinds * 4 <= kBankBytes) {
            const int32_t t = gadgetcounts::Int32At(bank + l.tierField + s->slot[i] * 4);
            s->tier[i] = t >= 0 && t <= 16 ? t : -1;
        }
    }
    if (l.acquiredField >= 0 && l.acquiredField + kGearKinds <= kBankBytes) {
        for (int k = 0; k < kGearKinds; ++k) s->acquired[k] = bank[l.acquiredField + k] ? 1 : 0;
    }
    s->read = true;
}

inline int KindsCounted(const Snapshot& s) {
    int n = 0;
    for (int c : s.count) n += c > 0 ? 1 : 0;
    return n;
}

inline int SlotsFilled(const Snapshot& s) {
    int n = 0;
    for (int k : s.slot) n += k >= 0 ? 1 : 0;
    return n;
}

inline int Acquired(const Snapshot& s, int from, int to) {
    int n = 0;
    for (int k = from; k <= to && k < kGearKinds; ++k) n += s.acquired[k] ? 1 : 0;
    return n;
}

// What a worn slot holds, for the page: "your own katana", else the exe's name, else "gear kind N".
inline std::string WornText(const Snapshot& s, int slot) {
    if (slot < 0 || slot >= kGearSlots || s.slot[slot] < 0) return "nothing";
    const int kind = s.slot[slot];
    std::string text;
    if (const char* ours = GearKindText(kind)) {
        text = ours;
    } else if (s.name[slot][0]) {
        text = s.name[slot];
    } else {
        text = "gear kind " + std::to_string(kind);
    }
    if (s.tier[slot] > 0) text += " (tier " + std::to_string(s.tier[slot]) + ")";
    return text;
}

// "Arrows 25 of 30" / "Supplies 140".
inline std::string CountText(const Snapshot& s, int kind) {
    std::string text = CraftName(kind);
    text += " ";
    text += s.count[kind] >= 0 ? std::to_string(s.count[kind]) : std::string("?");
    if (GroupOf(kind) == CraftGroup::Ammo && s.most[kind] > 0) text += " of " + std::to_string(s.most[kind]);
    return text;
}

// The log's line for a first snapshot.
inline std::string Summary(const Snapshot& s) {
    std::string out = std::to_string(KindsCounted(s)) + " kinds counted";
    out += s.countsRead ? "" : " (the counts NOT read)";
    out += s.legends ? ", the Legends bank" : ", the story bank";
    out += "; supplies " + std::to_string(s.count[kSupplies]) + ", flowers " + std::to_string(s.count[kFlowers]);
    out += "; slots " + std::to_string(SlotsFilled(s)) + " of 25 filled:";
    for (int i = 0; i < kGearSlots; ++i) {
        if (s.slot[i] < 0) continue;
        out += " " + std::string(SlotName(i)) + "=" + std::to_string(s.slot[i]);
        if (s.name[i][0]) out += std::string("(") + s.name[i] + ")";
    }
    out += "; acquired: " + std::to_string(Acquired(s, 292, 312)) + " weapons, " + std::to_string(Acquired(s, 313, 317)) +
           " tools, " + std::to_string(Acquired(s, 0, 291)) + " pieces and charms";
    return out;
}

// What changed between two snapshots, for the log ("" nothing). At most `most` items.
inline std::string Changes(const Snapshot& was, const Snapshot& now, int most = 12) {
    std::string out;
    int n = 0;
    const auto add = [&](const std::string& item) {
        if (n++ < most) out += (out.empty() ? "" : "; ") + item;
    };
    if (was.legends != now.legends) add(now.legends ? "the Legends bank" : "the story bank");
    for (int k = 0; k < kCraftKinds; ++k) {
        if (was.count[k] != now.count[k]) {
            add(std::string(CraftName(k)) + " " + std::to_string(was.count[k]) + " -> " + std::to_string(now.count[k]));
        }
        if (was.most[k] != now.most[k] && now.most[k] >= 0 && was.most[k] >= 0) {
            add(std::string(CraftName(k)) + " most " + std::to_string(was.most[k]) + " -> " + std::to_string(now.most[k]));
        }
    }
    for (int i = 0; i < kGearSlots; ++i) {
        if (was.slot[i] != now.slot[i]) {
            add(std::string(SlotName(i)) + " " + std::to_string(was.slot[i]) + " -> " + std::to_string(now.slot[i]));
        } else if (was.tier[i] != now.tier[i]) {
            add(std::string(SlotName(i)) + " tier " + std::to_string(was.tier[i]) + " -> " + std::to_string(now.tier[i]));
        }
    }
    int gained = 0, lost = 0;
    for (int k = 0; k < kGearKinds; ++k) {
        gained += now.acquired[k] && !was.acquired[k] ? 1 : 0;
        lost += !now.acquired[k] && was.acquired[k] ? 1 : 0;
    }
    if (gained || lost) add("acquired +" + std::to_string(gained) + " -" + std::to_string(lost));
    if (n > most) out += "; and " + std::to_string(n - most) + " more";
    return out;
}

// --- The game's Gear tab sent to ours ------------------------------------------------------
// When screen 32 (ItemsPage, the Gear tab) becomes the game's focus: B once (the game's own back:
// from a tab's top level it closes the game menu, bouts 189/197), and our Equipment page asked
// for. A Gear sub-list takes B back one level only, so B again while 32 is still the focus,
// kTabPressMs apart, kTabPresses in all; then it gives up (logged once) until 32 loses the focus.

inline constexpr int kItemsPage = 32;
inline constexpr int kTabPresses = 3;
inline constexpr uint64_t kTabPressMs = 300;

struct TabOut {
    bool pressB = false;    // press the game's B now
    bool openPage = false;  // ask for our Equipment page (once per visit)
    bool gaveUp = false;    // the presses are spent and 32 is still the focus
    bool entered = false;   // 32 just became the focus (for the log, in probe too)
    int press = 0;          // which press this is (1..kTabPresses)
};

class GearTab {
public:
    // `focus`: the game's focused menu screen (-1 none). `act`: inventory.txt on (else nothing is
    // pressed or asked, but `entered` still says it came).
    TabOut Update(int focus, uint64_t now, bool act) {
        TabOut out;
        if (focus != kItemsPage) {
            in_ = false;
            return out;
        }
        if (!in_) {
            in_ = true;
            out.entered = true;
            presses_ = 0;
            gaveUp_ = false;
            if (!act) return out;
            presses_ = 1;
            last_ = now;
            out.pressB = true;
            out.openPage = true;
            out.press = 1;
            return out;
        }
        if (!act || gaveUp_ || presses_ == 0) return out;
        if (now < last_ || now - last_ < kTabPressMs) return out;
        if (presses_ < kTabPresses) {
            ++presses_;
            last_ = now;
            out.pressB = true;
            out.press = presses_;
        } else {
            gaveUp_ = true;
            out.gaveUp = true;
        }
        return out;
    }
    bool in() const { return in_; }

private:
    bool in_ = false;
    bool gaveUp_ = false;
    int presses_ = 0;
    uint64_t last_ = 0;
};

}  // namespace tsv::gameinv
