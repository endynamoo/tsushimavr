#include "game/JutsuLoadoutGame.h"

#include <windows.h>

#include <atomic>
#include <filesystem>
#include <mutex>
#include <string>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "game/Equipment.h"
#include "game/EquipmentGame.h"
#include "game/ItemBannerGame.h"
#include "game/JutsuGame.h"
#include "game/KiGame.h"
#include "game/Liberation.h"
#include "game/ModSaveGame.h"

namespace tsv::jutsu::loadout {
namespace {

constexpr const char* kName = "jutsu loadout";
constexpr const wchar_t* kFolder = L"TsushimaVR Jutsu";
constexpr const wchar_t* kExt = L".jutsu";
constexpr const wchar_t* kCurrent = L"current";
constexpr uint64_t kEveryMs = 1000;

std::mutex g_mu;  // everything below
Settings g_settings;
bool g_settingsRead = false;
Loadout g_loadout = Default();
std::string g_from = "the first-run loadout (no record read yet)";
bool g_dirty = false;            // current.jutsu to write
std::wstring g_folder;           // the records' folder ("" until the save folder is known)
uint32_t g_handledReads = 0, g_handledWrites = 0;
bool g_feedSeen = false;
// The skill tree's Kuji (SkillTreeGame.cpp): slots past jutsu_loadout.txt's.
std::atomic<int> g_extraSlots{0};

std::wstring Wide(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring out(n > 0 ? static_cast<size_t>(n) : 0, L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), out.data(), n);
    return out;
}

// Beside the player's saves, as the territory book's: the mod's save folder when in use, else
// <game>\TsushimaVR Save\<id>\ (never Documents: Steam Cloud). Empty before the game built it.
std::wstring Folder(const std::wstring& dir) {
    std::wstring player = modsave::PlayerFolder();
    if (player.empty() || dir.empty()) return {};
    if (modsave::ActiveWhere() == modsave::Where::Mod) return modsave::WithSlash(player) + kFolder + L"\\";
    while (!player.empty() && (player.back() == L'\\' || player.back() == L'/')) player.pop_back();
    const size_t cut = player.find_last_of(L"\\/");
    const std::wstring id = cut == std::wstring::npos ? player : player.substr(cut + 1);
    if (id.empty()) return {};
    return modsave::WithSlash(dir) + modsave::kFolderName + L"\\" + id + L"\\" + kFolder + L"\\";
}

// g_mu held.
bool WriteLocked(const std::wstring& stem, const char* why) {
    if (g_folder.empty()) return false;
    std::string err;
    const std::wstring path = g_folder + stem + kExt;
    if (!equipment::WriteAtomic(std::filesystem::path(path), SaveText(g_loadout), &err)) {
        Log("%s: the record could NOT be written (%s, %s): %ls", kName, why, err.c_str(), path.c_str());
        return false;
    }
    return true;
}

// g_mu held. A record read: true if it was there and whole.
bool ReadLocked(const std::wstring& stem, Loadout* out, int* bad) {
    if (g_folder.empty()) return false;
    std::string text;
    if (!equipment::ReadText(std::filesystem::path(g_folder + stem + kExt), &text)) return false;
    return LoadText(text, out, bad);
}

// g_mu held: the loadout of a save the game just read.
void LoadForSlot(const std::string& slot) {
    const std::string stem = liberation::SlotStem(slot);
    Loadout l;
    int bad = 0;
    if (!stem.empty() && ReadLocked(Wide(stem), &l, &bad)) {
        g_from = "the record of " + slot;
    } else if (ReadLocked(kCurrent, &l, &bad)) {
        g_from = "current.jutsu (" + slot + " has no record of its own yet)";
    } else {
        l = Default(g_settings.slots);
        bad = 0;
        g_from = "the first-run loadout (every jutsu you have; no record yet)";
    }
    const int dropped = Fit(&l, g_settings.slots);
    g_loadout = l;
    Log("%s: the game read %s: %s: %s%s%s", kName, slot.c_str(), g_from.c_str(), Describe(g_loadout).c_str(),
        bad ? (", " + std::to_string(bad) + " line(s) not understood").c_str() : "",
        dropped ? (", " + std::to_string(dropped) + " taken off to fit jutsu_loadout.txt's slots").c_str() : "");
    g_dirty = true;  // current.jutsu follows the save in play
}

}  // namespace

void SetHandSigns(const handsigns::Config&) {
    // The page that showed the signs is the Skills page's now (SkillTreeGame.cpp keeps its own).
}

Snap Snapshot() {
    std::lock_guard lock(g_mu);
    Snap s;
    s.loadout = g_loadout;
    s.settings = g_settings;
    return s;
}

Change EquipSpell(Spell spell, const char* by) {
    std::lock_guard lock(g_mu);
    const Change c = Equip(&g_loadout, spell, g_settings.slots);
    Log("%s: %s equips %s: %s; the loadout now: %s", kName, by && *by ? by : "?", SpellId(spell), ChangeName(c),
        Describe(g_loadout).c_str());
    if (c == Change::Equipped) g_dirty = true;
    return c;
}

