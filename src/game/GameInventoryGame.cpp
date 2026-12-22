#include "game/GameInventoryGame.h"

#include <windows.h>

#include <atomic>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>

#include "common/Log.h"
#include "core/SigScan.h"
#include "core/SwitchFiles.h"
#include "feature/Feature.h"
#include "game/GameMenuGame.h"
#include "game/EconomyGame.h"
#include "game/GearGame.h"
#include "game/InGameMenuEquipment.h"
#include "game/InGameMenuGame.h"
#include "game/InGameMenuInventory.h"
#include "game/ItemModelGame.h"
#include "game/KiLevelGame.h"
#include "xr/HeadTracking.h"
#include "xr/ViGEmGamepad.h"

namespace tsv::gameinv {
namespace {

namespace eq = tsv::ingamemenu::equip;
namespace ip = tsv::ingamemenu::invpage;

// The exe's gear kind names (pointers; as ItemGrantsGame.cpp and GearGame.cpp read them).
constexpr uintptr_t kGearKindNames = 0x17C07F0;
constexpr uint64_t kEveryMs = 1000;     // the snapshot while the VR menu is up
constexpr uint64_t kStaleMs = 2500;     // the page reads it itself when older (the game's thread asleep)
constexpr const char* kPage = ingamemenu::kPageEquipment;

uintptr_t g_base = 0;
Layout g_layout;                    // set once at install
gadgetcounts::Path g_counts;        // the counts' path, set once at install
std::atomic<int> g_mode{static_cast<int>(Mode::On)};
std::atomic<uintptr_t> g_jin{0};

std::mutex g_mu;
std::wstring g_dir;                 // the game folder (g_mu)
Snapshot g_last;                    // the latest snapshot (g_mu)
uint64_t g_lastAt = 0;              // when it was read (g_mu)
bool g_logged = false;              // the first snapshot logged (g_mu)
Snapshot g_loggedSnap;              // the last one logged (g_mu)
eq::State g_state;                  // the page's view (g_mu)
ip::State g_invState;               // the Inventory page's view (g_mu)
bool g_pageAdded = false;           // control thread

bool Rd(uintptr_t address, void* out, size_t size) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ImageBounds(uint32_t* imageSize, uint32_t* textBegin, uint32_t* textSize) {
    const auto* base = reinterpret_cast<const uint8_t*>(g_base);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (!g_base || dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return false;
    *imageSize = nt->OptionalHeader.SizeOfImage;
    const IMAGE_SECTION_HEADER* section = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section) {
        if (std::memcmp(section->Name, ".text", 6) == 0) {
            *textBegin = section->VirtualAddress;
            *textSize = section->Misc.VirtualSize;
            return true;
        }
    }
    return false;
}

// Where a pattern matches in .text, up to `most`; how many (most + 1: more).
size_t Find(const char* pattern, uint32_t textBegin, uint32_t textSize, uint32_t* where, size_t most) {
    sigs::Pattern p;
    if (!sigs::Parse(pattern, p)) return 0;
    size_t at[8] = {};
    const size_t n = sigs::FindAll(reinterpret_cast<const uint8_t*>(g_base + textBegin), textSize, p, at,
                                   most < 8 ? most : 8);
    for (size_t i = 0; i < n && i < most && i < 8; ++i) where[i] = textBegin + static_cast<uint32_t>(at[i]);
    return n;
}

void FollowAll() {
    uint32_t imageSize = 0, textBegin = 0, textSize = 0;
    if (!ImageBounds(&imageSize, &textBegin, &textSize)) {
        Log("inventory: the game's image could not be read: the game's inventory is NOT read (the Equipment page "
            "shows the mod's gear)");
        return;
    }
    const auto fetch = [&](uint32_t rva, size_t size) -> const uint8_t* {
        if (rva < textBegin || static_cast<uint64_t>(rva) + size > static_cast<uint64_t>(textBegin) + textSize) {
            return nullptr;
        }
        return reinterpret_cast<const uint8_t*>(g_base + rva);
    };
    // The gear bank: at the setters' places, else by their signatures.
    const char* how = "at their places";
    if (!FollowLayout(kSlotSetter, kTierSetter, kEquipWrite, kAcquiredCompare, fetch, g_layout)) {
        how = "by their signatures";
        const std::string why = g_layout.why;
        uint32_t setters[4] = {}, writes[2] = {};
        const size_t ns = Find(kSetterPattern, textBegin, textSize, setters, 4);
        const size_t nw = Find(kEquipWritePattern, textBegin, textSize, writes, 1);
        uint32_t slot = 0, tier = 0;
        for (size_t i = 0; i < ns && i < 4; ++i) {
            Setter s;
            if (!FollowSetter(setters[i], fetch, s)) continue;
            if (s.field == 0) slot = s.rva;
            else tier = s.rva;
        }
        if (slot && nw == 1) FollowLayout(slot, tier, writes[0], 0, fetch, g_layout);
        if (!g_layout.found) {
            Log("inventory: the game's gear bank NOT found (%s at its place; by signature: %zu setters, %zu Equip "
                "writes): the game's slots are not shown",
                why.c_str(), ns, nw);
        }
    }
    if (g_layout.found) {
        char tiers[32] = "NOT found";
        if (g_layout.tierField > 0) std::snprintf(tiers, sizeof(tiers), "at +0x%X", static_cast<unsigned>(g_layout.tierField));
        Log("inventory: the game's inventory found (%s): the object +0x%X, its gear bank +0x%X (Legends, the byte +0x%X "
            "== %u) or +0x%X (story); slots at +0x%X, acquired at +0x%X, tiers %s",
            how, g_layout.inventory, static_cast<unsigned>(g_layout.bankYes), g_layout.slotByte,
            static_cast<unsigned>(g_layout.yesValue), static_cast<unsigned>(g_layout.bankNo),
            static_cast<unsigned>(g_layout.slotField), static_cast<unsigned>(g_layout.acquiredField), tiers);
    }
    // The counts: the game's own count getter (GadgetCounts.h), at its place or by signature.
    if (!gadgetcounts::Follow(gadgetcounts::kCountGet, fetch, g_counts)) {
        uint32_t at[2] = {};
        if (Find(gadgetcounts::kCountGetPattern, textBegin, textSize, at, 1) == 1) {
            gadgetcounts::Follow(at[0], fetch, g_counts);
        }
    }
    Log("inventory: the game's craft counts %s", g_counts.found ? "found (the count getter's path): ammo, gadgets, "
                                                                  "materials and money"
                                                                : "NOT found: the counts are not shown");
    if (g_layout.found && g_counts.found && g_counts.slotByte != g_layout.slotByte) {
        Log("inventory: the counts' save-slot byte +0x%X is not the gear bank's +0x%X (both read as they are)",
            g_counts.slotByte, g_layout.slotByte);
    }
}

// The exe's name of gear kind `kind` ("" when it cannot be read).
void KindName(int kind, char out[32]) {
    out[0] = 0;
    uintptr_t p = 0;
    char text[32] = {};
    if (kind < 0 || kind >= kGearKinds || !Rd(g_base + kGearKindNames + 8 * static_cast<uintptr_t>(kind), &p, 8) ||
        !Rd(p, text, sizeof(text))) {
        return;
    }
    text[31] = 0;
    for (const char c : text) {
        if (!c) break;
        if (c < 32 || c > 126) return;
    }
    std::memcpy(out, text, sizeof(text));
}

// The game's inventory now: read only, every read guarded. Any thread.
Snapshot ReadNow(uintptr_t jin) {
    Snapshot s;
    if (!g_base) return s;
    if (g_layout.found) {
        uint8_t which = 0;
        static uint8_t bank[kBankBytes];  // one reader at a time (readMu)
        static std::mutex readMu;
        std::lock_guard lock(readMu);
        if (Rd(g_base + g_layout.slotByte, &which, 1)) {
            s.legends = which == g_layout.yesValue;
            if (Rd(g_base + g_layout.inventory + static_cast<uintptr_t>(BankFor(g_layout, which)), bank, sizeof(bank))) {
                FromBank(bank, g_layout, &s);
                for (int i = 0; i < kGearSlots; ++i) {
                    if (s.slot[i] >= 0) KindName(s.slot[i], s.name[i]);
                }
            }
        }
    }
    if (g_counts.found) {
        uint8_t which = 0;
        int32_t counts[kCraftKinds] = {};
        if (Rd(g_base + g_counts.slotByte, &which, 1) &&
            Rd(g_base + gadgetcounts::CountAt(g_counts, which, 0), counts, sizeof(counts))) {
            for (int k = 0; k < kCraftKinds; ++k) s.count[k] = SaneCount(true, counts[k]);
            s.countsRead = true;
        }
    }
    int32_t most[kCraftKinds] = {};
    if (jin && Rd(jin + kHeroMost, most, sizeof(most))) {
        for (int k = 0; k < kCraftKinds; ++k) s.most[k] = most[k] >= 0 && most[k] <= 100000 ? most[k] : -1;
    }
    return s;
}

// Stores a snapshot and logs it: the first one whole, then what changed. g_mu held.
void StoreLocked(const Snapshot& s, uint64_t now, const char* where) {
    g_last = s;
    g_lastAt = now;
    if (!s.read && !s.countsRead) return;
    if (!g_logged) {
        g_logged = true;
        g_loggedSnap = s;
        Log("inventory: snapshot (%s): %s", where, Summary(s).c_str());
        return;
    }
    if (s != g_loggedSnap) {
        const std::string changes = Changes(g_loggedSnap, s);
        g_loggedSnap = s;
        if (!changes.empty()) Log("inventory: snapshot changed (%s): %s", where, changes.c_str());
    }
}

std::string ReadAll(const std::wstring& path, bool* there) {
    std::ifstream file(path, std::ios::binary);
    if (there) *there = static_cast<bool>(file);
    return file ? std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()) : std::string();
}

const char* FirstPage(std::initializer_list<const char*> names) {
    for (const char* n : names) {
        if (ingamemenu::HasPage(n)) return n;
    }
    return "";
}

// --- The Equipment page --------------------------------------------------------------------

// What both pages are built from: the mod's gear (`*inv`), the game's snapshot (`*snap`).
eq::In PageIn(gear::Inventory* inv_, Snapshot* snap_) {
    const Mode mode = Current();
    std::wstring dir;
    {
        std::lock_guard lock(g_mu);
        dir = g_dir;
    }
    gear::Inventory& inv = *inv_;
    Snapshot& snap = *snap_;
    eq::In in;
    in.mode = mode;
    in.gearOn = gear::MenuInventory(&inv);
    if (!in.gearOn) {
        // The mod's gear is off or not read yet: its save, read only.
        bool there = false;
        const std::string text = ReadAll(dir + L"tsushimavr_gear.json", &there);
        std::string error;
        if (there && !gear::FromJson(text, &inv, &error)) {
            inv = gear::Inventory{};
            in.gearError = error.empty() ? "unreadable" : error;
        }
    }
    in.inv = &inv;
    if (Reads(mode)) {
        snap = Latest(true);
        in.game = &snap;
        if (!snap.read) in.gameWhy = g_layout.found ? "not readable now" : "not found in this game build";
    } else {
        in.gameWhy = "inventory.txt off";
    }
    // The links' pages by name (InGameMenu.h kPageNames), the old names after (HasPage knows them too).
    in.jutsuPage = FirstPage({ingamemenu::kPageSkills, ingamemenu::kPageJutsu});  // the Skills page has the loadout
    in.loadoutPage = FirstPage({"Loadout", ingamemenu::kPageWar, "War table"});
    in.last = gear::LastMenuResult();
    gear::MenuOnYou(&in.present, &in.onBack);  // equip-loot
    in.kiLine = tsv::kilevel::MenuText();      // ki levels: "" while ki_levels.txt is off
    // Inventory v2 (item_models.txt, ItemModelGame.h): the pieces as their game models; "Look" opens
    // the creator's preview (the samurai's own body wearing it all).
    in.models = !dir.empty() && tsv::itemmodels::Enabled(dir);
    in.lookPage = in.models ? FirstPage({ingamemenu::kPageSamurai}) : "";
    // Equipment v2 (perks.txt, GearForge.h): the smith's work, the forge's purse and the gear cap.
    in.forge = in.gearOn && gear::PerksOn();
    in.purseKnown = in.gearOn && gear::MenuPurse(&in.purse, &in.bank);
    in.gearCap = gear::GearCap();
    in.food = tsv::economy::FoodCarried();
    return in;
}

// Equipment v2: the smith's asks (Upgrade, Reroll, Revalue, Salvage confirmed) to the gear's queue,
// from either page (`page` for the log). True when asked; `*status` the page's line.
bool AskForge(const char* page, gear::MenuAction what, uint32_t id, int perk, std::string* status) {
    const Mode mode = Current();
    if (!Acts(mode)) {
        *status = std::string("Read only (inventory.txt ") + ModeName(mode) + ").";
        return false;
    }
    if (!gear::PerksOn()) {
        *status = "The smith's work is off (perks.txt).";
        Log("inventory: the %s page's %s of #%u NOT asked: perks.txt is off", page, gear::MenuActionName(what), id);
        return false;
    }
    gear::Inventory inv;
    const bool found = gear::MenuInventory(&inv) && eq::Find(inv, id, nullptr, nullptr, nullptr);
    if (!found || !gear::RequestFromMenu(what, id, perk)) {
        *status = !gear::On() ? "The mod's gear is off (gear.txt)." : !found ? "That piece is no longer there." : "Busy: try again.";
        Log("inventory: the %s page's %s of #%u NOT asked: %s", page, gear::MenuActionName(what), id, status->c_str());
        return false;
    }
    *status = what == gear::MenuAction::Upgrade   ? "Upgrading..."
              : what == gear::MenuAction::Salvage ? "Breaking it down..."
                                                  : "Rerolling...";
    Log("inventory: the %s page asks the smith to %s #%u%s", page, gear::MenuActionName(what), id,
        what == gear::MenuAction::Reroll || what == gear::MenuAction::Revalue ? (" perk " + std::to_string(perk + 1)).c_str()
                                                                               : "");
    return true;
}

ingamemenu::PageContent Content() {
    eq::State st;
    {
        std::lock_guard lock(g_mu);
        if (ingamemenu::CurrentAsk() == ingamemenu::Ask::Open) g_state = eq::State{};
        st = g_state;
    }
    gear::Inventory inv;
    Snapshot snap;
    const eq::In in = PageIn(&inv, &snap);
    return eq::Build(st, in);
}

bool Row(const std::string& id, std::string* status) {
    const eq::RowAsk a = eq::ParseRow(id);
    const Mode mode = Current();
    switch (a.what) {
        case eq::RowAsk::What::Smith:  // equipment v2: the smith's views
        case eq::RowAsk::What::Rerolls:
        case eq::RowAsk::What::Salvage: {
            std::lock_guard lock(g_mu);
            eq::Navigate(&g_state, a);
            Log("inventory: the Equipment page: the %s view of #%u%s", eq::ViewName(g_state.view), a.id,
                a.what == eq::RowAsk::What::Salvage ? " (salvage asked once: Confirm shown)" : "");
            return true;
        }
        case eq::RowAsk::What::Upgrade:
        case eq::RowAsk::What::Reroll:
        case eq::RowAsk::What::Revalue:
        case eq::RowAsk::What::Scrap: {
            const gear::MenuAction what = a.what == eq::RowAsk::What::Upgrade  ? gear::MenuAction::Upgrade
                                          : a.what == eq::RowAsk::What::Reroll ? gear::MenuAction::Reroll
                                          : a.what == eq::RowAsk::What::Revalue ? gear::MenuAction::Revalue
                                                                                : gear::MenuAction::Salvage;
            if (!AskForge("Equipment", what, a.id, a.perk, status)) return false;
            std::lock_guard lock(g_mu);
            g_state.confirm = 0;
            if (what == gear::MenuAction::Salvage) {  // the piece goes: back to the inventory
                g_state.view = eq::View::Inventory;
                g_state.id = 0;
                g_state.part = 0;
            }
            return true;
        }
        case eq::RowAsk::What::Go:
        case eq::RowAsk::What::Open:
        case eq::RowAsk::What::Next:
        case eq::RowAsk::What::Sort: {
            if (a.what == eq::RowAsk::What::Open) {
                // equip-loot: opened: its "new" marker goes (the game's thread clears it).
                gear::Inventory inv;
                gear::Item item;
                if (gear::MenuInventory(&inv) && eq::Find(inv, a.id, nullptr, nullptr, &item) && item.fresh) {
                    gear::RequestFromMenu(gear::MenuAction::Seen, a.id);
                }
            }
            std::lock_guard lock(g_mu);
            eq::Navigate(&g_state, a);
            if (a.what == eq::RowAsk::What::Sort) {
                Log("inventory: the Equipment page sorts the inventory by %s", gear::SortName(g_state.sort));
            }
            return true;
        }
        case eq::RowAsk::What::Link:
            ingamemenu::OpenPage(a.page, "the Equipment page's link");
            return true;
        case eq::RowAsk::What::Wear:
        case eq::RowAsk::What::Stash:
        case eq::RowAsk::What::Drop: {
            if (!Acts(mode)) {
                *status = std::string("Read only (inventory.txt ") + ModeName(mode) + ").";
                return false;
            }
            gear::Inventory inv;
            gear::Slot slot = gear::Slot::Count;
            int index = -1;
            const bool found = gear::MenuInventory(&inv) && eq::Find(inv, a.id, &slot, &index, nullptr);
            const gear::MenuAction what = a.what == eq::RowAsk::What::Wear    ? gear::MenuAction::Wear
                                          : a.what == eq::RowAsk::What::Stash ? gear::MenuAction::Stash
                                                                              : gear::MenuAction::Drop;
            if (!found || !gear::RequestFromMenu(what, a.id)) {
                *status = !gear::On() ? "The mod's gear is off (gear.txt)." : !found ? "That piece is no longer there."
                                                                                   : "Busy: try again.";
                Log("inventory: the Equipment page's %s of #%u NOT asked: %s", gear::MenuActionName(what), a.id,
                    status->c_str());
                return false;
            }
            *status = std::string(what == gear::MenuAction::Wear ? "Putting it on..." : what == gear::MenuAction::Stash
                                                                                          ? "Into the inventory..."
                                                                                          : "Dropping it...");
            Log("inventory: the Equipment page asks to %s #%u (%s)", gear::MenuActionName(what), a.id,
                slot != gear::Slot::Count ? "worn" : "in the inventory");
            std::lock_guard lock(g_mu);
            g_state.view = slot != gear::Slot::Count && what != gear::MenuAction::Wear ? eq::View::TakeOff : eq::View::Inventory;
            g_state.id = 0;
            g_state.part = 0;
            return true;
        }
        default: return false;
    }
}

// --- The Inventory page (InGameMenuInventory.h): everything carried, a press from the first page

ingamemenu::PageContent InvContent() {
    ip::State st;
    const ingamemenu::Ask ask = ingamemenu::CurrentAsk();
    {
        std::lock_guard lock(g_mu);
        if (ask == ingamemenu::Ask::Open) {
            const gear::SortBy sort = g_invState.sort;  // the sort is kept while the game runs
            g_invState = ip::State{};
            g_invState.sort = sort;
        }
        st = g_invState;
    }
    gear::Inventory inv;
    Snapshot snap;
    const eq::In in = PageIn(&inv, &snap);
    if (ask == ingamemenu::Ask::Open) {
        const ip::Counts c = ip::CountsOf(in);
        Log("inventory: the Inventory page opened: %d of %d in the satchel (%d new), %d worn; worn %d, weapons %d, "
            "gadgets %d (+%d counts), satchel %d, materials %d counts; the game's counts %s; %s",
            c.carried, gear::kSatchelSize, c.fresh, c.worn, c.pieces[0], c.pieces[1], c.pieces[2],
            c.entries[2] - c.pieces[2], c.pieces[3], c.entries[4],
            in.game && in.game->countsRead ? "read" : "NOT read",
            gameinv::Acts(in.mode) && in.gearOn ? "its actions live" : "read only");
    }
    return ip::Build(st, in);
}

bool InvRow(const std::string& id, std::string* status) {
    const ip::RowAsk a = ip::ParseRow(id);
    const Mode mode = Current();
    switch (a.what) {
        case ip::RowAsk::What::Upgrade:  // equipment v2: the smith's work
        case ip::RowAsk::What::Reroll:
        case ip::RowAsk::What::Revalue:
        case ip::RowAsk::What::Scrap: {
            const gear::MenuAction what = a.what == ip::RowAsk::What::Upgrade  ? gear::MenuAction::Upgrade
                                          : a.what == ip::RowAsk::What::Reroll ? gear::MenuAction::Reroll
                                          : a.what == ip::RowAsk::What::Revalue ? gear::MenuAction::Revalue
                                                                                : gear::MenuAction::Salvage;
            if (!AskForge("Inventory", what, a.id, a.perk, status)) return false;
            std::lock_guard lock(g_mu);
            g_invState.confirm = 0;
            if (what == gear::MenuAction::Salvage) ip::AfterAction(&g_invState);
            return true;
        }
        case ip::RowAsk::What::Smith:
        case ip::RowAsk::What::Rerolls:
        case ip::RowAsk::What::Salvage:
        case ip::RowAsk::What::Group:
        case ip::RowAsk::What::Open:
        case ip::RowAsk::What::Next:
        case ip::RowAsk::What::Sort:
        case ip::RowAsk::What::Back: {
            if (a.what == ip::RowAsk::What::Open) {
                gear::Inventory inv;
                gear::Item item;
                if (gear::MenuInventory(&inv) && eq::Find(inv, a.id, nullptr, nullptr, &item) && item.fresh) {
                    gear::RequestFromMenu(gear::MenuAction::Seen, a.id);
                }
            }
            std::lock_guard lock(g_mu);
            ip::Navigate(&g_invState, a);
            Log("inventory: the Inventory page: %s%s%s -> the %s view (%s)", ip::WhatName(a.what),
                a.id ? " #" : "", a.id ? std::to_string(a.id).c_str() : "", ip::ViewName(g_invState.view),
                g_invState.view == ip::View::Top ? "the groups"
                : a.what == ip::RowAsk::What::Sort ? gear::SortName(g_invState.sort)
                                                    : ip::GroupName(g_invState.group));
            return true;
        }
        case ip::RowAsk::What::Link:
            ingamemenu::OpenPage(a.page, "the Inventory page's link");
            return true;
        case ip::RowAsk::What::Wear:
        case ip::RowAsk::What::Stash:
        case ip::RowAsk::What::Drop: {
            if (!Acts(mode)) {
                *status = std::string("Read only (inventory.txt ") + ModeName(mode) + ").";
                return false;
            }
            gear::Inventory inv;
            gear::Slot slot = gear::Slot::Count;
            const bool found = gear::MenuInventory(&inv) && eq::Find(inv, a.id, &slot, nullptr, nullptr);
            const gear::MenuAction what = a.what == ip::RowAsk::What::Wear    ? gear::MenuAction::Wear
                                          : a.what == ip::RowAsk::What::Stash ? gear::MenuAction::Stash
                                                                              : gear::MenuAction::Drop;
            if (!found || !gear::RequestFromMenu(what, a.id)) {
                *status = !gear::On() ? "The mod's gear is off (gear.txt)." : !found ? "That piece is no longer there."
                                                                                   : "Busy: try again.";
                Log("inventory: the Inventory page's %s of #%u NOT asked: %s", ip::WhatName(a.what), a.id,
                    status->c_str());
                return false;
            }
            *status = what == gear::MenuAction::Wear    ? "Equipping..."
                      : what == gear::MenuAction::Stash ? "Into the satchel..."
                                                        : "Dropping it in front of you...";
            Log("inventory: the Inventory page asks to %s #%u (%s)", ip::WhatName(a.what), a.id,
                slot != gear::Slot::Count ? "worn" : "in the satchel");
            std::lock_guard lock(g_mu);
            ip::AfterAction(&g_invState);
            return true;
        }
        default: return false;
    }
}

// --- The switch and the game's thread ------------------------------------------------------

void ReadSwitch(const std::wstring& dir) {
    Mode mode = Mode::Off;
    bool there = false, unknown = false;
    if (switches::Override(dir, kSwitchFile) != runoverride::Say::Off) {
        const std::string text = switches::SwitchText(dir, kSwitchFile, &there);
        mode = ParseMode(text, &unknown);
    }
    {
        std::lock_guard lock(g_mu);
        g_dir = dir;
    }
    const int before = g_mode.exchange(static_cast<int>(mode), std::memory_order_relaxed);
    static bool said = false;
    if (!said || before != static_cast<int>(mode)) {
        said = true;
        Log("inventory: inventory.txt %s: %s%s", there ? "read" : "not there (the default)", ModeName(mode),
            mode == Mode::On      ? " (the Equipment page acts on the mod's gear; the game's Gear tab is sent to it; "
                                    "the game's inventory and save are never written)"
            : mode == Mode::Game  ? " (the Equipment page acts on the mod's gear; the game's Gear tab is left alone)"
            : mode == Mode::Probe ? " (the snapshot and the Gear tab logged only; the page read only)"
                                  : " (nothing read; the page shows the mod's gear read only)");
        if (unknown) Log("inventory: inventory.txt has words not understood (on, game, probe, off)");
    }
    if (!g_pageAdded) {
        g_pageAdded = true;
        // The Inventory page first in the column (one press from the menu's first page), then
        // the Equipment page where it was.
        ingamemenu::AddPage(ip::kPageName, InvContent, InvRow, kEveryMs, 0);
        ingamemenu::AddPage(kPage, Content, Row, kEveryMs);
    }
}

void OnImage(const feature::ImageCtx& ctx) {
    const Mode mode = Current();
    if (ctx.jin) g_jin.store(ctx.jin, std::memory_order_relaxed);
    if (mode == Mode::Off) return;
    const uint64_t now = GetTickCount64();

    // The game's Gear tab sent to ours.
    static GearTab tab;
    // The map's way (MapScroll.h MapOpener) walks the tabs to the Map with LB: the Gear tab it
    // passes is left alone (B there would close the game menu under it).
    const bool walking = xr::MapOpening();
    const TabOut t = tab.Update(gamemenu::FocusScreen(), now, SendsGearTab(mode) && !walking);
    if (t.entered && walking) {
        Log("inventory: the game's Gear tab opened on the way to the map's tab: left alone");
    } else if (t.entered) {
        Log(mode == Mode::On      ? "inventory: the game's Gear tab opened: sent back (B), our Equipment page asked for"
            : mode == Mode::Game  ? "inventory: the game's Gear tab opened: left alone (inventory.txt game)"
                                  : "inventory: probe: the game's Gear tab opened (inventory.txt on would press B and "
                                    "open our Equipment page)");
    }
    if (t.pressB) {
        input::PressB(input::PressWho::InGameMenu);
        if (t.press > 1) {
            Log("inventory: the Gear tab is still the game's focus: B again (%d of %d; a Gear sub-list goes back one "
                "level)",
                t.press, kTabPresses);
        }
    }
    if (t.openPage) ingamemenu::OpenPage(kPage, "the game's Gear tab");
    if (t.gaveUp) {
        Log("inventory: the Gear tab is still the game's focus after %d B presses: left to the player", kTabPresses);
    }

    // The snapshot: once when the VR menu opens, then once a second while it is up.
    static bool wasShown = false;
    const bool shown = ingamemenu::Shown();
    bool due = false;
    {
        std::lock_guard lock(g_mu);
        due = shown && (!wasShown || now - g_lastAt >= kEveryMs);
    }
    wasShown = shown;
    if (!due) return;
    const Snapshot s = ReadNow(ctx.jin ? ctx.jin : g_jin.load(std::memory_order_relaxed));
    std::lock_guard lock(g_mu);
    StoreLocked(s, now, "the VR menu is up");
}

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "inventory"; }
    std::wstring_view Switch() const override { return kSwitchFile; }
    bool Install(const feature::InstallCtx& ctx) override {
        g_base = ctx.base;
        FollowAll();
        return true;
    }
    void ReadSwitch(const feature::SwitchView& v) override {
        gameinv::ReadSwitch(v.Dir());
    }
    void OnImage(const feature::ImageCtx& ctx) override {
        gameinv::OnImage(ctx);
    }
};
TableRowFeature g_tableRow;

}  // namespace

Mode Current() { return static_cast<Mode>(g_mode.load(std::memory_order_relaxed)); }

Snapshot Latest(bool fresh) {
    const uint64_t now = GetTickCount64();
    {
        std::lock_guard lock(g_mu);
        if (!fresh || (g_lastAt && now - g_lastAt < kStaleMs)) return g_last;
    }
    const Snapshot s = ReadNow(g_jin.load(std::memory_order_relaxed));
    std::lock_guard lock(g_mu);
    StoreLocked(s, now, "the Equipment page");
    return s;
}

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::gameinv
