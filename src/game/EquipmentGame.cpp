#include "game/EquipmentGame.h"

#include <windows.h>
#include <intrin.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <vector>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "feature/Feature.h"
#include "game/ModSaveGame.h"

namespace tsv::equipment {
namespace {

// --- NxSave's slots (docs/EQUIPMENT-PERSISTENCE.md 1; static, build v1053.9.1110.1020) -----------
//
// NxSave's vtable +0x1118A80: slot 9 Write(this, const char* name, const void* data, uint64 size)
// at +0x473F90 ("Trying to write save data but save system is not active"; a temp file, then the
// atomic move +0x473860; 0 on success), slot 10 Read(this, const char* name, void* buffer, uint64
// size, uint64* read) at +0x4731E0 (the whole file or an error, +0x473B10; 0 on success). Both
// take the slot's name (auto.sav, backup_00.sav, manual_0001.sav, user.sav: +0x531060).
constexpr uintptr_t kVtable = 0x1118A80;
constexpr uintptr_t kWrite = 0x473F90;
constexpr uintptr_t kRead = 0x4731E0;
// push rbp .. r15; lea rbp, [rsp-0x1F]; sub rsp, 0xC8; mov rax, [rip+...] (the cookie)
constexpr uint8_t kWriteCode[] = {0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57,
                                  0x48, 0x8D, 0x6C, 0x24, 0xE1, 0x48, 0x81, 0xEC, 0xC8, 0x00, 0x00, 0x00,
                                  0x48, 0x8B, 0x05, 0x70, 0x93, 0x52, 0x01};
// push rbp, rbx, rsi, rdi, r12, r14, r15; lea rbp, [rsp-0x1F]; sub rsp, 0xB0; mov rax, [rip+...]
constexpr uint8_t kReadCode[] = {0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41, 0x56, 0x41, 0x57, 0x48,
                                 0x8D, 0x6C, 0x24, 0xE1, 0x48, 0x81, 0xEC, 0xB0, 0x00, 0x00, 0x00,
                                 0x48, 0x8B, 0x05, 0x22, 0xA1, 0x52, 0x01};
constexpr uint64_t kMostSave = 256ull << 20;  // a save bigger than this is not hashed
constexpr uint64_t kApplyAfterMs = 3000;      // into play after the read (after the load's give-back)
constexpr uint64_t kStaleReadMs = 10 * 60 * 1000;  // a read older than this is not a load
constexpr float kSameSaveCm = 30000.0f;       // Jin within 300 m of where the record has him

uintptr_t g_base = 0;
safetyhook::InlineHook g_writeHook;
safetyhook::InlineHook g_readHook;

// --- Who asks the game for an autosave (2026-12-15, fix/fortress-smoke) ----------------------------
// The owner saw auto.sav written every 2 to 5 s for 80 s (13:35:12 to 13:36:29, the world map
// open). The game's autosave request is +0x525AB0(flow, reason bits dl, flag r8b) [static, capstone,
// build v1053.9.1110.1020]: AutoSaveGameState's native (+0xD08F40 -> +0x987250 -> +0x525AA0, flag
// 1) and ~50 callers in the flow's own code (+0x518xxx..+0x530xxx) and four others (+0x6C5AD3,
// +0x6CA4F1, +0x7EFB65, +0xB5EA1B) reach it; it ORs the reason into the queued request of kind 0
// (+0x523630) when the flow allows saves (+0x91318). Hooked read only: each request's caller (its
// return address) is noted, and every save line says which callers asked since the last one, so the
// next burst names its trigger.
constexpr uintptr_t kSaveRequest = 0x525AB0;
// mov [rsp+8], rbx; mov [rsp+0x10], rsi; push rdi; sub rsp, 0x20; movzx esi, r8b; movzx edi, dl
constexpr uint8_t kSaveRequestCode[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48,
                                        0x83, 0xEC, 0x20, 0x41, 0x0F, 0xB6, 0xF0, 0x0F, 0xB6, 0xFA};
safetyhook::InlineHook g_requestHook;
struct Asker {
    uint32_t rva = 0;  // the caller's return address in the image (0: not in it)
    uint8_t why = 0;   // the reason bits
    uint8_t flag = 0;
    uint32_t count = 0;
    uint64_t last = 0;
};
constexpr int kMostAskers = 8;
std::mutex g_askMutex;
Asker g_askers[kMostAskers];  // since the last save
uint32_t g_askOthers = 0;     // more distinct callers than kMostAskers
uint32_t g_askTotal = 0;      // all requests (the session)
uint64_t g_lastSaveTick = 0;

uint64_t OnSaveRequest(uintptr_t flow, uint32_t why, uint32_t flag) {
    const uintptr_t ret = reinterpret_cast<uintptr_t>(_ReturnAddress());
    const uint32_t rva = ret > g_base && ret - g_base < 0x8000000 ? static_cast<uint32_t>(ret - g_base) : 0;
    {
        std::lock_guard lock(g_askMutex);
        ++g_askTotal;
        int free = -1, i = 0;
        for (; i < kMostAskers; ++i) {
            if (g_askers[i].count && g_askers[i].rva == rva && g_askers[i].why == static_cast<uint8_t>(why)) break;
            if (!g_askers[i].count && free < 0) free = i;
        }
        if (i == kMostAskers) i = free;
        if (i >= 0) {
            Asker& a = g_askers[i];
            if (!a.count) a = Asker{rva, static_cast<uint8_t>(why), static_cast<uint8_t>(flag), 0, 0};
            ++a.count;
            a.last = GetTickCount64();
        } else {
            ++g_askOthers;
        }
    }
    return g_requestHook.call<uint64_t>(flow, why, flag);
}

// The callers that asked since the last save (and empties the list): for the save's log line.
std::string TakeAskers() {
    std::lock_guard lock(g_askMutex);
    const uint64_t now = GetTickCount64();
    std::string out;
    int n = 0;
    for (Asker& a : g_askers) {
        if (!a.count) continue;
        char b[112];
        std::snprintf(b, sizeof(b), "%s+0x%X (reason 0x%02X%s) x%u, %llu ms before", n ? ", " : "", a.rva, a.why,
                      a.flag ? ", native" : "", a.count, static_cast<unsigned long long>(now - a.last));
        out += b;
        ++n;
        a = Asker{};
    }
    if (g_askOthers) out += ", and " + std::to_string(g_askOthers) + " more";
    g_askOthers = 0;
    const uint64_t since = g_lastSaveTick ? now - g_lastSaveTick : 0;
    g_lastSaveTick = now;
    char head[96];
    std::snprintf(head, sizeof(head), "%llu ms after the last; ", static_cast<unsigned long long>(since));
    if (!g_requestHook) return std::string(head) + "who asked not known (the request hook is not in)";
    return std::string(head) + (n ? "asked by " + out : "NO autosave request seen since the last save (another path)");
}

std::mutex g_mutex;  // everything below
std::wstring g_dir;
Config g_cfg;
bool g_cfgRead = false;
Snapshot g_seen;
uint64_t g_seenTick = 0;
SlotIndex g_index;
bool g_indexRead = false;
int g_savesSincePrune = 0;
uint64_t g_lastLive = 0;
std::string g_lastLiveText;

// A read's plan, waiting for play.
struct Pending {
    bool has = false;
    Plan plan;
    uint64_t tick = 0;
    std::string slot;
    uint64_t key = 0;
    bool jinKnown = false;
    float jin[3] = {};
    std::vector<Count> counts;
    uintptr_t jinAtRead = 0;   // Jin's object when it was read (a load makes a new one, or none)
    uint32_t loadsAtRead = 0;  // the load signals so far (CameraProbe's give-backs)
    bool waitSaid = false;
};
Pending g_pending;
uintptr_t g_lastJin = 0;     // the last Frame's
uint32_t g_lastLoads = 0;

// The plan in force: Jin's own things in the world not yet back, the carried ones, the next id.
struct Active {
    std::vector<Instance> world;
    std::vector<Instance> carried;
    uint64_t next = 5;
    std::vector<uint64_t> nearSaid;  // ids whose "lies N m away" was said this load
    std::vector<uint64_t> asked;     // ids whose put-back was asked
};
Active g_active;

// The put-back asked of DriveTanto (one at a time).
struct Ask {
    bool has = false;
    std::string kind;
    PutBack put;
};
Ask g_ask;

std::atomic<int> g_mode{static_cast<int>(Mode::On)};

// The slot feed (SlotFeedNow): its own lock, so the territory book never waits on g_mutex.
std::mutex g_feedMutex;
SlotFeed g_feed;

void FeedSlot(bool write, const char* slot) {
    std::lock_guard lock(g_feedMutex);
    if (write) {
        ++g_feed.writes;
        g_feed.lastWritten = slot;
    } else {
        ++g_feed.reads;
        g_feed.lastRead = slot;
    }
}
std::atomic<uint32_t> g_owned{3};  // bit 0 the katana, bit 1 the tanto
std::atomic<bool> g_ownedChanged{false};
std::atomic<bool> g_readSeen{false};
bool g_newGameSaid = false;

uint32_t Bits(const Owned& o) { return (o.katana ? 1u : 0u) | (o.tanto ? 2u : 0u); }

void SetOwned(const Owned& o) {
    if (g_owned.exchange(Bits(o)) != Bits(o)) g_ownedChanged.store(true);
}

std::string Now() {
    SYSTEMTIME t;
    GetLocalTime(&t);
    char text[32];
    std::snprintf(text, sizeof(text), "%04u-%02u-%02u %02u:%02u:%02u", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute,
                  t.wSecond);
    return text;
}

// The records' folder: beside the player's saves (the mod's TsushimaVR Save\<id>\), never
// Documents (Steam Cloud). Empty while the game has not built its save root.
std::wstring FolderLocked() {
    std::wstring player = modsave::PlayerFolder();
    if (player.empty() || g_dir.empty()) return {};
    if (modsave::ActiveWhere() == modsave::Where::Mod) return modsave::WithSlash(player) + kFolderName + L"\\";
    while (!player.empty() && (player.back() == L'\\' || player.back() == L'/')) player.pop_back();
    const size_t cut = player.find_last_of(L"\\/");
    const std::wstring id = cut == std::wstring::npos ? player : player.substr(cut + 1);
    if (id.empty()) return {};
    return g_dir + modsave::kFolderName + L"\\" + id + L"\\" + kFolderName + L"\\";
}

// equip-loot: the other parts' files beside each record (Attach), g_mutex.
constexpr int kMostAttachments = 4;
Attachment g_attach[kMostAttachments];
int g_attachCount = 0;

std::wstring AttachmentPath(const std::wstring& folder, uint64_t key, const Attachment& a) {
    const std::string k = KeyText(key);
    return folder + std::wstring(k.begin(), k.end()) + a.ext;
}

void ReadIndexLocked(const std::wstring& folder) {
    if (g_indexRead || folder.empty()) return;
    g_indexRead = true;
    std::string text;
    if (ReadText(std::filesystem::path(folder + kIndexFile), &text)) g_index = SlotIndex::Parse(text);
}

void PruneLocked(const std::wstring& folder) {
    std::error_code ec;
    std::vector<RecordFile> files;
    for (const auto& e : std::filesystem::directory_iterator(folder, ec)) {
        const std::filesystem::path p = e.path();
        if (p.extension() != kRecordExt || p.filename() == kLiveFile) continue;
        uint64_t key = 0;
        if (!ParseKey(p.stem().string(), &key)) continue;
        const auto stamp = std::filesystem::last_write_time(p, ec).time_since_epoch().count();
        files.push_back({key, static_cast<long long>(stamp)});
    }
    int removed = 0;
    for (const uint64_t key : ToPrune(files, g_index, kKeepNewest)) {
        removed += std::filesystem::remove(std::filesystem::path(folder + RecordName(key)), ec) ? 1 : 0;
        for (int i = 0; i < g_attachCount; ++i) {  // equip-loot: its attachments with it
            std::filesystem::remove(std::filesystem::path(AttachmentPath(folder, key, g_attach[i])), ec);
        }
    }
    if (removed) Log("equipment: %d old records removed (the %zu newest kept, and every slot's own)", removed, kKeepNewest);
}

// The pending list of now (Build's): what is still in the world, and the carried ones.
std::vector<Instance> PendingLocked() {
    std::vector<Instance> all = g_active.world;
    all.insert(all.end(), g_active.carried.begin(), g_active.carried.end());
    return all;
}

// --- The hooks' work ---------------------------------------------------------------------------

void Saved(const std::string& slot, uint64_t key, uint64_t size) {
    std::lock_guard lock(g_mutex);
    if (static_cast<Mode>(g_mode.load()) == Mode::Off) return;
    const std::wstring folder = FolderLocked();
    if (folder.empty()) {
        Log("equipment: the game saved %s (%llu bytes) but its save folder is not known yet: NO record", slot.c_str(),
            static_cast<unsigned long long>(size));
        return;
    }
    ReadIndexLocked(folder);
    Record r = Build(g_seen, PendingLocked(), g_active.next);
    g_active.next = r.next;
    r.key = key;
    r.slot = slot;
    r.source = "save";
    r.time = Now();
    std::string why;
    const std::wstring path = folder + RecordName(key);
    if (!WriteAtomic(std::filesystem::path(path), Write(r), &why)) {
        Log("equipment: saved %s (key %s): the record could NOT be written (%s): %ls", slot.c_str(),
            KeyText(key).c_str(), why.c_str(), path.c_str());
        return;
    }
    g_index.Note(slot, key, r.time);
    if (!WriteAtomic(std::filesystem::path(folder + kIndexFile), g_index.Text(), &why)) {
        Log("equipment: the slot index could not be written (%s)", why.c_str());
    }
    Log("equipment: saved %s (key %s, %llu bytes)%s: %s", slot.c_str(), KeyText(key).c_str(),
        static_cast<unsigned long long>(size), g_seenTick ? "" : " before any play was seen (all not known)",
        Describe(r).c_str());
    // equip-loot: the other parts' files beside it (the gear inventory).
    for (int i = 0; i < g_attachCount; ++i) {
        const Attachment& a = g_attach[i];
        const std::string text = a.save ? a.save() : std::string();
        if (text.empty()) continue;
        const std::wstring at = AttachmentPath(folder, key, a);
        if (WriteAtomic(std::filesystem::path(at), text, &why)) {
            Log("equipment: saved %s's file for %s (key %s, %zu bytes)", a.name, slot.c_str(), KeyText(key).c_str(),
                text.size());
        } else {
            Log("equipment: %s's file for %s (key %s) could NOT be written (%s)", a.name, slot.c_str(),
                KeyText(key).c_str(), why.c_str());
        }
    }
    if (++g_savesSincePrune >= 25) {
        g_savesSincePrune = 0;
        PruneLocked(folder);
    }
}

void Loaded(const std::string& slot, uint64_t key, uint64_t size) {
    std::lock_guard lock(g_mutex);
    const Mode mode = static_cast<Mode>(g_mode.load());
    if (mode == Mode::Off) return;
    g_readSeen.store(true);
    const std::wstring folder = FolderLocked();
    Record r;
    std::string why;
    std::string text;
    Why found = Why::NoRecord;
    if (!folder.empty() && ReadText(std::filesystem::path(folder + RecordName(key)), &text)) {
        found = Read(text, &r, &why) ? Why::Record : Why::Broken;
        if (found == Why::Record && r.key != key) {
            found = Why::Broken;
            why = "its key is " + KeyText(r.key);
        }
    }
    ReadIndexLocked(folder);
    Plan plan = PlanApply(found == Why::Record ? &r : nullptr, found);
    KeepOwnOnHim(&plan);
    if (found == Why::Record) {
        Log("equipment: the game read %s (%llu bytes, key %s): record found (saved %s from %s): %s", slot.c_str(),
            static_cast<unsigned long long>(size), KeyText(key).c_str(), r.time.c_str(), r.slot.c_str(),
            Describe(r).c_str());
    } else if (found == Why::Broken) {
        Log("equipment: the game read %s (key %s): its record is BROKEN (%s): NOT used; the game's own gear stands",
            slot.c_str(), KeyText(key).c_str(), why.c_str());
    } else {
        const SlotRow* row = g_index.Of(slot);
        Log("equipment: the game read %s (%llu bytes, key %s): NO record (%s)%s%s: the game's own gear stands",
            slot.c_str(), static_cast<unsigned long long>(size), KeyText(key).c_str(),
            folder.empty() ? "the save folder not known yet" : "a save from before this build, or not written by the mod",
            row ? "; the mod last saved this slot with key " : "", row ? (KeyText(row->key) + " at " + row->time).c_str() : "");
    }
    g_pending.has = true;
    g_pending.plan = plan;
    g_pending.tick = GetTickCount64();
    g_pending.slot = slot;
    g_pending.key = key;
    g_pending.jinKnown = found == Why::Record && r.jinKnown;
    std::memcpy(g_pending.jin, r.jin, sizeof(g_pending.jin));
    g_pending.counts = found == Why::Record ? r.counts : std::vector<Count>{};
    g_pending.jinAtRead = g_lastJin;
    g_pending.loadsAtRead = g_lastLoads;
    // equip-loot: the other parts' files for this save (none: they keep what they have).
    for (int i = 0; i < g_attachCount; ++i) {
        const Attachment& a = g_attach[i];
        if (!a.load) continue;
        std::string got;
        const bool there = !folder.empty() && ReadText(std::filesystem::path(AttachmentPath(folder, key, a)), &got);
        a.load(there ? &got : nullptr, mode == Mode::On, KeyText(key));
    }
}

// --- SEH-guarded reads of the game's memory (no C++ objects here) --------------------------------

bool CopyNameSafe(const char* name, char* out, size_t size) {
    __try {
        if (!name) return false;
        size_t i = 0;
        for (; i + 1 < size && name[i]; ++i) out[i] = name[i];
        out[i] = 0;
        return name[i] == 0;  // whole
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool HashSafe(const void* data, uint64_t size, uint64_t* out) {
    __try {
        *out = Fnv64(data, static_cast<size_t>(size));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ReadU64Safe(const uint64_t* at, uint64_t* out) {
    __try {
        *out = *at;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ReadPtrSafe(uintptr_t at, uintptr_t* out) {
    __try {
        *out = *reinterpret_cast<const uintptr_t*>(at);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool Same(uintptr_t at, const uint8_t* bytes, size_t n) {
    __try {
        return std::memcmp(reinterpret_cast<const void*>(at), bytes, n) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int OnWrite(void* self, const char* name, const void* data, uint64_t size) {
    char slot[80] = {};
    const bool isSlot = CopyNameSafe(name, slot, sizeof(slot)) && IsSlot(slot);
    uint64_t key = 0;
    const bool hashed = isSlot && static_cast<Mode>(g_mode.load(std::memory_order_relaxed)) != Mode::Off &&
                        size > 0 && size <= kMostSave && HashSafe(data, size, &key);
    const int result = g_writeHook.call<int>(self, name, data, size);
    if (isSlot && result == 0) FeedSlot(true, slot);
    if (isSlot && result == 0) {
        Log("equipment: the game wrote %s: %s", slot, TakeAskers().c_str());
    }
    if (hashed) {
        if (result == 0) {
            Saved(slot, key, size);
        } else {
            Log("equipment: the game's save of %s FAILED (%d): no record", slot, result);
        }
    }
    return result;
}

int OnRead(void* self, const char* name, void* buffer, uint64_t size, uint64_t* read) {
    const int result = g_readHook.call<int>(self, name, buffer, size, read);
    if (result != 0) return result;
    char slot[80] = {};
    if (!CopyNameSafe(name, slot, sizeof(slot)) || !IsSlot(slot)) return result;
    FeedSlot(false, slot);
    if (static_cast<Mode>(g_mode.load(std::memory_order_relaxed)) == Mode::Off) return result;
    uint64_t got = size;
    if (read && (!ReadU64Safe(read, &got) || got > size)) got = size;
    // The file, without the zeros of the game's buffer after it: the key the write gave it.
    uint64_t head = 0;
    if (got > 8 && ReadU64Safe(static_cast<const uint64_t*>(buffer), &head)) {
        got = SaveBytes(static_cast<uint32_t>(head >> 32), got);
    }
    uint64_t key = 0;
    if (got == 0 || got > kMostSave || !HashSafe(buffer, got, &key)) {
        Log("equipment: the game read %s (%llu bytes) but it could not be hashed: no record used", slot,
            static_cast<unsigned long long>(got));
        return result;
    }
    Loaded(slot, key, got);
    return result;
}

// --- The pose's side -------------------------------------------------------------------------

void LogPlan(const Plan& p, const char* how) {
    Log("equipment: %s: %s (katana %s, tanto %s; %zu in the world, %zu carried)", how, WhyName(p.why),
        p.kit.katana ? "on him" : "NOT on him", p.kit.tanto ? "on him" : "NOT on him", p.world.size(), p.carried.size());
    for (const std::string& n : p.notes) Log("equipment:   %s", n.c_str());
}

// Whether the read's plan may go in now: 3 s after the read, after a load (a load signal, or a
// new Jin), with Jin near where the record has him. A read with no load after it (the load list
// opened and closed in play) waits, and is dropped after 10 min (the plan in force stays).
bool ReadyLocked(const Frame& f) {
    Pending& p = g_pending;
    if (f.now < p.tick || f.now - p.tick < kApplyAfterMs) return false;
    if (f.now - p.tick > kStaleReadMs) {
        Log("equipment: the read of %s had no load after it in %.0f min (a load list?): dropped; what Jin has "
            "stays as it is",
            p.slot.c_str(), static_cast<double>(kStaleReadMs) / 60000.0);
        g_pending = Pending{};
        return false;
    }
    const bool loaded = f.loads != p.loadsAtRead || f.jin != p.jinAtRead;
    float d = 0.0f;
    const bool farAway = p.jinKnown && f.seen.jinKnown &&
                     !((d = std::hypot(f.seen.jin[0] - p.jin[0], f.seen.jin[1] - p.jin[1], f.seen.jin[2] - p.jin[2])) <=
                       kSameSaveCm);
    if (loaded && !farAway) return true;
    if (!p.waitSaid && f.now - p.tick >= 10000) {
        p.waitSaid = true;
        Log("equipment: %s's plan waits: %s%s", p.slot.c_str(), loaded ? "" : "no load seen since the read",
            farAway ? (std::string(loaded ? "" : "; ") + "Jin is " + std::to_string(static_cast<int>(d / 100.0f)) +
                   " m from where the record has him")
                      .c_str()
                : "");
    }
    return false;
}

// The read's plan, put in force (or, `probe`, only logged).
void ApplyLocked(const Frame& f, Mode mode) {
    Pending pend = g_pending;
    g_pending = Pending{};
    const Plan& p = pend.plan;
    if (mode == Mode::Probe) {
        LogPlan(p, "probe: would apply");
        return;
    }
    LogPlan(p, ("applied for " + pend.slot).c_str());
    g_active = Active{};
    g_active.world = p.world;
    g_active.carried = p.carried;
    g_active.next = p.next;
    g_ask = Ask{};
    SetOwned(p.kit);
    // The counts: the game's save keeps them; a difference is only logged.
    for (const Count& c : pend.counts) {
        for (int k = 0; k < 3; ++k) {
            if (c.name != kCountNames[k] || f.seen.counts[k] < 0) continue;
            if (c.value != f.seen.counts[k]) {
                Log("equipment:   %s: the record has %d, the game %d after the load (the game's save keeps counts: "
                    "the game's stands)",
                    c.name.c_str(), c.value, f.seen.counts[k]);
            }
        }
    }
    for (const Instance& w : p.world) {
        if (f.seen.jinKnown) {
            Log("equipment:   %s lies %.0f m away (put back within %.0f m)", KindName(w.kind),
                DistanceTo(w, f.seen.jin) / 100.0f, g_cfg.radius / 100.0f);
        }
    }
}

void RestoresLocked(const Frame& f) {
    if (!f.seen.jinKnown || f.dead) return;
    for (size_t i = 0; i < g_active.world.size();) {
        Instance& w = g_active.world[i];
        bool done = false;
        if (w.kind == "tanto") {
            const bool asked = std::find(g_active.asked.begin(), g_active.asked.end(), w.id) != g_active.asked.end();
            if (!asked && !g_ask.has && Due(w, f.seen.jin, g_cfg.radius)) {
                g_ask.has = true;
                g_ask.kind = w.kind;
                std::memcpy(g_ask.put.m, w.m, sizeof(w.m));
                g_ask.put.stuck = w.stuck;
                g_ask.put.depth = w.depth;
                g_ask.put.surface = w.surface;
                g_ask.put.flying = w.place == Place::Flying;
                g_active.asked.push_back(w.id);
                Log("equipment: the tanto lies %.0f m away (within %.0f m): put back where it lay%s",
                    DistanceTo(w, f.seen.jin) / 100.0f, g_cfg.radius / 100.0f, w.stuck ? " (stuck)" : "");
            }
        } else if (w.kind == "katana") {
            if (WalkedTo(w, f.seen.jin, g_cfg.pickup)) {
                Owned o;
                const uint32_t bits = g_owned.load();
                o.katana = true;
                o.tanto = (bits & 2u) != 0;
                SetOwned(o);
                Log("equipment: the katana, where it lay (%.1f m from Jin): back on his belt (showing it lying there "
                    "is not built yet)",
                    DistanceTo(w, f.seen.jin) / 100.0f);
                done = true;
            } else if (Due(w, f.seen.jin, g_cfg.radius) &&
                       std::find(g_active.nearSaid.begin(), g_active.nearSaid.end(), w.id) == g_active.nearSaid.end()) {
                g_active.nearSaid.push_back(w.id);
                Log("equipment: the katana lies %.0f m away (not shown yet: walk to it, within %.1f m, to take it back)",
                    DistanceTo(w, f.seen.jin) / 100.0f, g_cfg.pickup / 100.0f);
            }
        }
        if (done) {
            g_active.world.erase(g_active.world.begin() + static_cast<std::ptrdiff_t>(i));
        } else {
            ++i;
        }
    }
}

}  // namespace

void Install(uintptr_t base, const std::wstring& dir) {
    {
        std::lock_guard lock(g_mutex);
        g_base = base;
        g_dir = modsave::WithSlash(dir);
    }
    if (!base) return;
    const bool write = Same(base + kWrite, kWriteCode, sizeof(kWriteCode));
    const bool read = Same(base + kRead, kReadCode, sizeof(kReadCode));
    uintptr_t slot9 = 0, slot10 = 0;
    const bool table = ReadPtrSafe(base + kVtable + 9 * 8, &slot9) && ReadPtrSafe(base + kVtable + 10 * 8, &slot10) &&
                       slot9 == base + kWrite && slot10 == base + kRead;
    if (!write || !read || !table) {
        Log("equipment: NOT available: NxSave's write +0x%X %s, read +0x%X %s, its vtable +0x%X %s (another game "
            "build?): nothing is recorded or applied, the game's own gear always",
            static_cast<unsigned>(kWrite), write ? "matches" : "DIFFERS", static_cast<unsigned>(kRead),
            read ? "matches" : "DIFFERS", static_cast<unsigned>(kVtable), table ? "matches" : "DIFFERS");
        return;
    }
    g_writeHook = safetyhook::create_inline(reinterpret_cast<void*>(base + kWrite), reinterpret_cast<void*>(&OnWrite));
    g_readHook = safetyhook::create_inline(reinterpret_cast<void*>(base + kRead), reinterpret_cast<void*>(&OnRead));
    {
        std::lock_guard lock(g_feedMutex);
        g_feed.hooked = static_cast<bool>(g_writeHook) && static_cast<bool>(g_readHook);
    }
    Log("equipment: NxSave's slot write hook %s, read hook %s (records beside the saves, in %ls)",
        g_writeHook ? "in" : "FAILED", g_readHook ? "in" : "FAILED", kFolderName);
    if (Same(base + kSaveRequest, kSaveRequestCode, sizeof(kSaveRequestCode))) {
        g_requestHook =
            safetyhook::create_inline(reinterpret_cast<void*>(base + kSaveRequest), reinterpret_cast<void*>(&OnSaveRequest));
    }
    Log("equipment: the game's autosave request +0x%X %s", static_cast<unsigned>(kSaveRequest),
        g_requestHook ? "hooked (read only): each save line names the callers that asked for it"
                      : "NOT hooked (other bytes, or the hook failed): the saves' callers are not logged");
}

void ReadSwitch(const std::wstring& dir) {
    const std::wstring path = modsave::WithSlash(dir) + kSwitchFile;
    std::string text;
    const bool present = ReadText(std::filesystem::path(path), &text);
    const Config c = Parse(present, text);
    std::lock_guard lock(g_mutex);
    const bool changed = !g_cfgRead || c.mode != g_cfg.mode || c.radius != g_cfg.radius || c.pickup != g_cfg.pickup ||
                         c.timer != g_cfg.timer;
    g_cfg = c;
    g_mode.store(static_cast<int>(c.mode));
    if (changed) {
        g_cfgRead = true;
        Log("equipment: equipment.txt%s: %s; put back within %.0f m, the katana taken back within %.1f m, live.equip "
            "every %d s%s",
            present ? "" : " (no file: the default)", ModeName(c.mode), c.radius / 100.0f, c.pickup / 100.0f, c.timer,
            c.unknown ? " (some words not understood)" : "");
        if (c.mode != Mode::On) {
            SetOwned(Owned{});  // nothing applied: the game's own gear
            g_active = Active{};
            g_ask = Ask{};
        }
    }
    // live.equip: the state now, on its timer (never applied: a diagnostic and the crash trail).
    const uint64_t now = GetTickCount64();
    if (c.mode == Mode::Off || c.timer <= 0 || !g_seenTick || now - g_lastLive < static_cast<uint64_t>(c.timer) * 1000) {
        return;
    }
    g_lastLive = now;
    const std::wstring folder = FolderLocked();
    if (folder.empty()) return;
    Record r = Build(g_seen, PendingLocked(), g_active.next);
    r.source = "timer";
    r.time = Now();
    const std::string body = Write(r);
    // Unchanged but its time: not written again.
    const std::string withoutTime = Describe(r);
    if (withoutTime == g_lastLiveText) return;
    g_lastLiveText = withoutTime;
    std::string why;
    if (!WriteAtomic(std::filesystem::path(folder + kLiveFile), body, &why)) {
        Log("equipment: live.equip could not be written (%s)", why.c_str());
    }
}

bool Attach(const Attachment& a) {
    std::lock_guard lock(g_mutex);
    if (g_attachCount >= kMostAttachments || !a.ext || !*a.ext) return false;
    g_attach[g_attachCount++] = a;
    Log("equipment: %s's file is kept beside each save's record (<key>%ls)", a.name, a.ext);
    return true;
}

SlotFeed SlotFeedNow() {
    std::lock_guard lock(g_feedMutex);
    return g_feed;
}

Mode CurrentMode() { return static_cast<Mode>(g_mode.load()); }

void Update(const Frame& f) {
    const Mode mode = static_cast<Mode>(g_mode.load(std::memory_order_relaxed));
    std::lock_guard lock(g_mutex);
    if (f.jin) {
        g_seen = f.seen;
        g_seenTick = f.now ? f.now : 1;
    }
    // Jin's object and the load signals before the read's check: a read in a loading screen (no
    // Jin) is told from the play after it.
    g_lastJin = f.jin;
    g_lastLoads = f.loads;
    if (mode == Mode::Off || !f.jin) return;
    if (!g_newGameSaid && !g_readSeen.load()) {
        g_newGameSaid = true;
        Log("equipment: play began with no save read by the mod since the start: a new game (or a load not seen): "
            "the game's own gear (the katana and the tanto on him)");
    }
    if (g_pending.has && ReadyLocked(f)) {
        ApplyLocked(f, mode);
    }
    static uint64_t lastRestore = 0;
    if (mode == Mode::On && f.now - lastRestore >= 250) {
        lastRestore = f.now;
        RestoresLocked(f);
    }
}

Owned OwnedNow() {
    const uint32_t bits = g_owned.load(std::memory_order_relaxed);
    Owned o;
    o.katana = (bits & 1u) != 0;
    o.tanto = (bits & 2u) != 0;
    return o;
}

bool TakeOwnedChanged() { return g_ownedChanged.exchange(false); }

bool TakePutBack(const char* kind, PutBack* out) {
    std::lock_guard lock(g_mutex);
    if (!g_ask.has || g_ask.kind != kind) return false;
    *out = g_ask.put;
    g_ask.has = false;
    return true;
}

void NoteRestored(const char* kind, bool ok, const char* why) {
    std::lock_guard lock(g_mutex);
    for (size_t i = 0; i < g_active.world.size(); ++i) {
        if (g_active.world[i].kind != kind) continue;
        g_active.world.erase(g_active.world.begin() + static_cast<std::ptrdiff_t>(i));
        break;
    }
    Owned o = OwnedNow();
    if (std::string(kind) == "tanto") o.tanto = true;
    if (std::string(kind) == "katana") o.katana = true;
    SetOwned(o);
    if (ok) {
        Log("equipment: %s put back where it lay%s", KindName(kind), why && *why ? why : "");
    } else {
        Log("equipment: %s could NOT be put back where it lay (%s): back on his belt instead, never lost", KindName(kind),
            why ? why : "?");
    }
}

// The feature table's row (docs/FEATURE-BASE.md P3): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "equipment"; }
    // equipment.txt: NxSave's slot write and read, for the records.
    bool Install(const feature::InstallCtx& c) override {
        equipment::Install(c.base, c.dir);
        return true;
    }
    // The control thread's reads of this feature's files (P7), at its points (Features.cpp
    // `.reads`), moved from the hub as they were.
    void ReadSwitch(const feature::SwitchView& v) override {
        // equipment.txt (EquipmentGame.h, docs/EQUIPMENT-PERSISTENCE.md): the records beside the
        // saves, and live.equip on its timer. Then the kit: no_katana.txt AND the loaded record.
        equipment::ReadSwitch(v.Dir());
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::equipment
