#include "game/HeadwearGame.h"
#include "core/SwitchFiles.h"

#include <windows.h>

#include <atomic>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "core/SigScan.h"
#include "core/Signatures.h"

// Jin's hair, mask and helmet in the view only (Headwear.h has the rules and the static notes).
namespace tsv::headwear {
namespace {

constexpr uint64_t kFirstPersonMs = 150;
constexpr uint32_t kMostProbeLines = 3000;
constexpr uint64_t kSummaryMs = 2000;
constexpr uint64_t kTableMs = 20000;

uintptr_t g_base = 0;
Found g_found;
std::atomic<bool> g_installed{false};
bool g_skipsTried = false;   // the control thread's
bool g_binderTried = false;  // the control thread's

safetyhook::MidHook g_siteA;
safetyhook::MidHook g_siteB;
safetyhook::InlineHook g_binder;
std::atomic<bool> g_skipsReady{false};

// Read by the hooks (any render thread).
std::atomic<bool> g_active{false};  // a part hidden, or the probe
std::atomic<bool> g_probe{false};
std::atomic<uint64_t> g_firstPersonTick{0};

// The control thread's (Poll).
std::mutex g_configLock;
Config g_config;  // g_configLock; the hooks take a copy when it changes
std::atomic<uint32_t> g_configVersion{0};
bool g_said = false;
uint32_t g_probeLines = 0;
uint64_t g_lastSummary = 0;
uint64_t g_lastTable = 0;

// The probe's counts (any render thread).
std::atomic<uint32_t> g_drawsA{0}, g_drawsB{0}, g_jinDraws[3] = {}, g_skipped{0};
std::atomic<uint32_t> g_faults{0};
std::mutex g_tableLock;
ProbeTable g_table;  // g_tableLock
struct ViewSeen {
    uint64_t view = 0;
    int32_t kind = 0;
    uint32_t draws = 0;
};
constexpr int kMostViews = 12;
ViewSeen g_views[kMostViews];  // g_tableLock: the views his draws were in
int g_viewCount = 0;

// No C++ objects here: it must not need unwinding.
bool Read(uintptr_t address, void* out, size_t size) {
    if (address < 0x10000) {
        return false;
    }
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

template <typename T>
bool ReadValue(uintptr_t address, T* out) {
    return Read(address, out, sizeof(T));
}

// The image's .text, from its own headers.
bool ImageText(uintptr_t base, uint32_t* begin, uint32_t* size, uint32_t* image) {
    IMAGE_DOS_HEADER dos{};
    if (!ReadValue(base, &dos) || dos.e_magic != IMAGE_DOS_SIGNATURE) {
        return false;
    }
    IMAGE_NT_HEADERS64 nt{};
    const uintptr_t ntAt = base + static_cast<uint32_t>(dos.e_lfanew);
    if (!ReadValue(ntAt, &nt) || nt.Signature != IMAGE_NT_SIGNATURE) {
        return false;
    }
    *image = nt.OptionalHeader.SizeOfImage;
    const uintptr_t sections = ntAt + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) +
                               nt.FileHeader.SizeOfOptionalHeader;
    for (int i = 0; i < nt.FileHeader.NumberOfSections; ++i) {
        IMAGE_SECTION_HEADER s{};
        if (!ReadValue(sections + i * sizeof(IMAGE_SECTION_HEADER), &s)) {
            return false;
        }
        if (std::memcmp(s.Name, ".text\0\0\0", 8) == 0) {
            *begin = s.VirtualAddress;
            *size = s.Misc.VirtualSize;
            return true;
        }
    }
    return false;
}

// The hooks' own copy of the config, refreshed when its version moves (no lock per draw).
thread_local uint32_t t_version = ~0u;
thread_local Config t_config;

const Config& HookConfig() {
    const uint32_t v = g_configVersion.load(std::memory_order_acquire);
    if (v != t_version) {
        std::lock_guard guard(g_configLock);
        t_config = g_config;
        t_version = v;
    }
    return t_config;
}

struct Facts {
    uint64_t owner = 0, link = 0, hero = 0, model = 0, view = 0, key = 0;
    int32_t kind = 0;
    uint32_t indices = 0;
    int16_t skin = 0;
};

// Jin's pointers and the binding's (SEH-safe reads). False when the draw is not his.
bool ReadJin(uintptr_t binding, Facts* f) {
    if (!binding || !g_found.hero || !ReadValue(binding + kBindingOwner, &f->owner) ||
        !ReadValue(g_base + g_found.hero, &f->hero) || !f->hero) {
        return false;
    }
    ReadValue(binding + kBindingLink, &f->link);
    ReadValue(f->hero + kHeroModel, &f->model);
    return MatchJin(f->owner, f->link, f->hero, f->model) != 0;
}

void ReadDraw(uintptr_t context, uintptr_t part, uintptr_t mesh, Facts* f) {
    if (ReadValue(context + kContextView, &f->view) && f->view) {
        ReadValue(f->view + kCameraKind, &f->kind);
    }
    ReadValue(mesh + kMeshKey, &f->key);
    ReadValue(mesh + kMeshIndices, &f->indices);
    f->indices &= 0xFFFFFF;
    ReadValue(part + kPartSkin, &f->skin);
}

void NoteProbe(const Facts& f, uint8_t jin, Pass pass, Part part, bool skipped) {
    std::lock_guard guard(g_tableLock);
    if (KeyStats* k = g_table.Row(f.key)) {
        k->indices = f.indices;
        k->skin = f.skin;
        k->part = part;
        k->builtIn = BuiltInPart(f.key) != Part::None;
        k->jin |= jin;
        ++k->draws[static_cast<int>(pass)];
        if (skipped) ++k->skipped;
    }
    for (int i = 0; i < g_viewCount; ++i) {
        if (g_views[i].view == f.view) {
            ++g_views[i].draws;
            return;
        }
    }
    if (g_viewCount < kMostViews) g_views[g_viewCount++] = {f.view, f.kind, 1};
}

// One draw at a site: true to skip it (set ZF on the game's je for an empty mesh).
bool Decide(uintptr_t context, uintptr_t binding, uintptr_t part, uintptr_t mesh) {
    Facts f;
    if (!ReadJin(binding, &f)) return false;
    const Config& c = HookConfig();
    const uint8_t jin = MatchJin(f.owner, f.link, f.hero, f.model);
    ReadDraw(context, part, mesh, &f);
    uint64_t mainView = 0;
    if (g_found.mainView) ReadValue(g_base + g_found.mainView, &mainView);
    Draw d;
    d.jin = jin;
    d.pass = PassOf(f.view, mainView, f.kind, c.kind);
    d.part = PartOf(c, f.key);
    d.firstPerson =
        GetTickCount64() - g_firstPersonTick.load(std::memory_order_relaxed) <= kFirstPersonMs;
    const bool skip = g_skipsReady.load(std::memory_order_relaxed) && Skip(c, d);
    if (g_probe.load(std::memory_order_relaxed)) {
        g_jinDraws[static_cast<int>(d.pass)].fetch_add(1, std::memory_order_relaxed);
        NoteProbe(f, jin, d.pass, d.part, skip);
    }
    if (skip) g_skipped.fetch_add(1, std::memory_order_relaxed);
    return skip;
}

// A: context rbx, binding rcx, part r15, mesh r13.
void OnSiteA(SafetyHookContext& ctx) {
    if (!g_active.load(std::memory_order_relaxed)) return;
    if (g_probe.load(std::memory_order_relaxed)) g_drawsA.fetch_add(1, std::memory_order_relaxed);
    if (Decide(ctx.rbx, ctx.rcx, ctx.r15, ctx.r13)) ctx.rflags |= kZeroFlag;
}

// B: context rsi, binding r13, part rdi, mesh rax.
void OnSiteB(SafetyHookContext& ctx) {
    if (!g_active.load(std::memory_order_relaxed)) return;
    if (g_probe.load(std::memory_order_relaxed)) g_drawsB.fetch_add(1, std::memory_order_relaxed);
    if (Decide(ctx.rsi, ctx.r13, ctx.rdi, ctx.rax)) ctx.rflags |= kZeroFlag;
}

// The probe's hook on the binder: his skinned draws, moving or pre-skinned (read only).
void __fastcall OnBinder(uintptr_t context, uintptr_t renderer, uintptr_t binding,
                         uintptr_t extra, uintptr_t part, uintptr_t mesh, uint8_t moving,
                         uintptr_t origin) {
    if (g_probe.load(std::memory_order_relaxed)) {
        Facts f;
        if (ReadJin(binding, &f)) {
            ReadValue(mesh + kMeshKey, &f.key);
            uint8_t extraBits = 0;
            if (extra) ReadValue(extra, &extraBits);
            std::lock_guard guard(g_tableLock);
            if (KeyStats* k = g_table.Row(f.key)) {
                ++k->binder;
                if (moving) ++k->moving;
                if (extraBits & 2) ++k->preSkinned;
            }
        }
    }
    g_binder.unsafe_call<void>(context, renderer, binding, extra, part, mesh, moving, origin);
}

// Each hook is tried once (the control thread).
void MakeHooks(const Config& c) {
    if (!g_installed.load(std::memory_order_acquire)) return;
    if (!g_skipsTried && g_found.skips()) {
        g_skipsTried = true;
        g_siteA = safetyhook::create_mid(reinterpret_cast<void*>(g_base + g_found.siteA), &OnSiteA);
        g_siteB = safetyhook::create_mid(reinterpret_cast<void*>(g_base + g_found.siteB), &OnSiteB);
        const bool both = g_siteA && g_siteB;
        if (!both) {
            g_siteA = {};
            g_siteB = {};
        }
        g_skipsReady.store(both, std::memory_order_release);
        Log("%s: the two empty-mesh skips (+0x%X, +0x%X) %s", kName, g_found.siteA,
            g_found.siteB,
            both ? "hooked: his parts can be left out of the view"
                 : "NOT hooked: nothing is hidden");
    }
    if (c.probe && !g_binderTried && g_found.probe()) {
        g_binderTried = true;
        g_binder = safetyhook::create_inline(reinterpret_cast<void*>(g_base + g_found.binder),
                                             &OnBinder);
        Log("%s: the probe's hook on the palette binder (+0x%X) %s", kName, g_found.binder,
            g_binder ? "made" : "NOT made");
    }
}

std::string ReadText(const std::wstring& path, bool* exists) {
    switches::Stream file(path);
    *exists = static_cast<bool>(file);
    std::string text;
    if (*exists) {
        text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
        if (text.size() > 4096) text.resize(4096);
    }
    return text;
}

bool Exists(const std::wstring& path) {
    return switches::SwitchOnAt(path);
}

bool ProbeLine() {
    return g_probeLines < kMostProbeLines && ++g_probeLines;
}

void LogProbe(bool table) {
    const uint64_t now = GetTickCount64();
    const bool fp = now - g_firstPersonTick.load(std::memory_order_relaxed) <= kFirstPersonMs;
    uint64_t hero = 0, mainView = 0;
    if (g_found.hero) ReadValue(g_base + g_found.hero, &hero);
    if (g_found.mainView) ReadValue(g_base + g_found.mainView, &mainView);
    char views[600] = {};
    KeyStats fresh[kMostProbeKeys];
    int freshCount = 0, keyCount = 0;
    uint32_t dropped = 0;
    {
        std::lock_guard guard(g_tableLock);
        size_t used = 0;
        for (int i = 0; i < g_viewCount && used + 80 < sizeof(views); ++i) {
            const ViewSeen& v = g_views[i];
            used += static_cast<size_t>(std::snprintf(
                views + used, sizeof(views) - used, "%s0x%llX kind %d%s: %u", i ? ", " : "",
                static_cast<unsigned long long>(v.view), v.kind,
                v.view == mainView ? " (the main view)" : "", v.draws));
            g_views[i].draws = 0;
        }
        keyCount = g_table.count;
        dropped = g_table.dropped;
        for (int i = 0; i < g_table.count; ++i) {
            KeyStats& k = g_table.keys[i];
            if (table || !k.logged) {
                fresh[freshCount++] = k;
                k.logged = true;
            }
        }
    }
    if (ProbeLine()) {
        Log("%s probe: draws at A %u, B %u; his: main %u, shadow %u, other %u; skipped %u; "
            "first person %s; Jin 0x%llX, the main view 0x%llX; %d keys%s; his views: %s",
            kName, g_drawsA.exchange(0), g_drawsB.exchange(0), g_jinDraws[0].exchange(0),
            g_jinDraws[1].exchange(0), g_jinDraws[2].exchange(0), g_skipped.exchange(0),
            fp ? "yes" : "no", static_cast<unsigned long long>(hero),
            static_cast<unsigned long long>(mainView), keyCount,
            dropped ? " (the table is full)" : "", views[0] ? views : "none yet");
    }
    for (int i = 0; i < freshCount; ++i) {
        if (!ProbeLine()) break;
        char line[400];
        DescribeKey(fresh[i], line, sizeof(line));
        Log("%s probe: %s%s", kName, table ? "" : "new ", line);
    }
    if (g_probeLines == kMostProbeLines) {
        ++g_probeLines;
        Log("%s probe: %u lines, quiet now (delete and save headwear_probe.txt again for more)",
            kName, kMostProbeLines);
    }
}

}  // namespace

void Install(uintptr_t base) {
    g_base = base;
    uint32_t textBegin = 0, textSize = 0, image = 0;
    if (!base || !ImageText(base, &textBegin, &textSize, &image)) {
        Log("%s: the game's .text NOT read: his hair, mask and helmet stay in the view", kName);
        return;
    }
    const auto fetch = [&](uint32_t rva, size_t size) -> const uint8_t* {
        if (static_cast<uint64_t>(rva) + size > image) return nullptr;
        return reinterpret_cast<const uint8_t*>(base + rva);
    };
    const auto findSig = [&](const char* name) -> uint32_t {
        for (const sigs::Signature& s : sigs::kSignatures) {
            if (std::strcmp(s.name, name) != 0) continue;
            sigs::Pattern p;
            size_t where[2] = {};
            if (!sigs::Parse(s.pattern, p) ||
                sigs::FindAll(reinterpret_cast<const uint8_t*>(base + textBegin), textSize, p,
                              where, 1) != 1) {
                return 0;
            }
            uint32_t rva = 0;
            return sigs::Resolve(reinterpret_cast<const uint8_t*>(base + textBegin), textSize,
                                 textBegin, where[0], s, rva) &&
                           rva < image
                       ? rva
                       : 0;
        }
        return 0;
    };
    g_found = Locate(fetch, findSig);
    const Found& f = g_found;
    const auto said = [](const Piece& p, uint32_t at, bool bySig) {
        Log("%s: %s %s (+0x%X%s)", kName, p.name, at ? "found" : "NOT found", at ? at : p.rva,
            bySig ? ", by its signature" : "");
    };
    said(kBinder, f.binder, f.byBinderSig);
    said(kSiteA, f.siteA, f.byASig);
    said(kSiteB, f.siteB, f.byBSig);
    Log("%s: A %s the binder with the context in rbx; B %s it with the context in rsi", kName,
        f.aCallsBinder ? "calls" : "NOT seen calling", f.bCallsBinder ? "calls" : "NOT seen calling");
    Log("%s: the main view's camera %s (+0x%X); Jin %s (+0x%X)", kName,
        f.mainView ? "found" : "NOT found", f.mainView ? f.mainView : kMainViewRva,
        f.hero ? "found" : "NOT found", f.hero ? f.hero : kHeroRva);
    Log("%s: %d part keys built in (face, hair, masks, helmets and hats); %s", kName,
        static_cast<int>(sizeof(kKeys) / sizeof(kKeys[0])),
        f.skips() ? "his parts can be hidden from the view (hooked when one is)"
                  : "NOT everything found: nothing can be hidden");
    g_installed.store(true, std::memory_order_release);
}

void Poll(const std::wstring& dir) {
    bool exists = false;
    const std::string text = ReadText(dir + L"headwear.txt", &exists);
    bool understood = true;
    Config next = exists ? Parse(text, &understood) : Config{};
    next.hair = next.hair || Exists(dir + L"hide_hair.txt");
    next.mask = next.mask || Exists(dir + L"hide_mask.txt");
    next.helmet = next.helmet || Exists(dir + L"hide_helmet.txt");
    const bool probe = Exists(dir + L"headwear_probe.txt");
    next.probe = next.probe || probe;
    bool changed = false;
    {
        std::lock_guard guard(g_configLock);
        if (!g_said || next != g_config) {
            changed = true;
            const bool probeStarts = next.probe && !g_config.probe;
            g_config = next;
            g_said = true;
            if (probeStarts) g_probeLines = 0;
        }
    }
    if (changed) {
        g_configVersion.fetch_add(1, std::memory_order_release);
        char words[400];
        Describe(next, words, sizeof(words));
        Log("%s: %s%s%s", kName, words, exists ? " (headwear.txt)" : "",
            understood ? "" : "; a word of headwear.txt NOT understood");
    }
    const bool installed = g_installed.load(std::memory_order_acquire);
    if (next.active()) MakeHooks(next);
    g_probe.store(next.probe && installed, std::memory_order_relaxed);
    g_active.store(next.active() && installed, std::memory_order_relaxed);
    if (!next.probe) return;
    const uint64_t now = GetTickCount64();
    if (now - g_lastSummary >= kSummaryMs) {
        g_lastSummary = now;
        const bool table = now - g_lastTable >= kTableMs;
        if (table) g_lastTable = now;
        LogProbe(table);
    }
}

void NoteFirstPerson() {
    g_firstPersonTick.store(GetTickCount64(), std::memory_order_relaxed);
}

}  // namespace tsv::headwear
