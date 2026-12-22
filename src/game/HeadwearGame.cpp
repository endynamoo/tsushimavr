#include "game/HeadwearGame.h"
#include "core/PerfHook.h"  // perf/game-thread
#include "core/SwitchFiles.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "core/SigScan.h"
#include "core/Signatures.h"
#include "feature/Feature.h"
#include "game/BodyViewGame.h"
#include "game/BowViewGame.h"
#include "game/DecapGame.h"  // the flying head's main-view census
#include "game/SliceDraw.h"
#include "platform/SliceProbe.h"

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
safetyhook::MidHook g_siteD;
safetyhook::MidHook g_siteE;
safetyhook::MidHook g_siteAI;  // the instanced twins of A and B (the bow on the back's)
safetyhook::MidHook g_siteBI;
safetyhook::InlineHook g_binder;
std::atomic<bool> g_skipsReady{false};
bool g_skipsFailed = false;  // the control thread's: the hooks were tried and not made
bool g_observeTried = false;  // the control thread's: D and E (the probe's)
bool g_twinsTried = false;    // the control thread's: AI and BI

// Read by the hooks (any render thread).
std::atomic<bool> g_active{false};  // a part hidden, or the probe
std::atomic<bool> g_probe{false};
std::atomic<uint64_t> g_firstPersonTick{0};
std::atomic<uint64_t> g_firstPersonSince{0};  // when the player last started seeing through his eyes