Change TakeOffSpell(Spell spell, const char* by) {
    std::lock_guard lock(g_mu);
    const Change c = TakeOff(&g_loadout, spell);
    Log("%s: %s takes off %s: %s; the loadout now: %s", kName, by && *by ? by : "?", SpellId(spell), ChangeName(c),
        Describe(g_loadout).c_str());
    if (c == Change::TakenOff) g_dirty = true;
    return c;
}

int TakeOffAll(const std::vector<Spell>& spells, const char* why) {
    std::lock_guard lock(g_mu);
    int n = 0;
    for (const Spell s : spells) {
        if (TakeOff(&g_loadout, s) == Change::TakenOff) ++n;
    }
    if (n) {
        g_dirty = true;
        Log("%s: %d taken off (%s); the loadout now: %s", kName, n, why && *why ? why : "?", Describe(g_loadout).c_str());
    }
    return n;
}

void SetExtraSlots(int extra) {
    if (extra < 0) extra = 0;
    if (extra > kMostSlots) extra = kMostSlots;
    g_extraSlots.store(extra, std::memory_order_relaxed);
}

void Tick(const std::wstring& dir) {
    static uint64_t last = 0;
    const uint64_t now = GetTickCount64();
    if (last && now - last < kEveryMs) return;
    last = now;

    // The switch.
    bool there = false;
    const std::string text = switches::SwitchText(dir, kSwitchFile, &there);
    Settings s = ParseSettings(there, text);
    // The skill tree's Kuji: one slot more than the file's (SetExtraSlots).
    const int extra = g_extraSlots.load(std::memory_order_relaxed);
    s.slots = s.slots + extra > kMostSlots ? kMostSlots : s.slots + extra;
    std::lock_guard lock(g_mu);
    if (!g_settingsRead || s.on != g_settings.on || s.slots != g_settings.slots) {
        g_settingsRead = true;
        g_settings = s;
        const int dropped = Fit(&g_loadout, s.slots);
        if (dropped) g_dirty = true;
        Log("%s: jutsu_loadout.txt %s: %s, %d slots%s%s; the loadout: %s (from %s)%s", kName,
            there ? "read" : "not there", s.on ? "ON (only equipped jutsu cast; the VR menu's Skills page)"
                                               : "OFF (every jutsu casts, as before the loadout)",
            s.slots, extra ? " (the skill tree's Kuji: +1)" : "",
            dropped ? (", " + std::to_string(dropped) + " taken off to fit").c_str() : "",
            Describe(g_loadout).c_str(), g_from.c_str(),
            s.unknown ? (", " + std::to_string(s.unknown) + " word(s) not understood").c_str() : "");
    }

    // The records beside the saves.
    const std::wstring folder = Folder(dir);
    if (folder != g_folder) {
        g_folder = folder;
        if (!folder.empty()) Log("%s: its records: %ls", kName, folder.c_str());
    }
    const equipment::SlotFeed feed = equipment::SlotFeedNow();
    if (!g_feedSeen) {
        g_feedSeen = true;
        g_handledReads = 0;  // a read before the first tick is still this start's load
        g_handledWrites = feed.writes;
        if (!feed.hooked) Log("%s: the game's save slot reads and writes are not seen (equipment's hooks): one loadout "
                              "for every save (current.jutsu)", kName);
    }
    if (!g_folder.empty() && feed.reads != g_handledReads) {
        g_handledReads = feed.reads;
        if (!feed.lastRead.empty()) LoadForSlot(feed.lastRead);
    }
    if (!g_folder.empty() && feed.writes != g_handledWrites) {
        g_handledWrites = feed.writes;
        const std::string stem = liberation::SlotStem(feed.lastWritten);
        if (!stem.empty() && WriteLocked(Wide(stem), feed.lastWritten.c_str())) {
            Log("%s: saved with the game's %s: %s", kName, feed.lastWritten.c_str(), Describe(g_loadout).c_str());
        }
    }
    if (g_dirty && !g_folder.empty() && WriteLocked(kCurrent, "current")) g_dirty = false;
}

Gate Ask(Spell spell) {
    std::lock_guard lock(g_mu);
    const Gate g = Check(g_loadout, spell, g_settings.on);
    if (g == Gate::Refused) {
        Log("%s: %s REFUSED: not equipped (equip it on the VR menu's Skills page, Loadout; jutsu_loadout.txt off "
            "lets every jutsu cast); equipped: %s",
            kName, SpellName(spell), Describe(g_loadout).c_str());
    } else if (g == Gate::Discover) {
        Log("%s: %s is a secret not found yet: this cast goes and finds it", kName, SpellId(spell));
    }
    return g;
}

void Found(Spell spell) {
    bool equipped = false;
    bool isNew = false;
    {
        std::lock_guard lock(g_mu);
        isNew = loadout::Found(&g_loadout, spell, g_settings.slots, &equipped);
        if (isNew) g_dirty = true;
        if (isNew) {
            Log("%s: SECRET FOUND: %s, %s; the loadout: %s", kName, SpellName(spell),
                equipped ? "equipped in a free slot" : "every slot is taken: equip it on the Skills page's Loadout",
                Describe(g_loadout).c_str());
        }
    }
    if (isNew) itembanner::Show(std::string("Secret jutsu: ") + SpellName(spell));
}

}  // namespace tsv::jutsu::loadout
