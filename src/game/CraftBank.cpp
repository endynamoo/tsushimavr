#include "game/CraftBank.h"

#include <windows.h>

#include <atomic>
#include <cstring>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>

#include "common/Log.h"
#include "core/SigScan.h"
#include "core/SwitchFiles.h"
#include "feature/Feature.h"
#include "game/AnimalKind.h"
#include "game/EquipmentGame.h"
#include "game/GearGame.h"
#include "game/GadgetCounts.h"
#include "game/ModSaveGame.h"
#include "game/OccupationGame.h"
#include "game/ProbeAsk.h"
#include "game/SaveBackup.h"
#include "game/SmokeAtPoint.h"
#include "xr/DebugPanelLayer.h"

// The craft bank's game side and its probe (CraftBank.h, docs/MACRO-PROBES.md). The probe acts only
// on the word `probe` coming into economy.txt while the game runs (ProbeAsk.h), once each time:
//   1. the save folder is copied (SaveBackup.h); no copy, no probe;
//   2. what will be owed is written to tsushimavr_craft_probe.ini, so a crash leaves a record;
//   3. 10 Supplies and 10 of a material are added through the game's function, read back, logged;
//   4. it waits for the player to load the save the game then writes, and reads the counts again;
//   5. exactly what was added is taken back the same way (or after kHoldMs with no load, or when
//      the word is taken out, or on `probe_undo`).
// Item counts are never written straight into memory.
namespace tsv::craftbank {
namespace {

constexpr const char* kTag = "craft probe";
constexpr const wchar_t* kSwitch = L"economy.txt";  // registered by the economy's wiring, not here
constexpr const wchar_t* kOwedFile = L"tsushimavr_craft_probe.ini";
constexpr uint64_t kHoldMs = 10 * 60 * 1000;  // no load this long: put back
constexpr uint64_t kSettleMs = 5000;          // play after a load before the counts are read
constexpr uint64_t kBackupMostMs = 60000;     // the backup's own retries take about 10 s
constexpr uint64_t kWriteMostMs = 10000;      // the owed file's write (the control thread's)
// The horse's count of a kind: the bank's +0x114 + kind*4, 0x10C past the player's own (+8)
// [static: +0x8E2729 and the setter +0x52CB00].
constexpr uintptr_t kHorseFromCount = 0x10C;

using AdjustFn = void(__fastcall*)(uintptr_t hero, int kind, int delta, uint64_t reason, bool flag, bool spill);

// Set once at install.
uintptr_t g_base = 0;
uint32_t g_adjustAt = 0;
gadgetcounts::Path g_counts;
std::atomic<bool> g_ready{false}, g_broken{false};

// The control thread to the game's.
std::atomic<uint32_t> g_asks{0};        // `probe` came in
std::atomic<uint32_t> g_undoAsks{0};    // `probe_undo` came in, or `probe` was taken out while it holds
std::atomic<uint32_t> g_forgetAsks{0};  // `probe_forget` came in
std::atomic<bool> g_busy{false};        // a probe runs (the game's thread sets it)

std::mutex g_fileMu;
std::string g_owedWant;                  // the owed file's text to write; empty: remove it (g_fileMu)
uint32_t g_owedVersion = 0;              // (g_fileMu)
std::vector<Owed> g_owedAtStart;         // read at the first look (g_fileMu)
std::atomic<uint32_t> g_owedWritten{0};  // the version on the disk
std::atomic<uint32_t> g_owedFailed{0};   // the version that could not be written
std::atomic<bool> g_owedRead{false};

bool Peek(uintptr_t from, void* to, size_t size) {
    if (from < 0x10000) return false;
    __try {
        std::memcpy(to, reinterpret_cast<const void*>(from), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

template <typename T>
T Get(uintptr_t from, T fallback) {
    T v{};
    return Peek(from, &v, sizeof(v)) ? v : fallback;
}

// The local hero, only if it is one (the adjust reads far into it).
uintptr_t Hero() {
    const uintptr_t jin = occupation::JinNow();
    return jin && g_base && Get<uintptr_t>(jin, 0) == g_base + animal::kHeroVtable ? jin : 0;
}

bool CallAdjust(uintptr_t hero, int kind, int delta) {
    __try {
        reinterpret_cast<AdjustFn>(g_base + g_adjustAt)(hero, kind, delta, 0, false, false);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool TextOf(uint32_t* begin, uint32_t* size) {
    IMAGE_DOS_HEADER dos{};
    IMAGE_NT_HEADERS64 nt{};
    if (!Peek(g_base, &dos, sizeof(dos)) || dos.e_magic != IMAGE_DOS_SIGNATURE) return false;
    const uintptr_t at = g_base + static_cast<uint32_t>(dos.e_lfanew);
    if (!Peek(at, &nt, sizeof(nt)) || nt.Signature != IMAGE_NT_SIGNATURE) return false;
    const uintptr_t sections = at + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) + nt.FileHeader.SizeOfOptionalHeader;
    for (int i = 0; i < nt.FileHeader.NumberOfSections; ++i) {
        IMAGE_SECTION_HEADER s{};
        if (!Peek(sections + static_cast<uintptr_t>(i) * sizeof(s), &s, sizeof(s))) return false;
        if (std::memcmp(s.Name, ".text", 6) == 0) {
            *begin = s.VirtualAddress;
            *size = s.Misc.VirtualSize;
            return true;
        }
    }
    return false;
}

// The adjust and the counts' path, each at its place on the pinned build, else by its signature.
void Install(uintptr_t base) {
    g_base = base;
    uint32_t begin = 0, size = 0;
    if (!base || !TextOf(&begin, &size)) {
        Log("craft bank: NOT ready (the game's .text not read)");
        return;
    }
    const auto fetch = [&](uint32_t rva, size_t n) -> const uint8_t* {
        if (rva < begin || static_cast<uint64_t>(rva) + n > static_cast<uint64_t>(begin) + size) return nullptr;
        return reinterpret_cast<const uint8_t*>(base + rva);
    };
    const auto once = [&](const char* pattern) -> uint32_t {
        sigs::Pattern p;
        size_t at[2] = {};
        if (!sigs::Parse(pattern, p)) return 0;
        const size_t n = sigs::FindAll(reinterpret_cast<const uint8_t*>(base + begin), size, p, at, 2);
        return n == 1 ? begin + static_cast<uint32_t>(at[0]) : 0;
    };
    const char* adjustHow = "at its place";
    uint32_t adjust = smokeatpoint::kCraftAdjust;
    if (!gadgetcounts::Matches(fetch(adjust, smokeatpoint::kCraftAdjustSize), smokeatpoint::kCraftAdjustPattern,
                               smokeatpoint::kCraftAdjustSize)) {
        adjustHow = "by its signature";
        adjust = once(smokeatpoint::kCraftAdjustPattern);
    }
    const char* countHow = "at its place";
    if (!gadgetcounts::Follow(gadgetcounts::kCountGet, fetch, g_counts)) {
        countHow = "by its signature";
        if (const uint32_t at = once(gadgetcounts::kCountGetPattern)) gadgetcounts::Follow(at, fetch, g_counts);
    }
    g_adjustAt = adjust;
    g_ready.store(adjust && g_counts.found, std::memory_order_release);
    Log("craft bank: %s: the game's craft adjust %s +0x%X (%s), the count getter's path %s +0x%X (%s); %s",
        g_ready.load() ? "ready" : "NOT ready, nothing is given or taken", adjust ? "found" : "NOT found",
        adjust ? adjust : smokeatpoint::kCraftAdjust, adjustHow, g_counts.found ? "found" : "NOT found",
        g_counts.found ? g_counts.countGet : gadgetcounts::kCountGet, countHow,
        kProven ? "the economy may use it" : "not proven in the headset yet: only economy.txt `probe` uses it");
}

bool ReadFor(uintptr_t hero, int kind, Reading* out) {
    *out = Reading{};
    if (!g_ready.load(std::memory_order_acquire) || !hero || kind < 0 || kind >= kKinds) return false;
    uint8_t slot = 0;
    if (!Peek(g_base + g_counts.slotByte, &slot, 1)) return false;
    const uintptr_t at = g_base + gadgetcounts::CountAt(g_counts, slot, kind);
    int32_t count = -1, horse = -1, most = -1;
    const bool countRead = Peek(at, &count, 4), horseRead = Peek(at + kHorseFromCount, &horse, 4);
    out->count = gadgetcounts::Sane(countRead, count);
    out->horse = gadgetcounts::Sane(horseRead, horse);
    // The most may be a very large number for money: any that is not negative is one.
    if (Peek(hero + gadgetcounts::kHeroMost + static_cast<uintptr_t>(kind) * 4, &most, 4) && most >= 0) out->most = most;
    return out->count >= 0;
}

Result Move(uintptr_t hero, int kind, int delta, bool first) {
    Result r;
    if (!g_ready.load(std::memory_order_acquire)) {
        r.why = "the game's code was not found";
        return r;
    }
    if (g_broken.load(std::memory_order_relaxed)) {
        r.why = "the game's function faulted before: not called again";
        return r;
    }
    if (!hero) {
        r.why = "no hero in the world";
        return r;
    }
    Reading was;
    ReadFor(hero, kind, &was);
    r.before = r.after = was.count;
    const Why w = Plan(kind, delta, was, first);
    if (w != Why::Ok) {
        r.why = WhyText(w);
        return r;
    }
    if (!CallAdjust(hero, kind, delta)) {
        g_broken.store(true, std::memory_order_relaxed);
        Log("craft bank: the game's adjust FAULTED for %s %+d: never called again this run", gameinv::CraftName(kind), delta);
    }
    Reading now;
    ReadFor(hero, kind, &now);
    r.after = now.count;
    r.moved = now.count >= 0 ? now.count - was.count : 0;
    const Outcome o = Verify(was.count, delta, now.count);
    r.ok = o == Outcome::Took && !g_broken.load(std::memory_order_relaxed);
    r.why = OutcomeText(o);
    return r;
}

// --- The probe, on the game's thread ---------------------------------------------------------------

enum class Step : uint8_t { Idle, Backup, Record, Hold, Loaded };

Step g_step = Step::Idle;
uint64_t g_since = 0;
uint32_t g_asksSeen = 0, g_undoSeen = 0, g_forgetSeen = 0;
savebackup::Job g_backup;
std::vector<int> g_picks;       // the kinds that will be added
std::vector<Owed> g_owed;       // what was added and not yet put back
uint32_t g_recordVersion = 0;
uintptr_t g_heroAtAdd = 0;
uint32_t g_readsAtAdd = 0, g_writesAtAdd = 0;
bool g_saidSaved = false;
bool g_heroGone = false;        // there was no hero for a moment since the add: the world went
uint64_t g_playSince = 0;
bool g_survived = false, g_loadSeen = false;
bool g_saidOwed = false;
uint64_t g_undoneAt = 0;        // everything went back then; waiting for the game's save (0: not)
uint32_t g_writesAtUndo = 0;

void Banner(const std::string& text) { xr::debugpanellayer::ShowBanner(text, 6000, 0.0f, -12.0f); }

uint32_t WantOwed(const std::string& text) {
    std::lock_guard lock(g_fileMu);
    g_owedWant = text;
    return ++g_owedVersion;
}

void To(Step s, uint64_t now) {
    g_step = s;
    g_since = now;
    g_busy.store(s != Step::Idle, std::memory_order_relaxed);
}

void LogReading(const char* when, int kind, const Reading& r) {
    Log("%s: %s: %s (kind %d): count %d, the most %d, the horse's %d", kTag, when, gameinv::CraftName(kind), kind, r.count,
        r.most, r.horse);
}

// Which kinds, from the counts now. Empty: nothing can be probed (said why).
void Choose(uintptr_t hero) {
    g_picks.clear();
    static Reading all[kKinds];
    for (int k = 0; k < kKinds; ++k) ReadFor(hero, k, &all[k]);
    LogReading("before", kSupplies, all[kSupplies]);
    const Why s = Plan(kSupplies, kProbeAdd, all[kSupplies], false);
    if (s == Why::Ok) {
        g_picks.push_back(kSupplies);
    } else {
        Log("%s: Supplies left alone: %s", kTag, WhyText(s));
    }
    LogReading("before", kSteel, all[kSteel]);
    const int second = SecondKind(all);
    if (second != kSteel) {
        Log("%s: Steel left alone: %s", kTag, WhyText(Plan(kSteel, kProbeAdd, all[kSteel], false)));
        if (second >= 0) LogReading("in Steel's place", second, all[second]);
    }
    if (second >= 0) g_picks.push_back(second);
}

void Add(uintptr_t hero, uint64_t now) {
    const equipment::SlotFeed feed = equipment::SlotFeedNow();
    std::string banner;
    g_owed.clear();
    for (const int kind : g_picks) {
        const Result r = Move(hero, kind, kProbeAdd, false);
        Log("%s: %s %d -> %d (asked +%d of the game's own adjust): %s; look at the HUD's counter now", kTag,
            gameinv::CraftName(kind), r.before, r.after, kProbeAdd, r.why);
        if (r.moved > 0) {
            g_owed.push_back({kind, r.moved, r.before});
            banner += std::string(banner.empty() ? "Probe: " : ", ") + gameinv::CraftName(kind) + " " +
                      std::to_string(r.before) + " to " + std::to_string(r.after);
        } else if (r.moved < 0) {
            Log("%s: %s WENT DOWN by %d: not put back by the mod; the backup is %ls", kTag, gameinv::CraftName(kind), -r.moved,
                g_backup.Folder().c_str());
        }
    }
    // The record now says what really moved, not what was planned.
    WantOwed(g_owed.empty() ? std::string() : OwedText(g_owed));
    if (g_owed.empty()) {
        Log("%s: RESULT: nothing was added, nothing to put back: the economy keeps to its own ledger", kTag);
        Banner("Probe: the game took nothing");
        To(Step::Idle, now);
        return;
    }
    Banner(banner);
    g_heroAtAdd = hero;
    g_readsAtAdd = feed.reads;
    g_writesAtAdd = feed.writes;
    g_saidSaved = false;
    g_heroGone = false;
    g_survived = false;
    g_loadSeen = false;
    Log("%s: holding: the game autosaves after this by itself; load that save when the next line says it is written. "
        "With no load in %llu min, or with `probe` taken out of economy.txt, it is put back",
        kTag, static_cast<unsigned long long>(kHoldMs / 60000));
    To(Step::Hold, now);
}

// Puts back what is owed, as far as the counts allow (CraftBank.h TakeBack).
void PutBack(uintptr_t hero, uint64_t now, const char* why, bool asked) {
    std::vector<Owed> left;
    int back = 0;
    for (const Owed& o : g_owed) {
        Reading r;
        ReadFor(hero, o.kind, &r);
        const int take = r.count >= 0 ? TakeBack(o, r.count, asked) : 0;
        if (take <= 0) {
            Log("%s: %s NOT taken back: %d now, %d before the probe, %d added: %s", kTag, gameinv::CraftName(o.kind), r.count,
                o.before, o.added, r.count < 0 ? "the count could not be read" : FoundText(Judge(o, r.count)));
            left.push_back(o);
            continue;
        }
        const Result x = Move(hero, o.kind, -take, true);
        Log("%s: %s %d -> %d (asked -%d, %s): %s; it was %d before the probe", kTag, gameinv::CraftName(o.kind), x.before,
            x.after, take, why, x.why, o.before);
        if (x.moved < 0) back += -x.moved;
        if (x.moved > -take) left.push_back({o.kind, take + x.moved, o.before});
    }
    const bool all = left.empty();
    g_owed = left;
    WantOwed(all ? std::string() : OwedText(left));
    Log("%s: RESULT: the game's adjust takes back: %s; the numbers after a save and load: %s; put back: %s", kTag,
        back > 0 ? "YES" : "no",
        g_survived ? "KEPT" : g_loadSeen ? "NOT kept, or another save was loaded" : "not tried (no load)",
        all ? "all of it" : "NOT all (see above)");
    if (!all) {
        Log("%s: what is still owed is in tsushimavr_craft_probe.ini. Load the save that holds it and write `probe_undo` in "
            "economy.txt, or, if no save holds it, `probe_forget`. The backup from before: %ls",
            kTag, g_backup.Folder().empty() ? L"(made by an earlier run, see its log)" : g_backup.Folder().c_str());
    }
    Banner(!all ? "Probe: NOT all put back, see the log"
                : g_survived ? "Probe done: kept by the save, put back" : "Probe done: put back");
    g_undoneAt = all ? now : 0;
    g_writesAtUndo = equipment::SlotFeedNow().writes;
    To(Step::Idle, now);
}

void Begin(uint64_t now) {
    if (!g_owed.empty()) {
        Log("%s: NOT started: the last probe's items are still owed: `probe_undo` or `probe_forget` first "
            "(docs/MACRO-PROBES.md)",
            kTag);
        Banner("Probe: the last one is still owed");
        return;
    }
    if (!g_ready.load(std::memory_order_acquire) || g_broken.load()) {
        Log("%s: NOT started: the game's code is not as expected in this build: nothing was done", kTag);
        Banner("Probe: not possible in this build");
        return;
    }
    Log("%s: asked (economy.txt `probe`): first a copy of the save folder", kTag);
    Banner("Probe: copying the save first");
    g_backup.Reset();
    To(Step::Backup, now);
}

void Stop(uint64_t now, const char* why) {
    Log("%s: STOPPED before anything was changed: %s", kTag, why);
    Banner("Probe: stopped, nothing changed");
    To(Step::Idle, now);
}

void StepBackup(uintptr_t hero, uint64_t now, bool undoAsked) {
    const std::wstring player = modsave::PlayerFolder();
    const int done = player.empty() ? 0
                                    : g_backup.Step(true, modsave::SavesBase(), player, now, kTag,
                                                    [](const std::string& line) { Log("%s", line.c_str()); });
    if (undoAsked) return Stop(now, "asked to");
    if (done < 0 || (done == 0 && now - g_since > kBackupMostMs)) {
        return Stop(now, player.empty() ? "the player's save folder is not known" : "the save folder could NOT be copied");
    }
    if (done == 0) return;
    Log("%s: the save folder is copied to %ls", kTag, g_backup.Folder().c_str());
    Choose(hero);
    if (g_picks.empty()) {
        return Stop(now, "no kind can be added and put back exactly: pick up some Supplies and ask again");
    }
    std::vector<Owed> plan;
    for (const int kind : g_picks) {
        Reading r;
        ReadFor(hero, kind, &r);
        plan.push_back({kind, kProbeAdd, r.count});
    }
    g_recordVersion = WantOwed(OwedText(plan));
    To(Step::Record, now);
}

void StepHold(uintptr_t hero, uint64_t now, bool undoAsked) {
    if (undoAsked) return PutBack(hero, now, "asked to stop", true);
    const equipment::SlotFeed feed = equipment::SlotFeedNow();
    if (!g_saidSaved && feed.writes != g_writesAtAdd) {
        g_saidSaved = true;
        Log("%s: the game wrote %s, %.1f s after the items came: load it now", kTag, feed.lastWritten.c_str(),
            static_cast<double>(now - g_since) / 1000.0);
        Banner("Probe: saved. Now load the newest save");
    }
    // A load: the hero went or is another (each load makes a new one), and a slot was read. The read
    // alone is no load (the menu's list may read slots), and would call the counts "kept" for nothing.
    const bool world = g_heroGone || hero != g_heroAtAdd;
    const bool loaded = world && (!feed.hooked || feed.reads != g_readsAtAdd);
    if (loaded) {
        Log("%s: a load seen (%s): the counts are read after %.0f s of play", kTag,
            feed.lastRead.empty() ? "its slot not known" : feed.lastRead.c_str(), static_cast<double>(kSettleMs) / 1000.0);
        To(Step::Loaded, now);
    } else if (now - g_since > kHoldMs) {
        PutBack(hero, now, "no load came", true);
    }
}

void StepLoaded(uintptr_t hero, uint64_t now, bool undoAsked) {
    if (now - g_playSince < kSettleMs || now - g_since < kSettleMs) return;
    g_loadSeen = true;
    g_survived = true;
    for (const Owed& o : g_owed) {
        Reading r;
        ReadFor(hero, o.kind, &r);
        const Found f = Judge(o, r.count);
        Log("%s: after the load %s reads %d (%d + %d expected): %s", kTag, gameinv::CraftName(o.kind), r.count, o.before,
            o.added, FoundText(f));
        g_survived = g_survived && (f == Found::Exact || f == Found::Gained);
    }
    PutBack(hero, now, "after the load", undoAsked);
}

// The game's own save after the items went back, said once.
void WatchLastSave(uint64_t now) {
    const equipment::SlotFeed feed = equipment::SlotFeedNow();
    if (feed.writes != g_writesAtUndo) {
        Log("%s: the game wrote %s after the items went back: that save is as it was before the probe", kTag,
            feed.lastWritten.c_str());
        g_undoneAt = 0;
    } else if (now - g_undoneAt > 120000) {
        Log("%s: no save by the game in 2 min since the items went back: save once from the pause menu", kTag);
        g_undoneAt = 0;
    }
}

void NoteImage(bool gameplay, bool menu) {
    const uint64_t now = GetTickCount64();
    // What the last run left owed, once.
    if (!g_saidOwed && g_owedRead.load(std::memory_order_acquire)) {
        g_saidOwed = true;
        {
            std::lock_guard lock(g_fileMu);
            g_owed = g_owedAtStart;
        }
        for (const Owed& o : g_owed) {
            Log("%s: OWED from the last run: up to %d %s (it was %d before): the game closed before they were put back. Load "
                "that save and write `probe_undo` in economy.txt",
                kTag, o.added, gameinv::CraftName(o.kind), o.before);
        }
    }
    const uint32_t asks = g_asks.load(std::memory_order_relaxed), undo = g_undoAsks.load(std::memory_order_relaxed),
                   forget = g_forgetAsks.load(std::memory_order_relaxed);
    if (g_step == Step::Idle && asks == g_asksSeen && undo == g_undoSeen && forget == g_forgetSeen && !g_undoneAt) return;

    const uintptr_t hero = Hero();
    const bool play = gameplay && !menu && hero;
    if (play) {
        if (!g_playSince) g_playSince = now;
    } else {
        g_playSince = 0;
    }
    if (!hero) g_heroGone = true;
    if (g_undoneAt) WatchLastSave(now);
    if (!play) return;  // every step below needs the hero in play

    const bool undoAsked = undo != g_undoSeen;
    const bool asked = asks != g_asksSeen;
    const bool forgetAsked = forget != g_forgetSeen;
    g_undoSeen = undo;
    g_asksSeen = asks;  // an ask while one runs is not kept for later
    g_forgetSeen = forget;
    switch (g_step) {
        case Step::Idle:
            if (forgetAsked && !g_owed.empty()) {
                Log("%s: `probe_forget`: the record of %zu owed item(s) is dropped; no count is changed", kTag, g_owed.size());
                g_owed.clear();
                WantOwed(std::string());
            }
            if (undoAsked && g_owed.empty()) Log("%s: `probe_undo`: nothing is owed", kTag);
            if (undoAsked && !g_owed.empty()) PutBack(hero, now, "economy.txt `probe_undo`", true);
            if (asked) Begin(now);
            break;
        case Step::Backup: StepBackup(hero, now, undoAsked); break;
        case Step::Record:
            if (g_owedWritten.load() >= g_recordVersion && !undoAsked) {
                Add(hero, now);
            } else if (undoAsked || g_owedFailed.load() >= g_recordVersion || now - g_since > kWriteMostMs) {
                WantOwed(std::string());
                Stop(now, undoAsked ? "asked to" : "tsushimavr_craft_probe.ini could not be written");
            }
            break;
        case Step::Hold: StepHold(hero, now, undoAsked); break;
        case Step::Loaded: StepLoaded(hero, now, undoAsked); break;
    }
}

// --- The control thread --------------------------------------------------------------------------------

probeask::Latch g_probeWord, g_undoWord, g_forgetWord;
bool g_firstLook = true;

void WriteOwed(const std::wstring& dir) {
    std::string text;
    uint32_t version = 0;
    {
        std::lock_guard lock(g_fileMu);
        text = g_owedWant;
        version = g_owedVersion;
    }
    if (version == g_owedWritten.load() || version == g_owedFailed.load()) return;
    const std::wstring path = dir + kOwedFile;
    bool ok = true;
    if (text.empty()) {
        ok = DeleteFileW(path.c_str()) != 0 || GetLastError() == ERROR_FILE_NOT_FOUND;
    } else {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out << text;
        out.flush();
        ok = static_cast<bool>(out);
    }
    (ok ? g_owedWritten : g_owedFailed).store(version);
    if (!ok) Log("%s: %ls could NOT be %s", kTag, path.c_str(), text.empty() ? "removed" : "written");
}

void ReadSwitch(const std::wstring& dir) {
    if (g_firstLook) {
        g_firstLook = false;
        bool there = false;
        const std::string owed = switches::ReadFile(dir + kOwedFile, &there);
        {
            std::lock_guard lock(g_fileMu);
            g_owedAtStart = ParseOwed(owed);
        }
        g_owedRead.store(true, std::memory_order_release);
    }
    WriteOwed(dir);
    // economy.txt is the economy's file (its other words are read by its own wiring); here only the
    // three words that start with `probe`.
    const std::string text = switches::SwitchText(dir, kSwitch);
    using Said = probeask::Latch::Said;
    const Said said = g_probeWord.See(probeask::Has(text, "probe"));
    if (said == Said::Asked) g_asks.fetch_add(1, std::memory_order_relaxed);
    if (said == Said::TakenOut && g_busy.load(std::memory_order_relaxed)) g_undoAsks.fetch_add(1, std::memory_order_relaxed);
    if (said == Said::StaleAtStart) {
        Log("%s: economy.txt had the word `probe` when the game started: not an ask. Take it out, save, put it back", kTag);
    }
    if (g_undoWord.See(probeask::Has(text, "probe_undo")) == Said::Asked) g_undoAsks.fetch_add(1, std::memory_order_relaxed);
    if (g_forgetWord.See(probeask::Has(text, "probe_forget")) == Said::Asked) {
        g_forgetAsks.fetch_add(1, std::memory_order_relaxed);
    }
}

// --- The forge's bank (GearGame.h ForgeBank): the smith and the villages pay with the game's own items -----------

bool BankRead(forge::Purse* out) {
    const uintptr_t hero = Hero();
    if (!hero || !g_ready.load(std::memory_order_acquire)) return false;
    for (int m = 0; m < gear::kMaterials; ++m) {
        Reading r;
        ReadFor(hero, gear::CraftKindOf(static_cast<gear::Material>(m)), &r);
        if (r.count < 0) return false;
        out->have[m] = r.count;
    }
    return true;
}

bool BankTrade(const forge::Cost& cost, int sign) {
    static_assert(gear::kMaterials <= kMostTrade);
    TradeItem items[gear::kMaterials];
    int n = 0;
    for (int m = 0; m < gear::kMaterials; ++m) {
        if (cost.n[m] > 0) items[n++] = {gear::CraftKindOf(static_cast<gear::Material>(m)), sign * cost.n[m]};
    }
    if (n == 0) return true;
    const uintptr_t hero = Hero();
    const TradeResult r = Trade(
        items, n, [&](int kind, Reading* out) { ReadFor(hero, kind, out); },
        [&](int kind, int delta, int* part, const char** why) {
            const Result moved = Move(hero, kind, delta, true);
            *part = moved.ok ? 0 : moved.moved;
            *why = moved.why;
            Log("craft bank: %s %+d: %d -> %d, %s", gameinv::CraftName(kind), delta, moved.before, moved.after, moved.why);
            return moved.ok;
        });
    if (!r.ok) {
        Log("craft bank: a %s of %d kind(s) did NOT happen: %s: %s; %d put back, %d could not be", sign > 0 ? "gift" : "payment",
            n, r.kind >= 0 ? gameinv::CraftName(r.kind) : "?", r.why, r.moved, r.stuck);
    }
    return r.ok;
}
bool BankPay(const forge::Cost& cost) { return BankTrade(cost, -1); }
bool BankGive(const forge::Cost& cost) { return BankTrade(cost, +1); }

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "craftbank"; }
    bool Install(const feature::InstallCtx& c) override {
        craftbank::Install(c.base);
        if (kProven && g_ready.load(std::memory_order_acquire)) {
            gear::ForgeBank bank;
            bank.name = "the game's own materials";
            bank.read = &BankRead;
            bank.pay = &BankPay;
            bank.give = &BankGive;
            bank.inGameSave = true;
            gear::SetForgeBank(bank);
        }
        return true;
    }
    void ReadSwitch(const feature::SwitchView& v) override {
        craftbank::ReadSwitch(v.Dir());
    }
    void OnImage(const feature::ImageCtx& c) override {
        craftbank::NoteImage(c.gameplay, c.menu);
    }
};
TableRowFeature g_tableRow;

}  // namespace

bool Ready(const char** why) {
    const bool ok = g_ready.load(std::memory_order_acquire) && !g_broken.load(std::memory_order_relaxed);
    if (why) *why = ok ? "" : g_broken.load() ? "the game's function faulted" : "the game's code was not found";
    return ok;
}

bool Read(int kind, Reading* out) { return out && ReadFor(Hero(), kind, out); }

Result Adjust(int kind, int delta) {
    if (!kProven) {
        Result r;
        r.why = "the craft bank is not proven yet (docs/MACRO-PROBES.md): the ledger is used";
        return r;
    }
    return Move(Hero(), kind, delta, true);
}

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::craftbank
