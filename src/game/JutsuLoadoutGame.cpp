#include "game/JutsuLoadoutGame.h"

#include <windows.h>

#include <filesystem>
#include <mutex>
#include <string>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "game/Equipment.h"
#include "game/EquipmentGame.h"
#include "game/InGameMenuGame.h"
#include "game/ItemBannerGame.h"
#include "game/JutsuArts.h"
#include "game/JutsuGame.h"
#include "game/KiGame.h"
#include "game/Liberation.h"
#include "game/ModSaveGame.h"
#include "game/SkillTreeGame.h"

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
Loadout g_loadout = Default();  // worked out again at the first tick, with the arts registered
std::string g_from = "the first-run loadout (no record read yet)";
// The loadout in play is a save's: one was read, or written with this one (a new game). Until then it is
// only the first run's, and current.jutsu (what a save with no record of its own takes) is never
// written: the player's last one must not be lost to it.
bool g_played = false;
bool g_dirty = false;            // current.jutsu to write, once g_played
int g_fileSlots = kDefaultSlots;  // jutsu_loadout.txt's slots
int g_extraSlots = 0;             // the skill tree's (Kuji): g_settings.slots is both
handsigns::Config g_signs;       // the hand-sign table now
PageState g_page;
std::wstring g_folder;           // the records' folder ("" until the save folder is known)
uint32_t g_handledReads = 0, g_handledWrites = 0;
bool g_feedSeen = false;
// The player's own signs (JutsuSigns.h): the equipped arts the book was last settled for (a newcomer
// yields its first sign to these), hand_signs.txt's table (a player's own seeds the book once), and the
// banners to show once the lock is let go (Tick).
std::vector<Spell> g_settledFor;
bool g_settledOnce = false;
handsigns::Config g_signFile;
bool g_signFileShipped = true;
bool g_signFileSeen = false;
std::vector<std::string> g_signBanners;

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
bool ReadLocked(const std::wstring& stem, Loadout* out, int* bad, int* old = nullptr) {
    if (g_folder.empty()) return false;
    std::string text;
    if (!equipment::ReadText(std::filesystem::path(g_folder + stem + kExt), &text)) return false;
    return LoadText(text, out, bad, old);
}

// g_mu held: how many slots there are (jutsu_loadout.txt's, and the skill tree's Kuji).
void SlotsNow() {
    const int slots = g_fileSlots + g_extraSlots;
    g_settings.slots = slots > kMostSlots ? kMostSlots : slots;
}

// "two hands" / "one hand" for the player.
const char* HandsOf(signs::Way w) { return w == signs::Way::Clap ? "two hands" : "one hand"; }

// g_mu held: no two equipped arts share a first sign in a way (JutsuSigns.h Settle): an art that came
// (`arrived`, or any not in the last settled loadout) yields to the ones there, taking `replaced`'s
// first sign when it took its slot. Logged; a banner for each chain that changed, and for `arrived` when
// it has none now in a way.
void SettleLocked(Spell replaced, Spell arrived, const char* why) {
    std::vector<Spell> there;
    if (g_settledOnce) {
        for (Spell s : g_settledFor) {
            if (s != arrived) there.push_back(s);
        }
    }
    const signs::Book before = g_loadout.book;
    std::vector<std::string> said;
    std::vector<signs::Left> stuck;
    const int changed = signs::Settle(&g_loadout.book, g_loadout.equipped, there, replaced, &said, &stuck);
    g_settledFor = g_loadout.equipped;
    g_settledOnce = true;
    for (const std::string& line : said) Log("jutsu signs: settled (%s): %s", why, line.c_str());
    if (changed > 0) g_dirty = true;
    for (Spell s : g_loadout.equipped) {
        for (int w = 0; w < signs::kWays; ++w) {
            const signs::Way way = static_cast<signs::Way>(w);
            const std::string now = signs::ChainOf(g_loadout.book, s, way);
            if (now == signs::ChainOf(before, s, way)) continue;
            g_signBanners.push_back(std::string(ShownOf(Arts(), s).name) + ": its " +
                                    (way == signs::Way::Clap ? "clap" : "one-hand seal") + " now starts " +
                                    signs::SignSays(way, signs::FirstOf(now)));
        }
    }
    for (const signs::Left& l : stuck) {
        if (l.spell != arrived) continue;  // at a load or a start: the log only (the seal has 3 first tips)
        g_signBanners.push_back(std::string(ShownOf(Arts(), l.spell).name) + ": no free " + HandsOf(l.way) +
                                " sign. Skills, Signs");
    }
}

