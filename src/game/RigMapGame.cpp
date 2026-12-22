#include "game/RigMapGame.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>

#include "common/Log.h"
#include "core/GameWrite.h"
#include "game/Gear.h"
#include "game/HeroRig.h"
#include "game/WeaponJoint.h"

namespace tsv::rigmap {
namespace {

constexpr const char* kName = "rigmap";
// The model's rig (DismemberGame.cpp Rig, AppearanceGame.cpp): [def+0x190] -> [+0x18]: its joint
// count +0x18, its name hashes (one u64 a joint) at [+0x20].
constexpr uintptr_t kSkeletonAt = 0x190;

bool Read(uintptr_t address, void* out, size_t size) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

template <typename T>
T Get(uintptr_t address, T fallback) {
    T v{};
    return Read(address, &v, sizeof(T)) ? v : fallback;
}

// The game's thread.
uintptr_t g_def = 0;
bool g_wanted = false;
std::vector<uint64_t> g_his;   // his 655 names, once read
std::vector<uint64_t> g_other;
std::atomic<bool> g_hisKnown{false};
std::atomic<bool> g_hisWriting{false};   // one writer of g_his (the game's thread or the early read)
std::atomic<bool> g_hisEarly{false};     // read early (NoteHisRigEarly, KeepHisRig), not from his worn model
std::atomic<bool> g_hisWorn{false};      // g_his is what his own worn model has (KeepHisRig writes it)
std::atomic<bool> g_hisWrong{false};     // an early read did not match his worn model: the file goes
std::atomic<bool> g_refused{false};      // a rig of another body could not be mapped in this run
std::atomic<const char*> g_why{"the hero's own rig not seen yet in this run (it is, at the first load)"};
// The armed map: made on the game's thread, read by the pose hook; an old one is never freed (a
// pose may still be on it; one per model change, a few kB).
std::atomic<const Map*> g_armed{nullptr};
std::atomic<uint32_t> g_armedCount{0};

void Disarm(const char* why) {
    if (!g_armed.load()) return;
    g_armedCount.store(0);
    g_armed.store(nullptr);
    Log("%s: the VR body back on the hero's own joint numbers (%s)", kName, why);
}

}  // namespace

void NoteWorn(uintptr_t def, bool wanted) {
    if (def == g_def && wanted == g_wanted) return;
    // Another model worn (a swap, a load): objects the mod remembers on the old one are checked again
    // before any write (the memory gate, core/GameWrite.h).
    if (g_def && def != g_def) game::BumpGeneration("the worn model changed (a model swap)");
    g_def = def;
    g_wanted = wanted;
    const uintptr_t skeleton = Get<uintptr_t>(def + kSkeletonAt, 0);
    const uintptr_t rig = skeleton ? Get<uintptr_t>(skeleton + 0x18, 0) : 0;
    const int32_t count = rig ? Get<int32_t>(rig + 0x18, -1) : -1;
    const uintptr_t hashes = rig ? Get<uintptr_t>(rig + 0x20, 0) : 0;
    if (count <= 0 || count > static_cast<int32_t>(kMost) || hashes < 0x10000) {
        Log("%s: the worn model's rig NOT read (model data %llX, %d joints): nothing mapped", kName,
            static_cast<unsigned long long>(def), count);
        Disarm("its rig not read");
        return;
    }
    if (count == static_cast<int32_t>(kJin)) {
        if (!g_hisKnown.load() && !g_hisWriting.exchange(true)) {
            g_his.assign(kJin, 0);
            if (Read(hashes, g_his.data(), kJin * sizeof(uint64_t))) {
                g_hisKnown.store(true);
                g_hisWorn.store(true);
                g_why.store("");
                Log("%s: the hero's own rig read (%u joint names): another body's rig can be mapped by them", kName,
                    kJin);
            } else {
                g_hisWriting.store(false);
            }
        } else if (g_hisEarly.exchange(false)) {
            std::vector<uint64_t> worn(kJin, 0);
            const bool same = Read(hashes, worn.data(), kJin * sizeof(uint64_t)) && worn == g_his;
            (same ? g_hisWorn : g_hisWrong).store(true);
            Log("%s: the hero's own rig worn now: its names %s the early read's (tsushimavr_rig.ini or his "
                "registered model)", kName,
                same ? "ARE" : "are NOT (the early read is wrong: report it)");
        }
        Disarm("the hero's own model is worn");
        return;
    }
    if (count == static_cast<int32_t>(herorig::kYoungJoints)) {
        Disarm("the flashback's young rig: its own path (HeroRig.h)");
        return;
    }
    // The heroine's rig is mapped whenever it is worn (the Body row can say Man while she is still
    // worn until the next load: the VR body must stay on her); any other rig only when asked.
    if (!wanted && count != static_cast<int32_t>(appearance::kHeroineJoints)) {
        Disarm("no other body asked for");
        Log("%s: a %d-joint rig worn while creator.txt asks for no other body: not mapped (the VR body waits, "
            "the game's camera)",
            kName, count);
        return;
    }
    if (!g_hisKnown.load()) {
        g_refused.store(true);
        g_why.store("the other body was worn before the hero's own rig was read");
        Log("%s: REFUSED: a %d-joint rig worn before the hero's own rig was read: not mapped", kName, count);
        Disarm("refused");
        return;
    }
    g_other.assign(static_cast<size_t>(count), 0);
    Map* m = new Map;
    if (!Read(hashes, g_other.data(), static_cast<size_t>(count) * sizeof(uint64_t)) ||
        !Build(g_his.data(), kJin, g_other.data(), static_cast<uint32_t>(count), m,
               count == static_cast<int32_t>(appearance::kHeroineJoints) ? kHeroineBlocks : nullptr,
               count == static_cast<int32_t>(appearance::kHeroineJoints) ? kHeroineBlockCount : 0) ||
        !Usable(*m)) {
        g_refused.store(true);
        g_why.store("the other body's rig lacks a joint the VR body needs");
        Log("%s: REFUSED: the %d-joint rig: %d of the VR body's needed joints missing, %d shared names, %s: the VR "
            "body does not run on it; the hero's model again from the next load",
            kName, count, m->missing, m->shared, appearance::RigKindName(m->kind));
        for (int r = 0; r < appearance::kRoleCount; ++r) {
            if (m->roles[r] < 0 && !appearance::Optional(appearance::kRoles[r])) {
                Log("%s:   missing: %s (the hero's %d)", kName, appearance::kRoles[r].what,
                    static_cast<int>(appearance::kRoles[r].jin));
            }
        }
        delete m;
        Disarm("refused");
        return;
    }
    // The weapons' joints on it (WeaponJoint.h): every thing's +0xF0 and the palette reads outside the
    // pose hook go through this table while it is worn.
    {
        char table[512] = {};
        int at = 0, lacking = 0;
        for (int i = 0; i < weapons::kJointCount && at < static_cast<int>(sizeof(table)) - 40; ++i) {
            bool missing = false;
            const uint32_t worn = weapons::WornFor(m, weapons::kJoints[i].his, &missing);
            lacking += missing ? 1 : 0;
            at += std::snprintf(table + at, sizeof(table) - at, "%s %u->%u%s", i ? "," : "", weapons::kJoints[i].his,
                                worn, missing ? " MISSING" : m->fromJin[weapons::kJoints[i].his] < 0 ? " (stood in)" : "");
        }
        Log("%s: the weapons' joints on the %d-joint rig (his -> its, by name: the katana, the tanto, the bow and the "
            "hands go through them):%s; %d missing",
            kName, count, table, lacking);
    }
    g_armed.store(m);
    g_armedCount.store(static_cast<uint32_t>(count));
    Log("%s: the %d-joint rig MAPPED by name: %d names shared with the hero's, %d of his own stood in, %d of its "
        "own follow a shared joint (%d by their block, the heroine's table; the rest the nearest before); %d of the "
        "VR body's joints elsewhere than his, none needed missing: the whole VR body runs on a copy in his order "
        "(RigMap.h)",
        kName, count, m->shared, m->hisOnly, m->itsOnly, m->byBlock, m->moved);
}

uint32_t ArmedCount() { return g_armedCount.load(std::memory_order_relaxed); }

const Map* Armed(uint32_t count) {
    const Map* m = g_armed.load(std::memory_order_acquire);
    return m && m->count == count ? m : nullptr;
}

bool HisRigKnown() { return g_hisKnown.load(std::memory_order_relaxed); }

bool NoteHisRigEarly(uintptr_t def) {
    if (g_hisKnown.load()) return true;
    // `def` is the registered node of +0x79C280's list. Bout 398 and 2026-12-18 15:44 read it as a
    // model's data and found no rig (-1 joints). [static, research 13.4] +0x919400 uses that node as
    // an entity (its vtable +0x20 class, its world matrix +0x150), and the list reads its package
    // from [node+0x28] (+0xB8), as a pawn's model data sits at [pawn+0x28]: so the node's own data
    // [node+0x28] is tried first [guess, the count and names below decide], then the node itself.
    const uintptr_t candidates[2] = {Get<uintptr_t>(def + 0x28, 0), def};
    const char* named[2] = {"its data [node+0x28]", "the node itself"};
    int32_t counts[2] = {-1, -1};
    uintptr_t hashes = 0;
    int used = -1;
    for (int i = 0; i < 2 && used < 0; ++i) {
        if (candidates[i] < 0x10000) continue;
        const uintptr_t skeleton = Get<uintptr_t>(candidates[i] + kSkeletonAt, 0);
        const uintptr_t rig = skeleton ? Get<uintptr_t>(skeleton + 0x18, 0) : 0;
        counts[i] = rig ? Get<int32_t>(rig + 0x18, -1) : -1;
        const uintptr_t h = rig ? Get<uintptr_t>(rig + 0x20, 0) : 0;
        if (counts[i] == static_cast<int32_t>(kJin) && h >= 0x10000) {
            used = i;
            hashes = h;
        }
    }
    if (used < 0) {
        Log("%s: the hero's registered model (%llX) does not read as his rig (its data [node+0x28] %llX: %d joints; "
            "the node itself: %d joints): not read early",
            kName, static_cast<unsigned long long>(def), static_cast<unsigned long long>(candidates[0]), counts[0],
            counts[1]);
        return false;
    }
    std::vector<uint64_t> names(kJin, 0);
    if (!Read(hashes, names.data(), kJin * sizeof(uint64_t)) || !NamesLookValid(names.data(), kJin)) {
        Log("%s: the hero's registered model (%llX): its %u names do not read as a rig's: not read early", kName,
            static_cast<unsigned long long>(def), kJin);
        return false;
    }
    if (g_hisWriting.exchange(true)) return g_hisKnown.load();  // the game's thread is writing them
    g_his = std::move(names);
    g_hisEarly.store(true);
    g_hisKnown.store(true);
    g_why.store("");
    Log("%s: the hero's own rig read EARLY from his registered model, %s (%u joint names, before his model was "
        "worn): another body's rig can be mapped by them",
        kName, named[used], kJin);
    return true;
}

namespace {
// The game exe's build, as its header says it: the time stamp and the image size.
uint64_t ExeStamp() {
    const uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    const uint32_t nt = Get<uint32_t>(base + 0x3C, 0);
    if (!nt || nt > 0x1000) return 0;
    const uint64_t stamp = Get<uint32_t>(base + nt + 8, 0);
    return stamp << 32 | Get<uint32_t>(base + nt + 0x50, 0);
}
std::string FileText(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return file ? std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()) : std::string();
}
}  // namespace