// head_view.txt (Headwear.h HeadView): his whole head out of the view only.
std::atomic<bool> g_headViewOn{true};
std::atomic<float> g_radiusCm{kDefaultRadiusCm};
std::atomic<bool> g_follow{true};  // `follow` (HeadFollow.h): his head on the camera
std::atomic<float> g_neckLimitDeg{kDefaultNeckLimitDeg};
std::atomic<uint64_t> g_lastHeadMain{0};  // a main-view draw of his head seen in first person
std::atomic<float> g_eyeToHeadCm{-1.0f};  // CameraProbe's, each pose through his eyes
std::atomic<uint64_t> g_eyeToHeadTick{0};
std::atomic<uint8_t> g_eyeAt{static_cast<uint8_t>(EyeAt::OnFoot)};  // Headwear.h EyeAt, with it
std::atomic<float> g_placedCm{-1.0f};  // a cutscene from his eyes: the mod's eye to his skull
constexpr uint64_t kEyeToHeadMs = 500;
// The decision's log (2026-12-11, the intro): his head's main-view draws through his eyes,
// left out or left in by the radius, and those of other cameras, since the last line.
std::atomic<uint32_t> g_hvOut{0}, g_hvRadius{0}, g_hvOther{0};
constexpr uint64_t kDecisionLogMs = 10000;
uint64_t g_decisionLogTick = 0;           // the control thread's
EyeAt g_decisionEyeAt = EyeAt::OnFoot;    // the control thread's: the last said
bool g_decisionEyeAtSaid = false;
HeadView g_headView;  // the control thread's
bool g_headViewSaid = false;
HeadViewState g_headViewState = HeadViewState::Waiting;  // the control thread's, for the log
bool g_headViewStateSaid = false;
uint64_t g_headViewWorkingSince = 0;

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
// By site (A, B, D, E): his draws, of them in the main view, skipped.
constexpr int kSites = 4;
const char kSiteNames[kSites] = {'A', 'B', 'D', 'E'};
std::atomic<uint32_t> g_siteJin[kSites] = {}, g_siteMain[kSites] = {}, g_siteSkipped[kSites] = {};
std::atomic<uint32_t> g_headSkipped{0};  // his head's main-view draws skipped (the state's log)
std::atomic<uint32_t> g_faults{0};
std::mutex g_tableLock;
ProbeTable g_table;  // g_tableLock
struct ViewSeen {
    uint64_t view = 0;  // the draw list's camera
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
    uint64_t owner = 0, link = 0, hero = 0, model = 0, view = 0, key = 0;  // view: the camera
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

// `list`: the site's draw list (from its stack slot); its first word is the camera.
void ReadDraw(uintptr_t list, uintptr_t part, uintptr_t mesh, Facts* f) {
    if (list && ReadValue(list, &f->view) && f->view) {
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

// Another person's draw (BodyView.h's hide, 2026-12-10): skipped when he is hidden from the
// view now (BodyViewGame.cpp decides who), the draw is in the main view, through Jin's eyes.
// His shadow and every other pass keep him, as Jin's own head.
bool OtherBody(uintptr_t binding, uintptr_t listSlot) {
    uint64_t owner = 0;
    if (!binding || !g_skipsReady.load(std::memory_order_relaxed) ||
        !ReadValue(binding + kBindingOwner, &owner) || !bodyview::Hidden(owner)) {
        return false;
    }
    const uint64_t now = GetTickCount64();
    if (now - g_firstPersonTick.load(std::memory_order_relaxed) > kFirstPersonMs) return false;
    uintptr_t list = 0;
    uint64_t view = 0, mainCamera = 0;
    int32_t kind = 0;
    if (!ReadValue(listSlot, &list) || !list || !ReadValue(list, &view) || !view) return false;
    ReadValue(view + kCameraKind, &kind);
    if (g_found.mainView) ReadValue(g_base + g_found.mainView, &mainCamera);
    if (PassOf(view, mainCamera, kind, HookConfig().kind) != Pass::Main) return false;
    bodyview::NoteSkipped();
    return true;
}

// The bow or the shield on the back (BowView.h): out of the main view with the head, every other pass the game's.
// `list`: the draw list.
bool StowedDraw(int thing, uintptr_t list, bool twin) {
    uint64_t view = 0, mainCamera = 0;
    int32_t kind = 0;
    if (!list || !ReadValue(list, &view) || !view) return false;
    ReadValue(view + kCameraKind, &kind);
    if (g_found.mainView) ReadValue(g_base + g_found.mainView, &mainCamera);
    const Pass pass = PassOf(view, mainCamera, kind, HookConfig().kind);
    const bool skip =
        pass == Pass::Main && bowview::Out(thing) && g_skipsReady.load(std::memory_order_relaxed) &&
        GetTickCount64() - g_firstPersonTick.load(std::memory_order_relaxed) <= kFirstPersonMs;
    bowview::NoteDraw(thing, static_cast<int>(pass), skip, twin);
    return skip;
}

// --- His worn head pieces' keys, as his model draws them (SetWornKeys) ---------------------------
// Sorted, published under a sequence word (odd while written); the hooks read without a lock and
// take "not known" for a read that crossed a write.
constexpr int kMostWorn = 2048;
std::atomic<uint32_t> g_wornSeq{0};
std::atomic<int> g_wornCount{0};
std::atomic<uint64_t> g_wornKey[kMostWorn];
std::atomic<uint8_t> g_wornPart[kMostWorn];
std::mutex g_wornWrite;
std::atomic<uint32_t> g_wornHits{0};  // his draws whose part only the worn keys knew (the log's)

Part WornPart(uint64_t key) {
    const uint32_t before = g_wornSeq.load(std::memory_order_acquire);
    if (before & 1u) return Part::None;
    int lo = 0, hi = g_wornCount.load(std::memory_order_relaxed);
    Part found = Part::None;
    while (lo < hi) {
        const int mid = lo + (hi - lo) / 2;
        const uint64_t at = g_wornKey[mid].load(std::memory_order_relaxed);
        if (at == key) {
            found = static_cast<Part>(g_wornPart[mid].load(std::memory_order_relaxed));
            break;
        }
        if (at < key) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    std::atomic_thread_fence(std::memory_order_acquire);
    return g_wornSeq.load(std::memory_order_relaxed) == before ? found : Part::None;
}

// One draw at a site (0 A, 1 B, 2 D, 3 E): true to skip it (set ZF on the game's je for an
// empty mesh). `record`: the 0x80-byte draw record; `listSlot`: where the site keeps its draw
// list (Headwear.h ListSlot).
// D and E are read only (`observe`): their lists carry their own matrices (+0x600, +0x580), so
// they may be shadow lists whose camera word is the main camera; never skipped there.
bool Decide(int site, uintptr_t record, uintptr_t listSlot, bool observe = false) {
    uintptr_t binding = 0, part = 0, mesh = 0;
    if (!ReadValue(record + kRecordBinding, &binding)) return false;
    if (const int stowed = bowview::StowedThing(binding); stowed >= 0) {
        uintptr_t stowedList = 0;
        return !observe && ReadValue(listSlot, &stowedList) && StowedDraw(stowed, stowedList, false);
    }
    Facts f;
    if (!ReadJin(binding, &f)) return !observe && OtherBody(binding, listSlot);
    if (!ReadValue(record + kRecordPart, &part) || !ReadValue(part, &mesh)) return false;
    const Config& c = HookConfig();
    const uint8_t jin = MatchJin(f.owner, f.link, f.hero, f.model);
    uintptr_t list = 0;
    ReadValue(listSlot, &list);
    ReadDraw(list, part, mesh, &f);
    uint64_t mainCamera = 0;
    if (g_found.mainView) ReadValue(g_base + g_found.mainView, &mainCamera);
    const uint64_t now = GetTickCount64();
    Draw d;
    d.jin = jin;
    d.pass = PassOf(f.view, mainCamera, f.kind, c.kind);
    d.part = PartOf(c, f.key);
    if (d.part == Part::None && f.key) {
        d.part = WornPart(f.key);  // a head piece of his model the built-in table does not have
        if (d.part != Part::None) g_wornHits.fetch_add(1, std::memory_order_relaxed);
    }
    d.firstPerson = now - g_firstPersonTick.load(std::memory_order_relaxed) <= kFirstPersonMs;
    HeadView radius;
    radius.radiusCm = g_radiusCm.load(std::memory_order_relaxed);
    const bool eyeFresh = now - g_eyeToHeadTick.load(std::memory_order_relaxed) <= kEyeToHeadMs;
    const float eyeToHead = eyeFresh ? g_eyeToHeadCm.load(std::memory_order_relaxed) : -1.0f;
    const EyeAt at = eyeFresh ? static_cast<EyeAt>(g_eyeAt.load(std::memory_order_relaxed))
                              : EyeAt::OnFoot;
    d.nearHead = NearHead(radius, eyeToHead, at);
    const bool skip = !observe && g_skipsReady.load(std::memory_order_relaxed) && Skip(c, d);
    // head_view.txt's health: his head's draw in the main view through his eyes was found (and
    // skipped, or left for the radius). Without it the old collapse comes back (Headwear.h).
    const bool head = c.head && !c.off && d.pass == Pass::Main && d.firstPerson &&
                      d.part != Part::None && Hides(c, d.part);
    if (head && !observe && g_skipsReady.load(std::memory_order_relaxed)) {
        g_lastHeadMain.store(now, std::memory_order_relaxed);
        if (skip) g_headSkipped.fetch_add(1, std::memory_order_relaxed);
        (skip ? g_hvOut : g_hvRadius).fetch_add(1, std::memory_order_relaxed);
    } else if (!observe && c.head && !c.off && d.jin && d.pass == Pass::Other && d.firstPerson &&
               d.part != Part::None && Hides(c, d.part)) {
        g_hvOther.fetch_add(1, std::memory_order_relaxed);  // the log's: another camera's
    }
    if (g_probe.load(std::memory_order_relaxed)) {
        g_jinDraws[static_cast<int>(d.pass)].fetch_add(1, std::memory_order_relaxed);
        g_siteJin[site].fetch_add(1, std::memory_order_relaxed);
        if (d.pass == Pass::Main) g_siteMain[site].fetch_add(1, std::memory_order_relaxed);
        if (skip) g_siteSkipped[site].fetch_add(1, std::memory_order_relaxed);
        NoteProbe(f, jin, d.pass, d.part, skip);
    }
    if (skip) g_skipped.fetch_add(1, std::memory_order_relaxed);
    return skip;
}

uintptr_t Slot(const SafetyHookContext& ctx, const ListSlot& slot) {
    return static_cast<uintptr_t>((slot.fromRbp ? ctx.rbp : ctx.rsp) + slot.offset);
}

// slice.txt's probe (SliceProbe.h): every record at A and B, read only.
uintptr_t MainCameraAt() {
    return g_found.mainView ? g_base + g_found.mainView : 0;
}

// The flying head's pass test (HeadwearGame.h WatchDraws, SitePass): this thread's last record.
std::atomic<bool> g_watchDraws{false};
thread_local uintptr_t t_siteBinding = 0, t_sitePart = 0;
thread_local int t_sitePass = 0;
void NoteSite(uintptr_t record, uintptr_t listSlot) {
    uintptr_t binding = 0, part = 0, list = 0;
    uint64_t view = 0, mainCamera = 0;
    int32_t kind = 0;
    if (!ReadValue(record + kRecordBinding, &binding) || !ReadValue(record + kRecordPart, &part)) {
        t_siteBinding = 0;
        return;
    }
    if (ReadValue(listSlot, &list) && list && ReadValue(list, &view) && view) ReadValue(view + kCameraKind, &kind);
    if (g_found.mainView) ReadValue(g_base + g_found.mainView, &mainCamera);
    const Pass pass = PassOf(view, mainCamera, kind, HookConfig().kind);
    t_siteBinding = binding;
    t_sitePart = part;
    t_sitePass = pass == Pass::Main ? 1 : pass == Pass::Shadow ? 2 : 3;
    decap::fragment::NoteSiteRecord(binding, part, t_sitePass);
}

// A: the record rdi (binding rcx, part r15, mesh r13 loaded from it), the list at [rsp+0x78].
void OnSiteA(SafetyHookContext& ctx) {
    if (g_watchDraws.load(std::memory_order_relaxed)) NoteSite(ctx.rdi, Slot(ctx, kListA));
    if (sliceprobe::Probing()) sliceprobe::OnSite(0, ctx.rdi, Slot(ctx, kListA), MainCameraAt());
    if (g_active.load(std::memory_order_relaxed)) {
        if (g_probe.load(std::memory_order_relaxed)) g_drawsA.fetch_add(1, std::memory_order_relaxed);
        if (Decide(0, ctx.rdi, Slot(ctx, kListA))) {
            ctx.rflags |= kZeroFlag;
            return;
        }
    }
    // A cut man's part (SliceDraw.h): his pieces' mesh in its place, by this thread's copy of the record.
    if (!slicedraw::Active()) return;
    slicedraw::Swapped to;
    const slicedraw::Swap swap = slicedraw::OnSite(ctx.rdi, &to);
    if (swap == slicedraw::Swap::Empty) ctx.rflags |= kZeroFlag;
    if (swap != slicedraw::Swap::Mesh) return;
    ctx.rdi = to.record;
    ctx.r15 = to.part;
    ctx.r13 = to.mesh;
    ctx.rflags &= ~static_cast<uintptr_t>(kZeroFlag);
}

// B: the record r15 (binding r13, part rdi, mesh rax), the list at [rbp-0x80].
void OnSiteB(SafetyHookContext& ctx) {
    if (g_watchDraws.load(std::memory_order_relaxed)) NoteSite(ctx.r15, Slot(ctx, kListB));
    if (sliceprobe::Probing()) sliceprobe::OnSite(1, ctx.r15, Slot(ctx, kListB), MainCameraAt());
    if (g_active.load(std::memory_order_relaxed)) {
        if (g_probe.load(std::memory_order_relaxed)) g_drawsB.fetch_add(1, std::memory_order_relaxed);
        if (Decide(1, ctx.r15, Slot(ctx, kListB))) {
            ctx.rflags |= kZeroFlag;
            return;
        }
    }
    // As at A; the site has kept the part at [rbp-0x70] and the mesh at [rsp+0x78] too.
    if (!slicedraw::Active()) return;
    slicedraw::Swapped to;
    const slicedraw::Swap swap = slicedraw::OnSite(ctx.r15, &to);
    if (swap == slicedraw::Swap::Empty) ctx.rflags |= kZeroFlag;
    if (swap != slicedraw::Swap::Mesh) return;
    if (!slicedraw::SiteBKeeps(ctx.rbp, ctx.rsp, ctx.rdi, ctx.rax, to)) return;
    ctx.r15 = to.record;
    ctx.rdi = to.part;
    ctx.rax = to.mesh;
    ctx.rflags &= ~static_cast<uintptr_t>(kZeroFlag);
}

// AI and BI, the instanced twins (Headwear.h kSiteAI): only the bow on the back is ever skipped, so
// every other record costs one read and a compare. AI: the record rcx, the list r8.
void OnSiteAI(SafetyHookContext& ctx) {
    uintptr_t binding = 0;
    if (!ReadValue(ctx.rcx + kRecordBinding, &binding)) return;
    const int stowed = bowview::StowedThing(binding);
    if (stowed >= 0 && StowedDraw(stowed, ctx.r8, true)) {
        ctx.rflags |= kZeroFlag;
    }
}

// BI: the binding r13, the list at [rbp-0x20].
void OnSiteBI(SafetyHookContext& ctx) {
    uintptr_t list = 0;
    const int stowed = bowview::StowedThing(ctx.r13);
    if (stowed >= 0 && ReadValue(ctx.rbp + kSiteBIListAt, &list) && StowedDraw(stowed, list, true)) {
        ctx.rflags |= kZeroFlag;
    }
}

// D: the record rdi (part r12, mesh rax), the list at [rsp+0x60]. The probe's only.
void OnSiteD(SafetyHookContext& ctx) {
    if (!g_probe.load(std::memory_order_relaxed)) return;
    Decide(2, ctx.rdi, Slot(ctx, kListD), true);
}

// E: the record r13 (mesh rdi), the list at [rsp+0x70]. The probe's only.
void OnSiteE(SafetyHookContext& ctx) {
    if (!g_probe.load(std::memory_order_relaxed)) return;
    Decide(3, ctx.r13, Slot(ctx, kListE), true);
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
    // slice.txt's probe: the enemy's constant block, from the context slots around the call.
    if (sliceprobe::HisBinding(binding)) {
        uint64_t before[2] = {};
        sliceprobe::BinderBefore(context, before);
        g_binder.unsafe_call<void>(context, renderer, binding, extra, part, mesh, moving, origin);
        sliceprobe::BinderAfter(context, before);
        return;
    }
    g_binder.unsafe_call<void>(context, renderer, binding, extra, part, mesh, moving, origin);
}

// Each hook is tried once (the control thread).
void MakeHooks(const Config& c) {
    if (!g_installed.load(std::memory_order_acquire)) return;
    if (!g_skipsTried && g_found.skips()) {
        g_skipsTried = true;
        g_siteA = safetyhook::create_mid(reinterpret_cast<void*>(g_base + g_found.siteA), TSV_PERF_MID(OnSiteA, "HeadwearGame: OnSiteA"));
        g_siteB = safetyhook::create_mid(reinterpret_cast<void*>(g_base + g_found.siteB), TSV_PERF_MID(OnSiteB, "HeadwearGame: OnSiteB"));
        const bool both = g_siteA && g_siteB;
        if (!both) {
            g_siteA = {};
            g_siteB = {};
        }
        g_skipsReady.store(both, std::memory_order_release);
        g_skipsFailed = !both;
        Log("%s: the empty-mesh skips A +0x%X, B +0x%X %s", kName, g_found.siteA, g_found.siteB,
            both ? "hooked: his parts can be left out of the view"
                 : "NOT hooked: nothing is hidden");
    }
    // The instanced twins, only for a bow that needs them (BowView.h NeedsTwins).
    if (!g_twinsTried && bowview::TwinsWanted() && g_skipsReady.load(std::memory_order_acquire)) {
        g_twinsTried = true;
        if (g_found.twins()) {
            g_siteAI = safetyhook::create_mid(reinterpret_cast<void*>(g_base + g_found.siteAI), TSV_PERF_MID(OnSiteAI, "HeadwearGame: OnSiteAI"));
            g_siteBI = safetyhook::create_mid(reinterpret_cast<void*>(g_base + g_found.siteBI), TSV_PERF_MID(OnSiteBI, "HeadwearGame: OnSiteBI"));
        }
        Log("%s: the instanced draw lists AI +0x%X %s, BI +0x%X %s: the bow on the back's rigid parts",
            kName, g_found.siteAI, g_siteAI ? "hooked" : "NOT hooked", g_found.siteBI,
            g_siteBI ? "hooked" : "NOT hooked");
    }
    // D and E, read only, for the probe: whether his head is drawn through other draw lists.
    if (c.probe && !g_observeTried && g_skipsReady.load(std::memory_order_acquire)) {
        g_observeTried = true;
        if (g_found.observeD()) {
            g_siteD = safetyhook::create_mid(reinterpret_cast<void*>(g_base + g_found.siteD), TSV_PERF_MID(OnSiteD, "HeadwearGame: OnSiteD"));
        }
        if (g_found.observeE()) {
            g_siteE = safetyhook::create_mid(reinterpret_cast<void*>(g_base + g_found.siteE), TSV_PERF_MID(OnSiteE, "HeadwearGame: OnSiteE"));
        }
        Log("%s: the probe's read-only hooks on the draw lists D +0x%X %s, E +0x%X %s", kName,
            g_found.siteD, g_siteD ? "made" : "NOT made", g_found.siteE,
            g_siteE ? "made" : "NOT made");
    }
    if ((c.probe || sliceprobe::Wanted()) && !g_binderTried && g_found.probe()) {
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
                v.view == mainView ? " (the main camera)" : "", v.draws));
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
        char sites[200] = {};
        size_t used = 0;
        for (int i = 0; i < kSites && used + 48 < sizeof(sites); ++i) {
            used += static_cast<size_t>(std::snprintf(
                sites + used, sizeof(sites) - used, "%s%c his %u main %u skipped %u",
                i ? ", " : "", kSiteNames[i], g_siteJin[i].exchange(0), g_siteMain[i].exchange(0),
                g_siteSkipped[i].exchange(0)));
        }
        Log("%s probe: by site: %s; head view %s, eye to his skull %.0f cm", kName, sites,
            HeadViewStateName(g_headViewState), g_eyeToHeadCm.load(std::memory_order_relaxed));
    }
    if (ProbeLine()) {
        Log("%s probe: draws at A %u, B %u; his: main %u, shadow %u, other %u; skipped %u; "
            "first person %s; Jin 0x%llX, the main camera 0x%llX; %d keys%s; his cameras: %s",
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

// head_view.txt's state now (any thread): Headwear.h HeadViewStateOf.
HeadViewState StateNow() {
    HeadView hv;
    hv.on = g_headViewOn.load(std::memory_order_relaxed);
    const uint64_t now = GetTickCount64();
    const bool firstPerson =
        now - g_firstPersonTick.load(std::memory_order_relaxed) <= kFirstPersonMs;
    return HeadViewStateOf(hv, g_skipsReady.load(std::memory_order_relaxed), now,
                           g_lastHeadMain.load(std::memory_order_relaxed),
                           firstPerson ? g_firstPersonSince.load(std::memory_order_relaxed) : 0);
}

// The state's log (the control thread): each change, loud when the old collapse comes back.
// Before the hooks are tried "not hooked" is only waiting; outside his eyes waiting is not news.
void NoteHeadViewState() {
    HeadViewState state = StateNow();
    if (state == HeadViewState::NotHooked && !g_skipsFailed && g_found.skips()) {
        state = HeadViewState::Waiting;
    }
    if (g_headViewStateSaid && state == g_headViewState) return;
    const uint64_t now = GetTickCount64();
    const HeadViewState was = g_headViewState;
    const bool first = !g_headViewStateSaid;
    g_headViewState = state;
    g_headViewStateSaid = true;
    switch (state) {
        case HeadViewState::Working:
            g_headViewWorkingSince = now;
            Log("%s: head view WORKING: his head's draws in the main view are found and left out "
                "(%u so far); the old head collapse is OFF, his shadow keeps his head",
                kName, g_headSkipped.load(std::memory_order_relaxed));
            break;
        case HeadViewState::Lost:
            Log("HEAD VIEW FALLBACK: %s: through his eyes for over %llu ms and no main-view draw "
                "of his head found%s: the old joint collapse is ON (his shadow has no head). To "
                "see why: head_view.txt with the word probe",
                kName, static_cast<unsigned long long>(kHeadSeenMs),
                was == HeadViewState::Working ? " (it was working)" : "");
            break;
        case HeadViewState::NotHooked:
            Log("HEAD VIEW FALLBACK: %s: the draw skips are not hooked: the old joint collapse is "
                "ON (his shadow has no head)",
                kName);
            break;
        case HeadViewState::Off:
            Log("%s: head view off: show_head.txt decides (the old collapse without it)", kName);
            break;
        case HeadViewState::Waiting:
            if (!first && was == HeadViewState::Working) {
                Log("%s: head view waiting: not through his eyes now (it worked %llu ms)", kName,
                    static_cast<unsigned long long>(now - g_headViewWorkingSince));
            }
            break;
    }
}

// The decision's log (the control thread): where the eye is when it changes through his eyes
// (the radius applies on foot only, Headwear.h EyeAt), and every 10 s through his eyes what was
// left out, left in by the radius, or drawn by another camera.
void LogHeadViewDecision() {
    const uint64_t now = GetTickCount64();
    const bool firstPerson =
        now - g_firstPersonTick.load(std::memory_order_relaxed) <= kFirstPersonMs;
    const bool eyeFresh = now - g_eyeToHeadTick.load(std::memory_order_relaxed) <= kEyeToHeadMs;
    if (!firstPerson || !eyeFresh || !g_headViewOn.load(std::memory_order_relaxed)) return;
    const EyeAt at = static_cast<EyeAt>(g_eyeAt.load(std::memory_order_relaxed));
    const float cm = g_eyeToHeadCm.load(std::memory_order_relaxed);
    const float placed = g_placedCm.load(std::memory_order_relaxed);
    const float radius = g_radiusCm.load(std::memory_order_relaxed);
    char where[96];
    if (at == EyeAt::Cutscene && placed >= 0.0f) {
        std::snprintf(where, sizeof(where), "; %.0f cm as the mod places it", placed);
    } else {
        where[0] = '\0';
    }
    if (!g_decisionEyeAtSaid || at != g_decisionEyeAt) {
        g_decisionEyeAtSaid = true;
        g_decisionEyeAt = at;
        Log("%s: head view: the eye is %s: %s; the eye %.0f cm from his skull as the view reads "
            "it%s",
            kName, EyeAtName(at),
            RadiusApplies(at) && radius > 0.0f
                ? "his head is left out within the radius"
                : "his head is left out at any distance (the radius is for room scale on foot)",
            cm, where);
    }
    if (now - g_decisionLogTick < kDecisionLogMs) return;
    const uint32_t out = g_hvOut.exchange(0, std::memory_order_relaxed);
    const uint32_t kept = g_hvRadius.exchange(0, std::memory_order_relaxed);
    const uint32_t other = g_hvOther.exchange(0, std::memory_order_relaxed);
    const uint32_t worn = TakeWornHits();
    const uint64_t since = g_decisionLogTick;
    g_decisionLogTick = now;
    if (!since || (at == EyeAt::OnFoot && !kept && !other && !worn)) return;  // nothing to tell
    Log("%s: head view (%s): in %.0f s %u of his head's main-view draws left out, %u left in by "
        "the radius (%.0f cm), %u by other cameras; %u draw(s) known only by the worn keys (the "
        "creator's); the eye %.0f cm from his skull as the view reads it%s",
        kName, EyeAtName(at), (now - since) * 0.001f, out, kept, radius, other, worn, cm, where);
}

}  // namespace

bool CollapseHead(bool showHead) {
    return tsv::headwear::CollapseHead(showHead, StateNow(),
                                       g_lastHeadMain.load(std::memory_order_relaxed) != 0);
}

bool SkipsReady() { return g_skipsReady.load(std::memory_order_acquire); }

bool HeadLeftOut() {
    const Config& c = HookConfig();
    const uint64_t now = GetTickCount64();
    if (!c.head || c.off || !SkipsReady() ||
        now - g_firstPersonTick.load(std::memory_order_relaxed) > kFirstPersonMs) {
        return false;
    }
    const bool eyeFresh = now - g_eyeToHeadTick.load(std::memory_order_relaxed) <= kEyeToHeadMs;
    HeadView radius;
    radius.radiusCm = g_radiusCm.load(std::memory_order_relaxed);
    return NearHead(radius, eyeFresh ? g_eyeToHeadCm.load(std::memory_order_relaxed) : -1.0f,
                    eyeFresh ? static_cast<EyeAt>(g_eyeAt.load(std::memory_order_relaxed))
                             : EyeAt::OnFoot);
}

bool HeadViewWorking() {
    return StateNow() == HeadViewState::Working;
}

bool HeadFollow(float* neckLimitDeg) {
    if (neckLimitDeg) *neckLimitDeg = g_neckLimitDeg.load(std::memory_order_relaxed);
    return g_headViewOn.load(std::memory_order_relaxed) &&
           g_follow.load(std::memory_order_relaxed);
}

void NoteEyeToHead(float cm, EyeAt at, float placedCm) {
    g_eyeToHeadCm.store(cm, std::memory_order_relaxed);
    g_eyeAt.store(static_cast<uint8_t>(at), std::memory_order_relaxed);
    g_placedCm.store(placedCm, std::memory_order_relaxed);
    g_eyeToHeadTick.store(GetTickCount64(), std::memory_order_relaxed);
}

void WatchDraws(bool on) { g_watchDraws.store(on, std::memory_order_relaxed); }

int SitePass(uintptr_t binding, uintptr_t part) {
    return binding && t_siteBinding == binding && t_sitePart == part ? t_sitePass : 0;
}

bool SitesWatchable() { return g_skipsReady.load(std::memory_order_acquire) && g_found.mainView != 0; }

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
    said(kSiteD, f.siteD, f.byDSig);
    said(kSiteE, f.siteE, f.byESig);
    said(kSiteAI, f.siteAI, f.byAISig);
    said(kSiteBI, f.siteBI, f.byBISig);
    Log("%s: the draw list's camera at each site (its next-record path): A %s, B %s, D %s, E %s",
        kName, f.aList ? "found" : "NOT found", f.bList ? "found" : "NOT found",
        f.dList ? "found" : "NOT found", f.eList ? "found" : "NOT found");
    Log("%s: the main camera %s (+0x%X); Jin %s (+0x%X)", kName,
        f.mainView ? "found" : "NOT found", f.mainView ? f.mainView : kMainViewRva,
        f.hero ? "found" : "NOT found", f.hero ? f.hero : kHeroRva);
    Log("%s: %d part keys built in (face, hair, masks, helmets and hats); %s", kName,
        static_cast<int>(sizeof(kKeys) / sizeof(kKeys[0])),
        f.skips() ? "his parts can be hidden from the view (hooked when one is)"
                  : "NOT everything found: nothing can be hidden");
    if (!f.skips()) {
        Log("HEAD VIEW FALLBACK: %s: the game's draw sites were NOT all found (another game "
            "build?): his head is hidden by the old joint collapse, and his shadow has no head",
            kName);
    }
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
    // head_view.txt: on without the file (Headwear.h HeadView).
    bool hvExists = false;
    const std::string hvText = ReadText(dir + L"head_view.txt", &hvExists);
    const HeadView hv = hvExists ? ParseHeadView(hvText) : HeadView{};
    // Other people's bodies against the view (BodyView.h): its words in the same file.
    bodyview::SetFile(hvExists, hvText);
    if (!g_headViewSaid || hv != g_headView) {
        g_headViewSaid = true;
        g_headView = hv;
        char radius[64];
        if (hv.radiusCm > 0.0f) {
            std::snprintf(radius, sizeof(radius), "while the eye is within %.0f cm of his skull",
                          hv.radiusCm);
        } else {
            std::snprintf(radius, sizeof(radius), "at any distance");
        }
        char follow[96];
        if (hv.on && hv.follow) {
            std::snprintf(follow, sizeof(follow),
                          "; his head follows the headset (neck limit %.0f deg)", hv.neckLimitDeg);
        } else {
            std::snprintf(follow, sizeof(follow), "%s",
                          hv.on ? "; his head does NOT follow the headset (follow off)" : "");
        }
        Log("%s: head view %s%s%s%s%s%s", kName,
            hv.on ? "ON: his face, eyes, hair, mask and helmet left out of the main view only "
                    "(his shadow keeps them), "
                  : "OFF (show_head.txt decides, as before)",
            hv.on ? radius : "", follow, hv.probe ? "; the probe on" : "",
            hvExists ? " (head_view.txt)" : " (the default)",
            hv.unknown ? "; a word of head_view.txt NOT understood" : "");
    }
    bowview::SetOn(hv.on && hv.bow);  // the bow on the back goes with the head (BowView.h)
    g_headViewOn.store(hv.on, std::memory_order_relaxed);
    g_radiusCm.store(hv.radiusCm, std::memory_order_relaxed);
    g_follow.store(hv.follow, std::memory_order_relaxed);
    g_neckLimitDeg.store(hv.neckLimitDeg, std::memory_order_relaxed);
    next.head = next.head || hv.on;
    next.probe = next.probe || hv.probe;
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
    const bool bodies = bodyview::HideWanted();  // other people's hide needs the skips too
    if (next.active() || bodies || sliceprobe::Wanted() || slicedraw::Wanted()) MakeHooks(next);
    sliceprobe::Poll(MainCameraAt());
    g_probe.store(next.probe && installed, std::memory_order_relaxed);
    g_active.store((next.active() || bodies) && installed, std::memory_order_relaxed);
    NoteHeadViewState();
    LogHeadViewDecision();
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
    const uint64_t now = GetTickCount64();
    const uint64_t last = g_firstPersonTick.exchange(now, std::memory_order_relaxed);
    if (now - last > kFirstPersonMs) g_firstPersonSince.store(now, std::memory_order_relaxed);
}

void LeaveFirstPerson() { g_firstPersonTick.store(0, std::memory_order_relaxed); }

int SetWornKeys(const uint64_t* keys, const Part* parts, int count) {
    std::vector<std::pair<uint64_t, Part>> rows;
    for (int i = 0; i < count; ++i) {
        if (keys[i] && parts[i] != Part::None) rows.emplace_back(keys[i], parts[i]);
    }
    std::sort(rows.begin(), rows.end());
    rows.erase(std::unique(rows.begin(), rows.end(),
                           [](const auto& a, const auto& b) { return a.first == b.first; }),
               rows.end());
    if (rows.size() > static_cast<size_t>(kMostWorn)) rows.resize(kMostWorn);
    int unknown = 0;
    {
        std::lock_guard lock(g_wornWrite);
        g_wornSeq.fetch_add(1, std::memory_order_acq_rel);  // odd: being written
        std::atomic_thread_fence(std::memory_order_release);
        for (size_t i = 0; i < rows.size(); ++i) {
            g_wornKey[i].store(rows[i].first, std::memory_order_relaxed);
            g_wornPart[i].store(static_cast<uint8_t>(rows[i].second), std::memory_order_relaxed);
            if (BuiltInPart(rows[i].first) == Part::None) ++unknown;
        }
        g_wornCount.store(static_cast<int>(rows.size()), std::memory_order_relaxed);
        g_wornSeq.fetch_add(1, std::memory_order_release);  // even: done
    }
    return unknown;
}

uint32_t TakeWornHits() { return g_wornHits.exchange(0, std::memory_order_relaxed); }

// The feature table's row (docs/FEATURE-BASE.md P3): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "headwear"; }
    // Jin's hair, mask and helmet in the view only: the empty-mesh skips.
    bool Install(const feature::InstallCtx& c) override {
        headwear::Install(c.base);
        return true;
    }
    // The control thread's reads of this feature's files (P7), at its points (Features.cpp
    // `.reads`), moved from the hub as they were.
    void ReadSwitch(const feature::SwitchView& v) override {
        // Jin's hair, mask and helmet left out of the view only, his shadow keeping them, and
        // the read-only probe (HeadwearGame.h): the launcher's three files, headwear.txt and
        // headwear_probe.txt.
        headwear::Poll(v.Dir());
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::headwear