// g_mu held: a player's own hand_signs.txt table seeds the book in play, once (JutsuSigns.h Seed).
void SeedLocked() {
    if (!g_signFileSeen || g_signFileShipped || g_loadout.book.seeded) return;
    const int n = signs::Seed(&g_loadout.book, g_signFile);
    g_dirty = true;
    Log("jutsu signs: hand_signs.txt has the player's own spell lines: %d art(s) take their two-hand chains from them, "
        "once (the record says signs_seeded): %s",
        n, n ? signs::BookLines(g_loadout.book).c_str() : "none of its lines names an art");
    if (n) SettleLocked(Spell::Count, Spell::Count, "seeded from hand_signs.txt");
}

// g_mu held. A first-run loadout the player has not changed follows the arts this build has (and the
// slots).
bool RefreshLocked(const char* when) {
    const std::string was = Describe(g_loadout);
    if (!Refresh(&g_loadout, g_settings.slots, CastableMask(Arts()))) return false;
    Log("%s: the first-run loadout, never changed by the player, worked out again (%s): %s -> %s", kName, when,
        was.c_str(), Describe(g_loadout).c_str());
    return true;
}

// g_mu held: the loadout of a save the game just read.
void LoadForSlot(const std::string& slot) {
    const std::string stem = liberation::SlotStem(slot);
    Loadout l;
    int bad = 0;
    int old = 0;
    if (!stem.empty() && ReadLocked(Wide(stem), &l, &bad, &old)) {
        g_from = "the record of " + slot;
    } else if (ReadLocked(kCurrent, &l, &bad, &old)) {
        g_from = slot.empty() ? "current.jutsu" : "current.jutsu (" + slot + " has no record of its own yet)";
    } else {
        l = Default(g_settings.slots, CastableMask(Arts()));
        bad = 0;
        old = 0;
        g_from = "the first-run loadout (the first arts that can be cast; no record yet)";
    }
    const int dropped = Fit(&l, g_settings.slots);
    g_loadout = l;
    Log("%s: %s%s: %s: %s%s%s%s", kName, slot.empty() ? "the saves are not seen" : "the game read ", slot.c_str(),
        g_from.c_str(), Describe(g_loadout).c_str(),
        bad ? (", " + std::to_string(bad) + " line(s) not understood").c_str() : "",
        dropped ? (", " + std::to_string(dropped) + " taken off to fit jutsu_loadout.txt's slots").c_str() : "",
        old ? (", " + std::to_string(old) + " old id(s) read as the arts that replaced them (written back new)").c_str()
            : "");
    RefreshLocked("the arts with code now");
    g_played = true;
    g_dirty = true;  // current.jutsu follows the save in play (and an old id is written back new)
    // Its signs: the slots in order keep their first signs (a record of an older build has none of its own).
    Log("jutsu signs: %s: the player's own chains: %s", g_from.c_str(),
        signs::BookLines(g_loadout.book).empty() ? "none (the shipped ones)" : signs::BookLines(g_loadout.book).c_str());
    g_settledOnce = false;
    SettleLocked(Spell::Count, Spell::Count, "the record read");
    SeedLocked();
}

// --- The page before the skill tree (the Skills page shows it while the tree is off) -------------

PageIn PageInput() {
    PageIn in;
    Settings settings;
    handsigns::Config signs;
    signs::Book book;
    {
        std::lock_guard lock(g_mu);
        settings = g_settings;
        signs = g_signs;
        book = g_loadout.book;
    }
    in.settings = settings;
    in.unit = ki::Unit();
    static const onehandseal::Table tips = ActiveTips(Arts());  // registered at load: the same all session
    in.tips = &tips;
    for (int i = 0; i < kSpells; ++i) {
        const Spell s = static_cast<Spell>(i);
        const Rule r = CostNow(s);
        in.spells[i].cost = r.cost;
        in.spells[i].smokeFirst = r.smokeFirst;
        in.spells[i].selfPays = r.selfPays;
        in.spells[i].clap = ClapWords(signs, SpellId(s));
        if (signs::Editable(s)) {  // the player's own chains (JutsuSigns.h), with their levels
            // The levels' signs (the rank each needs: the Skills page's Signs view).
            in.spells[i].clap = signs::ChainSays(signs::Way::Clap, signs::ChainOf(book, s, signs::Way::Clap), signs::kMostLevels);
            in.spells[i].seal = signs::ChainSays(signs::Way::Seal, signs::ChainOf(book, s, signs::Way::Seal), signs::kMostLevels);
            in.spells[i].fromBook = true;
        }
        in.spells[i].built = Arts().Of(s) != nullptr;
        if (StandsFor(Arts(), s)) {  // the old spell, until the art's own code is registered
            const Shown shown = ShownOf(Arts(), s);
            in.spells[i].name = shown.name;
            in.spells[i].kanji = shown.kanji;
            in.spells[i].button = shown.button;
            in.spells[i].says = shown.says;
        }
    }
    return in;
}

}  // namespace