void KeepHisRig(const std::wstring& dir, bool wantHer, bool worn) {
    // The control thread's.
    static bool s_read = false, s_marked = false, s_written = false;
    if (dir.empty()) return;
    const std::filesystem::path file = std::filesystem::path(dir) / kRigFileName;
    const std::filesystem::path mark = std::filesystem::path(dir) / L"tsushimavr_rig.try";
    std::error_code ec;
    if (!s_read && wantHer && !worn && !g_hisKnown.load()) {
        s_read = true;
        if (std::filesystem::exists(mark, ec)) {
            std::filesystem::remove(mark, ec);
            Log("%s: %s NOT used this start: the last start that used it ended before a hero was in the world: the "
                "Man first, then the swap (the next start uses it again)",
                kName, kRigFileName);
        } else {
            const std::string text = FileText(file);
            std::vector<uint64_t> names;
            const char* why = "";
            if (text.empty()) {
                Log("%s: no %s yet: the first hero of this start is the Man, then the swap", kName, kRigFileName);
            } else if (!RigFileRead(text, ExeStamp(), &names, &why)) {
                Log("%s: %s NOT used (%s): the first hero of this start is the Man, then the swap", kName, kRigFileName, why);
            } else if (!g_hisWriting.exchange(true)) {
                std::ofstream(mark, std::ios::binary) << "the first hero of a start is being made\n";
                s_marked = true;
                g_his = std::move(names);
                g_hisEarly.store(true);
                g_hisKnown.store(true);
                g_why.store("");
                Log("%s: his rig's %u names read from %s (an earlier start of this game build): the first hero of "
                    "this start can be the Woman",
                    kName, kJin, kRigFileName);
            }
        }
    }
    if (s_marked && worn) {
        s_marked = false;
        std::filesystem::remove(mark, ec);
    }
    if (g_hisWrong.exchange(false)) {
        std::filesystem::remove(file, ec);
        Log("%s: %s removed: its names are not his model's", kName, kRigFileName);
    }
    if (!s_written && g_hisWorn.load()) {
        s_written = true;
        const std::string text = RigFileText(g_his, ExeStamp());
        if (FileText(file) == text) return;
        std::string error;
        const bool ok = gear::WriteAtomic(file, text, &error);
        Log("%s: his rig's names %s %s%s%s", kName, ok ? "kept in" : "NOT kept in", kRigFileName,
            ok ? ": the next start's first hero can be the Woman" : ": ", ok ? "" : error.c_str());
    }
}

int WornJoint(int jin) {
    const Map* m = g_armed.load(std::memory_order_acquire);
    return m ? WornOf(*m, jin) : jin;
}

}  // namespace tsv::rigmap

namespace tsv::weapons {

uint32_t Joint(uint32_t his) {
    bool missing = false;
    const uint32_t worn = WornFor(rigmap::g_armed.load(std::memory_order_acquire), his, &missing);
    if (missing) {
        static std::atomic<uint32_t> said{0xFFFFFFFFu};
        if (said.exchange(his) != his) {
            Log("weapons: the hero's joint %u has no joint on the worn rig (no name of his there): its own number "
                "used (a weapon on it shows on another bone)",
                his);
        }
    }
    return worn;
}

uint32_t HisJoint(uint32_t worn) { return HisFor(rigmap::g_armed.load(std::memory_order_acquire), worn); }

}  // namespace tsv::weapons

namespace tsv::rigmap {

bool HisNamesFor(int32_t* count, uintptr_t* hashes) {
    if (!count || !hashes || *count != static_cast<int32_t>(appearance::kHeroineJoints) || !g_hisKnown.load()) {
        return false;
    }
    *count = static_cast<int32_t>(kJin);
    *hashes = reinterpret_cast<uintptr_t>(g_his.data());  // assigned once, before g_hisKnown; never freed
    return true;
}

bool SwapReady(const char** why) {
    const bool ready = g_hisKnown.load() && !g_refused.load();
    if (why) *why = ready ? "" : g_why.load();
    return ready;
}

}  // namespace tsv::rigmap