// g_mu held: `in` takes the slot of `out`.
static Change ReplaceLocked(Spell out, Spell in, const char* by) {
    const Change c = Arts().Of(in) ? loadout::Replace(&g_loadout, out, in) : Change::NotJutsu;
    Log("%s: %s puts %s in the slot of %s: %s; the loadout now: %s", kName, by && *by ? by : "?", SpellId(in),
        SpellId(out), ChangeName(c), Describe(g_loadout).c_str());
    if (c == Change::Equipped) {
        g_dirty = true;
        SettleLocked(out, in, "replaced");
    }
    return c;
}

ingamemenu::PageContent OldPage() {
    PageIn in = PageInput();
    Loadout l;
    PageState st;
    {
        std::lock_guard lock(g_mu);
        if (ingamemenu::CurrentAsk() == ingamemenu::Ask::Open) g_page = PageState{};
        l = g_loadout;
        st = g_page;
    }
    in.loadout = &l;
    return Build(st, in);
}

bool OldPageRow(const std::string& id, std::string* status) {
    const RowAsk a = ParseRow(id);
    std::lock_guard lock(g_mu);
    switch (a.what) {
        case RowAsk::What::List: {
            const int first = g_page.first;  // back to the list's page it was on
            g_page = PageState{};
            g_page.first = first;
            return true;
        }
        case RowAsk::What::More:
            if (g_page.view == View::Replace) {
                g_page.slot += ingamemenu::kSideRows - 2;
                if (g_page.slot >= static_cast<int>(g_loadout.equipped.size())) g_page.slot = 0;
                return true;
            }
            g_page.view = View::List;
            g_page.first = NextFirst(g_page.first, CastableMask(Arts()), &g_loadout);
            return true;
        case RowAsk::What::Pick:
            g_page.view = View::Detail;
            g_page.spell = a.spell;
            return true;
        case RowAsk::What::Swap:
            g_page.view = View::Replace;
            g_page.spell = a.spell;
            g_page.slot = 0;
            return true;
        case RowAsk::What::Replace: {
            if (g_page.view != View::Replace) return false;
            const bool ok = ReplaceLocked(a.spell, g_page.spell, "the Jutsu page") == Change::Equipped;
            *status = ok ? std::string(ShownOf(Arts(), g_page.spell).name) + " equipped."
                         : "Not changed: pick another.";
            g_page.view = View::Detail;
            return ok;
        }
        case RowAsk::What::Equip:
        case RowAsk::What::TakeOff: {
            if (a.what == RowAsk::What::Equip && !Arts().Of(a.spell)) {
                *status = "Not changed: not built yet.";
                Log("%s: the Jutsu page equips %s: REFUSED: not built yet", kName, SpellId(a.spell));
                return false;
            }
            const Change c = a.what == RowAsk::What::Equip ? Equip(&g_loadout, a.spell, g_settings.slots)
                                                           : TakeOff(&g_loadout, a.spell);
            const bool ok = c == Change::Equipped || c == Change::TakenOff;
            const std::string name = Known(g_loadout, a.spell) ? ShownOf(Arts(), a.spell).name : "???";
            *status = ok ? name + (c == Change::Equipped ? " equipped." : " taken off.")
                         : std::string("Not changed: ") + ChangeName(c) + ".";
            Log("%s: the Jutsu page %s %s: %s; the loadout now: %s", kName,
                a.what == RowAsk::What::Equip ? "equips" : "takes off", SpellId(a.spell), ChangeName(c),
                Describe(g_loadout).c_str());
            if (ok) g_dirty = true;
            return ok;
        }
        default: return false;
    }
}

void SetHandSigns(const handsigns::Config& config) {
    std::lock_guard lock(g_mu);
    g_signs = config;
}

Snap Snapshot() {
    Snap s;
    s.in = PageInput();
    std::lock_guard lock(g_mu);
    s.loadout = g_loadout;
    s.in.settings = g_settings;
    return s;
}

Change Set(Spell spell, bool on, const char* by) {
    std::lock_guard lock(g_mu);
    const Change c = on ? Equip(&g_loadout, spell, g_settings.slots) : TakeOff(&g_loadout, spell);
    Log("%s: %s %s %s: %s; the loadout now: %s", kName, by && *by ? by : "?", on ? "equips" : "takes off",
        SpellId(spell), ChangeName(c), Describe(g_loadout).c_str());
    if (c == Change::Equipped || c == Change::TakenOff) g_dirty = true;
    if (c == Change::Equipped) SettleLocked(Spell::Count, spell, "equipped");
    return c;
}

Change Replace(Spell out, Spell in, const char* by) {
    std::lock_guard lock(g_mu);
    return ReplaceLocked(out, in, by);
}

void FollowTree(int extra, const std::vector<Spell>& notLearned, const char* why) {
    std::lock_guard lock(g_mu);
    const int before = g_settings.slots;
    g_extraSlots = extra < 0 ? 0 : extra > kMostSlots ? kMostSlots : extra;
    SlotsNow();
    int off = 0;
    for (const Spell s : notLearned) off += TakeOff(&g_loadout, s) == Change::TakenOff ? 1 : 0;
    const int dropped = Fit(&g_loadout, g_settings.slots);
    const bool again = before != g_settings.slots && RefreshLocked("the skill tree's slots changed");
    if (off || dropped || again) g_dirty = true;
    if (off || dropped || before != g_settings.slots) {
        Log("%s: the skill tree (%s): %d slot(s) now (were %d), %d no longer learned and %d past the slots taken off; "
            "the loadout: %s",
            kName, why && *why ? why : "?", g_settings.slots, before, off, dropped, Describe(g_loadout).c_str());
    }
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
    std::unique_lock lock(g_mu);
    if (!g_settingsRead || s.on != g_settings.on || s.slots != g_fileSlots) {
        const bool first = !g_settingsRead;
        g_settingsRead = true;
        g_fileSlots = s.slots;
        g_settings = s;
        SlotsNow();
        s.slots = g_settings.slots;
        if (first && !g_played) g_loadout = Default(s.slots, CastableMask(Arts()));
        const bool again = RefreshLocked("jutsu_loadout.txt changed");
        const int dropped = Fit(&g_loadout, s.slots);
        if (again || dropped) g_dirty = true;
        Log("%s: jutsu_loadout.txt %s: %s, %d slots%s; the loadout: %s (from %s)%s", kName,
            there ? "read" : "not there", s.on ? "ON (only equipped jutsu cast; the VR menu's Skills page)"
                                               : "OFF (every jutsu casts, as before the loadout)",
            s.slots, dropped ? (", " + std::to_string(dropped) + " taken off to fit").c_str() : "",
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
    if (!feed.hooked && !g_played && !g_folder.empty()) LoadForSlot("");
    if (!g_folder.empty() && feed.reads != g_handledReads) {
        g_handledReads = feed.reads;
        if (!feed.lastRead.empty()) {
            // The skill tree's record of the same save first: its Kuji is a slot the loadout needs
            // before it is fitted (its own lock, so ours is let go).
            lock.unlock();
            const skills::SlotWord word = skills::OnSlotRead(feed.lastRead);
            lock.lock();
            g_extraSlots = word.extraSlots;
            SlotsNow();
            LoadForSlot(feed.lastRead);
            int off = 0;
            for (const Spell one : word.notLearned) off += TakeOff(&g_loadout, one) == Change::TakenOff ? 1 : 0;
            if (off) {
                Log("%s: %d jutsu taken off: not learned in this save's skill tree; the loadout: %s", kName, off,
                    Describe(g_loadout).c_str());
            }
        }
    }
    if (!g_folder.empty() && feed.writes != g_handledWrites) {
        g_handledWrites = feed.writes;
        const std::string stem = liberation::SlotStem(feed.lastWritten);
        if (!stem.empty() && WriteLocked(Wide(stem), feed.lastWritten.c_str())) {
            Log("%s: saved with the game's %s: %s", kName, feed.lastWritten.c_str(), Describe(g_loadout).c_str());
            g_played = true;  // a new game's first save: the loadout is its own now
        }
        const std::string slot = feed.lastWritten;
        lock.unlock();
        skills::OnSlotWrite(slot);  // the skill tree's record of the same save
        lock.lock();
    }
    // Any other change of the equipped arts (a found secret, the tree, a first-run refresh): settled.
    if (!g_settledOnce || g_settledFor != g_loadout.equipped) SettleLocked(Spell::Count, Spell::Count, "the loadout changed");
    if (g_dirty && g_played && !g_folder.empty() && WriteLocked(kCurrent, "current")) g_dirty = false;
    std::vector<std::string> banners;
    banners.swap(g_signBanners);
    lock.unlock();
    for (const std::string& b : banners) {
        Log("jutsu signs: banner: %s", b.c_str());
        itembanner::Show(b, "");
    }
}

Gate Ask(Spell spell, const char** says) {
    if (says) *says = "";
    if (!skills::MayCast(spell)) {  // with jutsu_loadout.txt off too
        if (says) *says = "not learned yet. Skills, in the VR menu";
        Log("%s: %s REFUSED: not learned yet (the VR menu's Skills page)", kName, ShownOf(Arts(), spell).name);
        return Gate::Refused;
    }
    std::lock_guard lock(g_mu);
    const Gate g = Check(g_loadout, spell, g_settings.on);
    if (g == Gate::Refused) {
        if (says) *says = "not equipped. Skills, Loadout in the VR menu";
        Log("%s: %s REFUSED: not equipped (equip it on the VR menu's Skills page, Loadout; jutsu_loadout.txt off lets "
            "every jutsu cast); equipped: %s",
            kName, ShownOf(Arts(), spell).name, Describe(g_loadout).c_str());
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
                equipped ? "equipped in a free slot" : "every slot is taken: equip it on the Skills page, Loadout",
                Describe(g_loadout).c_str());
        }
    }
    if (isNew) itembanner::Show(std::string("Secret jutsu: ") + SpellName(spell));
}

void SetSignFile(const handsigns::Config& file, bool shipped) {
    std::lock_guard lock(g_mu);
    g_signFile = file;
    g_signFileShipped = shipped;
    g_signFileSeen = true;
    SeedLocked();
}

SignsSnap SignsNow() {
    SignsSnap s;
    std::lock_guard lock(g_mu);
    s.book = g_loadout.book;
    s.equipped = g_loadout.equipped;
    s.on = g_settings.on;
    s.played = g_played;
    return s;
}

signs::Took Recorded(Spell spell, signs::Way way, const std::string& made, std::string* say) {
    std::lock_guard lock(g_mu);
    const signs::Recorded r = signs::Record(&g_loadout.book, spell, way, made, g_loadout.equipped);
    const char* hands = HandsOf(way);
    switch (r.took) {
        case signs::Took::Kept:
        case signs::Took::Same:
            *say = std::string(hands) + ": " + signs::ChainSays(way, r.chain, signs::kMostLevels);
            break;
        case signs::Took::Reserved:
            *say = r.other == Spell::Guide ? "that first sign opens the Guide. Try another"
                                           : "that first sign is taken. Try another";
            break;
        case signs::Took::Taken:
            *say = std::string(ShownOf(Arts(), r.other).name) + " starts with that sign. Try another";
            break;
        case signs::Took::Fixed: *say = std::string("no ") + hands + " signs for it"; break;
        case signs::Took::Bad: *say = "no sign was read. Try again"; break;
    }
    if (r.took == signs::Took::Kept) g_dirty = true;
    Log("jutsu signs: recorded %s's %s chain \"%s\" (made: %s): %s%s%s; its chains now: clap %s, seal %s", SpellId(spell),
        signs::WayId(way), r.chain.c_str(), made.c_str(), signs::TookName(r.took), r.other != Spell::Count ? ", " : "",
        r.other == Spell::Count ? "" : r.took == signs::Took::Reserved ? "reserved" : SpellId(r.other),
        signs::ChainOf(g_loadout.book, spell, signs::Way::Clap).c_str(),
        signs::ChainOf(g_loadout.book, spell, signs::Way::Seal).c_str());
    return r.took;
}

void ResetSigns(Spell spell) {
    std::lock_guard lock(g_mu);
    if (!signs::Editable(spell)) return;
    for (int w = 0; w < signs::kWays; ++w) g_loadout.book.own[static_cast<int>(spell)][w].clear();
    g_dirty = true;
    Log("jutsu signs: %s's chains back to the shipped ones: clap %s, seal %s", SpellId(spell),
        signs::ChainOf(g_loadout.book, spell, signs::Way::Clap).c_str(),
        signs::ChainOf(g_loadout.book, spell, signs::Way::Seal).c_str());
    SettleLocked(Spell::Count, spell, "reset");
}

}  // namespace tsv::jutsu::loadout
