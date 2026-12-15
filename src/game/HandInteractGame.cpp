#include "game/HandInteractGame.h"
#include "core/PerfHook.h"  // perf/game-thread

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "core/SigScan.h"
#include "feature/Feature.h"
#include "game/WalkupGame.h"

namespace tsv::handinteract {
namespace {

using namespace game;
constexpr int kMostClass = 0x1000;

constexpr int kSlots = 64;
constexpr int kRing = 64;
constexpr float kNear = 2000.0f;  // cm: farther interacts are not in the scene

uintptr_t g_base = 0;
uintptr_t g_imageEnd = 0;
bool g_names = false;
std::atomic<bool> g_hooked{false};
SafetyHookMid g_hook;

// The hook's side (any game thread): the interacts that changed state.
struct alignas(16) Slot {
    std::atomic<uintptr_t> object{0};
    std::atomic<int> state{-1};
};
Slot g_slots[kSlots];
std::atomic<uint32_t> g_lostSlots{0};
struct Change {
    std::atomic<uintptr_t> object{0};
    std::atomic<int> from{-1};
    std::atomic<int> to{-1};
};
Change g_ring[kRing];
std::atomic<uint32_t> g_ringNext{0};

std::mutex g_configLock;
Config g_config;  // g_configLock

std::mutex g_sceneLock;
Scene g_scene;          // g_sceneLock
uint64_t g_sceneTick = 0;

// auto_traverse.txt (AutoTraverse.h).
namespace tr = autotraverse;
std::mutex g_traverseLock;
tr::Config g_traverse;  // g_traverseLock; on without the file
bool g_dataOk = false;  // the SInteractData accessor's bytes as expected: the facts can be read
using SetStateFn = void(__fastcall*)(uintptr_t interact, int state);
using SetHiddenFn = void(__fastcall*)(uintptr_t interact, bool hidden);
SetStateFn g_setState = nullptr;
SetHiddenFn g_setHidden = nullptr;
std::atomic<uintptr_t> g_setStateWant{0};
std::atomic<uintptr_t> g_takenNote{0};
bool g_hideBreaks = false;  // hiding took a prompt away once: not tried again

// No C++ objects here: it must not need unwinding.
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
bool ReadValue(uintptr_t address, T* out) {
    return Read(address, out, sizeof(T));
}

bool InImage(uintptr_t p) {
    return g_base && p >= g_base + 0x1000 && p < g_imageEnd;
}

void OnNotify(safetyhook::Context& ctx) {
    const uintptr_t object = ctx.rcx;
    const int from = static_cast<int>(static_cast<uint32_t>(ctx.rdx));
    int to = -1;
    if (!ReadValue(object + kState, &to)) return;
    const uint32_t at = g_ringNext.fetch_add(1, std::memory_order_relaxed) % kRing;
    g_ring[at].object.store(0, std::memory_order_relaxed);
    g_ring[at].from.store(from, std::memory_order_relaxed);
    g_ring[at].to.store(to, std::memory_order_relaxed);
    g_ring[at].object.store(object, std::memory_order_release);
    for (Slot& s : g_slots) {
        if (s.object.load(std::memory_order_acquire) == object) {
            s.state.store(to, std::memory_order_release);
            return;
        }
    }
    if (to == -1) return;
    for (Slot& s : g_slots) {
        uintptr_t empty = 0;
        if (s.object.load(std::memory_order_relaxed) == 0 &&
            s.object.compare_exchange_strong(empty, object, std::memory_order_acq_rel)) {
            s.state.store(to, std::memory_order_release);
            return;
        }
    }
    g_lostSlots.fetch_add(1, std::memory_order_relaxed);
}

bool ImageBounds(uintptr_t base, uint32_t* textBegin, uint32_t* textSize, uint32_t* image) {
    IMAGE_DOS_HEADER dos{};
    if (!ReadValue(base, &dos) || dos.e_magic != IMAGE_DOS_SIGNATURE) return false;
    IMAGE_NT_HEADERS64 nt{};
    const uintptr_t ntAt = base + static_cast<uint32_t>(dos.e_lfanew);
    if (!ReadValue(ntAt, &nt) || nt.Signature != IMAGE_NT_SIGNATURE) return false;
    *image = nt.OptionalHeader.SizeOfImage;
    const uintptr_t sections = ntAt + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) +
                               nt.FileHeader.SizeOfOptionalHeader;
    for (int i = 0; i < nt.FileHeader.NumberOfSections; ++i) {
        IMAGE_SECTION_HEADER s{};
        if (!ReadValue(sections + i * sizeof(IMAGE_SECTION_HEADER), &s)) return false;
        if (std::memcmp(s.Name, ".text\0\0\0", 8) == 0) {
            *textBegin = s.VirtualAddress;
            *textSize = s.Misc.VirtualSize;
            return true;
        }
    }
    return false;
}

bool Matches(uintptr_t at, const sigs::Pattern& p) {
    for (size_t i = 0; i < p.bytes.size(); ++i) {
        uint8_t b = 0;
        if (!ReadValue(at + i, &b)) return false;
        if (p.keep[i] && b != p.bytes[i]) return false;
    }
    return true;
}

// The game's own functions, on the game's thread. No C++ objects here: it must not need unwinding.
bool CallSetState(uintptr_t object, int state) {
    __try {
        g_setState(object, state);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool CallSetHidden(uintptr_t object, bool hidden) {
    __try {
        g_setHidden(object, hidden);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// --- Classes ------------------------------------------------------------------------------------

// The two vtables whose slot 62 is the notifier (CInteract's, and class 0xD0's) [static,
// 2026-12-15]: known by their place even when the getter does not read.
constexpr uint32_t kOtherInteractVtable = 0x120CC58;

// A getter `mov eax, id; ret`, or a `jmp` to one (one hop). -1 if not one.
int GetterId(uintptr_t getter) {
    uint8_t code[6] = {};
    if (!InImage(getter) || !Read(getter, code, sizeof(code))) return -1;
    if (code[0] == 0xE9) {
        int32_t rel = 0;
        std::memcpy(&rel, code + 1, 4);
        const uintptr_t to = getter + 5 + static_cast<intptr_t>(rel);
        if (!InImage(to) || !Read(to, code, sizeof(code))) return -1;
    }
    if (code[0] != 0xB8 || code[5] != 0xC3) return -1;
    int32_t id = 0;
    std::memcpy(&id, code + 1, 4);
    return id >= 0 && id < kMostClass ? id : -1;
}

// The object's class id from its vtable's slot 8 (`mov eax, id; ret`), or from its vtable's place
// for the interacts' own two; -1 if neither (walkup.txt `probe` logs why: ProbeClass).
int ClassOf(uintptr_t object, uintptr_t* vtableOut = nullptr) {
    uintptr_t vtable = 0, getter = 0;
    if (!ReadValue(object, &vtable) || !InImage(vtable)) return -1;
    int id = ReadValue(vtable + 8 * 8, &getter) ? GetterId(getter) : -1;
    if (id < 0 && vtable == g_base + kInteractVtable) id = kInteractClass;
    if (id < 0 && vtable == g_base + kOtherInteractVtable) id = 0xD0;
    if (id < 0) return -1;
    if (vtableOut) *vtableOut = vtable;
    return id;
}

// walkup.txt `probe` (docs/WALKUP-INTERACTIONS.md section 6 probe 2): why a live prompt's class
// does not read, once per vtable (at most 8): its vtable, slots 0..9, slot 8's first bytes, the
// RTTI name if its vtable has one.
void ProbeClass(uintptr_t object) {
    static uintptr_t seen[8] = {};
    static int count = 0;
    uintptr_t vtable = 0;
    if (!ReadValue(object, &vtable)) return;
    for (int i = 0; i < count; ++i) {
        if (seen[i] == vtable) return;
    }
    if (count >= 8) return;
    seen[count++] = vtable;
    const auto rva = [](uintptr_t p) -> unsigned long long {
        return InImage(p) ? static_cast<unsigned long long>(p - g_base) : static_cast<unsigned long long>(p);
    };
    char slots[400] = {};
    size_t used = 0;
    for (int s = 0; s < 10 && used < sizeof(slots); ++s) {
        uintptr_t f = 0;
        ReadValue(vtable + s * 8, &f);
        used += static_cast<size_t>(std::snprintf(slots + used, sizeof(slots) - used, "%s%d +0x%llX",
                                                  s ? ", " : "", s, rva(f)));
    }
    uintptr_t getter = 0;
    uint8_t code[8] = {};
    const bool read = ReadValue(vtable + 8 * 8, &getter) && Read(getter, code, sizeof(code));
    char rtti[96] = "none";
    uintptr_t col = 0;
    uint32_t type = 0;
    if (ReadValue(vtable - 8, &col) && InImage(col) && ReadValue(col + 0xC, &type) && type &&
        InImage(g_base + type)) {
        char name[80] = {};
        if (Read(g_base + type + 0x10, name, sizeof(name) - 1)) {
            name[sizeof(name) - 1] = 0;
            std::snprintf(rtti, sizeof(rtti), "%s", name);
        }
    }
    uintptr_t parent = 0;
    const int parentClass = ReadValue(object + kParent, &parent) ? ClassOf(parent) : -2;
    Log("%s: class probe: interact %llX's vtable %s0x%llX (%s); slots %s; slot 8's code %s%02X %02X "
        "%02X %02X %02X %02X %02X %02X; RTTI %s; parent class %d",
        walkup::kName, static_cast<unsigned long long>(object), InImage(vtable) ? "+" : "",
        rva(vtable), InImage(vtable) ? "in the image" : "NOT in the image", slots,
        read ? "" : "(not read) ", code[0], code[1], code[2], code[3], code[4], code[5], code[6],
        code[7], rtti, parentClass);
}

// walkup.txt `probe` (section 6 probe 1): every prompt's text id, once per object, and the ids
// seen so far every 30 s (the owner's walk-past bout fills the text-id table from these).
struct SeenText {
    uint64_t text = 0;
    uint32_t count = 0;
};
SeenText g_texts[64];
int g_textCount = 0;

void NoteText(uint64_t text) {
    for (int i = 0; i < g_textCount; ++i) {
        if (g_texts[i].text == text) {
            ++g_texts[i].count;
            return;
        }
    }
    if (g_textCount < 64) g_texts[g_textCount++] = SeenText{text, 1};
}

void TextSummary(uint64_t now) {
    static uint64_t last = 0;
    static int saidCount = -1;
    if (now - last < 30000 || g_textCount == saidCount) return;
    last = now;
    saidCount = g_textCount;
    const walkup::Config c = walkup::Current();
    std::string list;
    for (int i = 0; i < g_textCount; ++i) {
        const int row = walkup::RowOf(c, g_texts[i].text);
        char part[96];
        std::snprintf(part, sizeof(part), "%s%016llX x%u (%s)", i ? ", " : "",
                      static_cast<unsigned long long>(g_texts[i].text), g_texts[i].count,
                      row >= 0 ? walkup::kRows[row].key : "no row yet");
        list += part;
    }
    Log("%s: prompt text ids seen this run (%d): %s", walkup::kName, g_textCount, list.c_str());
}

void ClassName(int id, char* out, size_t size) {
    out[0] = 0;
    uintptr_t name = 0;
    if (g_names && id >= 0 && id < kMostClass &&
        ReadValue(g_base + kClassNames + static_cast<uintptr_t>(id + kNameShift) * 8, &name) &&
        InImage(name)) {
        char text[48] = {};
        if (Read(name, text, sizeof(text) - 1)) {
            text[sizeof(text) - 1] = 0;
            std::snprintf(out, size, "%s", text);
            return;
        }
    }
    std::snprintf(out, size, "class 0x%X", id);
}

bool DoorName(const char* name) {
    return std::strstr(name, "Door") != nullptr;
}

bool Place(uintptr_t object, float out[3]) {
    float p[3];
    if (!Read(object + kMatrix + 0x30, p, sizeof(p))) return false;
    if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) return false;
    if (std::fabs(p[0]) + std::fabs(p[1]) + std::fabs(p[2]) < 1.0f) return false;  // not set
    std::memcpy(out, p, sizeof(p));
    return true;
}

// --- The camera update's side -------------------------------------------------------------------

constexpr int kMostPoints = 3;

struct Info {
    uintptr_t object = 0;
    uintptr_t vtable = 0;
    int classId = -1;
    bool door = false;
    bool crawlspace = false;  // a CCrawlspaceExit in its chain
    bool container = false;   // a CItemContainer in its chain
    uintptr_t site = 0;     // a CPromptSite it points to
    uintptr_t parent = 0;
    char label[160] = {};   // the class chain, for the log
    bool said = false;
    bool farSaid = false;    // its place read far from Jin while CURRENT: said once
    // auto_traverse.txt
    bool wasCurrent = false;
    uint64_t currentLogged = 0;  // ms, its last "a prompt" line
    bool dumped = false;         // probe: its fields written once
    bool hidden = false;         // `hide` hid its prompt
    uint64_t hiddenAt = 0;
    bool textSaid = false;       // walkup.txt probe: its text id logged
};
Info g_info[kSlots];  // by slot; only the camera update

// What it is, once: the class chain through +0x38, a door anywhere in it or pointed to, the
// prompt site it points to.
void Learn(Info& info, uintptr_t object) {
    info = Info{};
    info.object = object;
    info.classId = ClassOf(object, &info.vtable);
    if (info.classId < 0 && walkup::Current().probe) ProbeClass(object);
    if (info.classId < 0) {
        // No class id read (its vtable's slot 8 not `mov eax, id; ret`): its vtable alone tells
        // it is still the same object, so the game's CURRENT one still reaches the scene (the
        // interaction system's prompts; 2026-12-10: no prompt ever reached it, the cause not yet
        // known: docs/INTERACTION.md section 3).
        uintptr_t vtable = 0;
        if (ReadValue(object, &vtable) && InImage(vtable)) info.vtable = vtable;
    }
    char name[48];
    ClassName(info.classId, name, sizeof(name));
    size_t used = static_cast<size_t>(std::snprintf(info.label, sizeof(info.label), "%s", name));
    info.door = info.classId == kDoorClass || DoorName(name);
    info.crawlspace = info.classId == tr::game::kCrawlspaceExitClass;
    info.container = info.classId == tr::game::kItemContainerClass;
    uintptr_t walk = object;
    for (int depth = 0; depth < 3; ++depth) {
        uintptr_t parent = 0;
        if (!ReadValue(walk + kParent, &parent) || parent < 0x10000 || parent == walk) break;
        if (depth == 0) info.parent = parent;
        const int id = ClassOf(parent);
        ClassName(id, name, sizeof(name));
        if (used < sizeof(info.label)) {
            used += static_cast<size_t>(
                std::snprintf(info.label + used, sizeof(info.label) - used, " < %s", name));
        }
        info.door = info.door || id == kDoorClass || DoorName(name);
        info.crawlspace = info.crawlspace || id == tr::game::kCrawlspaceExitClass ||
                          std::strstr(name, "Crawlspace") != nullptr;
        info.container = info.container || id == tr::game::kItemContainerClass;
        walk = parent;
    }
    // Pointers in the interact to a prompt site or a door.
    for (uintptr_t off = 0x40; off + 8 <= kSize; off += 8) {
        uintptr_t p = 0;
        if (!ReadValue(object + off, &p) || p < 0x10000 || (p & 7) != 0 || InImage(p)) continue;
        const int id = ClassOf(p);
        if (id == kPromptSiteClass && !info.site) info.site = p;
        if (id == kDoorClass) info.door = true;
    }
}

// What auto_traverse.txt needs of it, read each update (the script may set them after it turns on).
tr::Facts ReadFacts(const Info& info) {
    tr::Facts f;
    f.crawlspace = info.crawlspace;
    f.door = info.door;
    f.container = info.container;
    if (!g_dataOk) return f;
    uint8_t navigation = 0;
    int32_t icon = 0;
    uint64_t text = 0;
    if (ReadValue(info.object + tr::game::kNavigation, &navigation) && navigation <= 1) {
        f.navigation = navigation;
    }
    if (ReadValue(info.object + tr::game::kActionIcon, &icon)) f.icon = icon;
    if (ReadValue(info.object + tr::game::kDefaultText, &text)) f.text = text;
    float hold = 0.0f;
    if (ReadValue(info.object + tr::game::kHoldTime, &hold) && std::isfinite(hold) && hold > 0.0f &&
        hold <= 10.0f) {
        f.hold = hold;
    }
    return f;
}

void LogDump(uintptr_t object, uintptr_t from, uintptr_t to) {
    for (uintptr_t off = from; off < to; off += 0x20) {
        uint8_t b[0x20] = {};
        if (!Read(object + off, b, sizeof(b))) {
            Log("%s:   +0x%03llX not readable", tr::kName, static_cast<unsigned long long>(off));
            return;
        }
        char hex[0x20 * 3 + 1] = {};
        for (int i = 0; i < 0x20; ++i) std::snprintf(hex + i * 3, 4, "%02X ", b[i]);
        Log("%s:   +0x%03llX %s", tr::kName, static_cast<unsigned long long>(off), hex);
    }
}

tr::Config CurrentTraverse() {
    std::lock_guard guard(g_traverseLock);
    return g_traverse;
}

// The places the hand may reach it at: its own, its prompt site's, its parent's (or, with none
// of those, its local place when it is attached to nothing).
int Points(const Info& info, float out[kMostPoints][3], const char* what[kMostPoints]) {
    int n = 0;
    if (Place(info.object, out[n])) what[n++] = "its own";
    if (info.site && Place(info.site, out[n])) what[n++] = "its prompt site's";
    if (info.parent && Place(info.parent, out[n])) what[n++] = "its parent's";
    if (n == 0) {
        uintptr_t parent = 0;
        float local[3];
        if (ReadValue(info.object + kParent, &parent) && !parent &&
            Read(info.object + kLocal, local, sizeof(local)) && std::isfinite(local[0]) &&
            std::isfinite(local[1]) && std::isfinite(local[2])) {
            std::memcpy(out[n], local, sizeof(local));
            what[n++] = "its local";
        }
    }
    return n;
}

float Apart(const float a[3], const float b[3]) {
    const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
    return std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
}

float Nearest(const float at[3], const float points[kMostPoints][3], int n) {
    float best = -1.0f;
    for (int i = 0; i < n; ++i) {
        const float d = Apart(at, points[i]);
        if (std::isfinite(d) && (best < 0.0f || d < best)) best = d;
    }
    return best;
}

Config CurrentConfig() {
    std::lock_guard guard(g_configLock);
    return g_config;
}

void LogChanges(bool probe) {
    static uint32_t seen = 0;
    const uint32_t next = g_ringNext.load(std::memory_order_acquire);
    if (next - seen > kRing) seen = next - kRing;
    for (; seen != next; ++seen) {
        Change& c = g_ring[seen % kRing];
        const uintptr_t object = c.object.load(std::memory_order_acquire);
        if (!probe || !object) continue;
        const int from = c.from.load(std::memory_order_relaxed);
        const int to = c.to.load(std::memory_order_relaxed);
        Log("%s: interact %llX: %s -> %s", kName, static_cast<unsigned long long>(object),
            StateName(from), StateName(to));
    }
}

// Jin's level facing and velocity from his root between camera updates (auto_traverse.txt).
void MoveOf(const float root[16], Scene* scene) {
    static LARGE_INTEGER last{};
    static float lastAt[2] = {};
    static float velocity[2] = {};
    static bool known = false;
    LARGE_INTEGER qpc{}, qpf{};
    QueryPerformanceCounter(&qpc);
    QueryPerformanceFrequency(&qpf);
    const double dt = last.QuadPart != 0 ? static_cast<double>(qpc.QuadPart - last.QuadPart) /
                                               static_cast<double>(qpf.QuadPart)
                                         : 0.0;
    last = qpc;
    const float at[2] = {root[12], root[13]};
    const float forward = std::hypot(root[0], root[1]);
    const bool finite = std::isfinite(at[0]) && std::isfinite(at[1]) && std::isfinite(forward);
    if (!finite || forward < 0.1f) {
        known = false;
        return;
    }
    if (known && dt > 0.001 && dt < 0.25) {
        const float step[2] = {static_cast<float>((at[0] - lastAt[0]) / dt),
                               static_cast<float>((at[1] - lastAt[1]) / dt)};
        if (std::hypot(step[0], step[1]) > 3000.0f) {  // a warp, not a walk
            velocity[0] = velocity[1] = 0.0f;
        } else {
            const float k = static_cast<float>(std::fmin(1.0, dt / 0.1));  // ~0.1 s
            velocity[0] += (step[0] - velocity[0]) * k;
            velocity[1] += (step[1] - velocity[1]) * k;
        }
        scene->jinKnown = true;
    } else {
        velocity[0] = velocity[1] = 0.0f;
    }
    known = true;
    lastAt[0] = at[0];
    lastAt[1] = at[1];
    scene->facing[0] = root[0] / forward;
    scene->facing[1] = root[1] / forward;
    scene->velocity[0] = velocity[0];
    scene->velocity[1] = velocity[1];
}

// auto_traverse.txt, on the game's thread: a prompt's line when it turns CURRENT, the probe's
// dump, `hide`, and a `setstate` asked for.
void Traverse(const tr::Config& traverse, Info& info, uintptr_t object, int state,
              const Target& t, int places, uint64_t now) {
    const bool current = state == 1;
    if (current && !info.wasCurrent && (info.currentLogged == 0 || now - info.currentLogged >= 5000)) {
        info.currentLogged = now;
        tr::Reason why = tr::Reason::None;
        const tr::Kind kind = tr::Classify(traverse, t.facts, &why);
        uintptr_t prompt = 0;
        uint8_t hidden = 0;
        ReadValue(object + tr::game::kPrompt, &prompt);
        ReadValue(object + tr::game::kHidden, &hidden);
        Log("%s: a prompt: interact %llX (%s): navigation %d, icon %d, text %llX, crawlspace %d, "
            "door %d, container %d, hold %.2f s, hidden %d, ui prompt %llX; %s; %s: %s; auto "
            "interact kind: %s",
            tr::kName,
            static_cast<unsigned long long>(object), info.label, t.facts.navigation, t.facts.icon,
            static_cast<unsigned long long>(t.facts.text), t.facts.crawlspace ? 1 : 0,
            t.facts.door ? 1 : 0, t.facts.container ? 1 : 0, t.facts.hold, hidden,
            static_cast<unsigned long long>(prompt),
            places > 0 ? "placed" : "NO place readable",
            kind == tr::Kind::Traversal ? "A TRAVERSAL" : "not a traversal", tr::ReasonText(why),
            tr::PromptName(tr::PromptOf(traverse, t.facts)));
        if (traverse.probe && !info.dumped) {
            info.dumped = true;
            Log("%s: interact %llX's fields (its data +0x2D0, then +0x5C0):", tr::kName,
                static_cast<unsigned long long>(object));
            LogDump(object, tr::game::kData, tr::game::kData + 0xC0);
            LogDump(object, tr::game::kPrompt, kSize);
        }
    }
    info.wasCurrent = current;
    // A take asked by SetState: only while it is still the CURRENT one.
    if (g_setStateWant.load(std::memory_order_acquire) == object) {
        g_setStateWant.store(0, std::memory_order_release);
        if (current && g_setState) {
            const bool ok = CallSetState(object, 2);
            Log("%s: interact %llX taken by SetState(2)%s", tr::kName,
                static_cast<unsigned long long>(object), ok ? "" : ": it FAILED (an exception)");
        } else {
            Log("%s: interact %llX not taken by SetState: %s", tr::kName,
                static_cast<unsigned long long>(object),
                g_setState ? "no longer the CURRENT one" : "SetState not as expected");
        }
    }
    // `hide`: the prompt of a traversal hidden while it is CURRENT; shown again when it is taken,
    // and for good if hiding took it off the prompt.
    if (g_takenNote.load(std::memory_order_acquire) == object && info.hidden) {
        g_takenNote.store(0, std::memory_order_release);
        CallSetHidden(object, false);
        info.hidden = false;
    }
    if (info.hidden && state != 1 && state < 2) {
        if (now - info.hiddenAt <= 500) {
            g_hideBreaks = true;
            Log("%s: hiding interact %llX's prompt took it off the prompt (%s): shown again, and "
                "no prompt is hidden again", tr::kName, static_cast<unsigned long long>(object),
                StateName(state));
        }
        CallSetHidden(object, false);
        info.hidden = false;
    }
    if (traverse.on && traverse.hide && !traverse.probe && !g_hideBreaks && g_setHidden &&
        current && !info.hidden && tr::Classify(traverse, t.facts, nullptr) == tr::Kind::Traversal) {
        uint8_t already = 0;
        if (ReadValue(object + tr::game::kHidden, &already) && already == 0 &&
            CallSetHidden(object, true)) {
            info.hidden = true;
            info.hiddenAt = now;
            Log("%s: interact %llX's prompt hidden (a traversal)", tr::kName,
                static_cast<unsigned long long>(object));
        }
    }
}

}  // namespace

void Install(uintptr_t base) {
    g_base = base;
    uint32_t textBegin = 0, textSize = 0, image = 0;
    if (!base || !ImageBounds(base, &textBegin, &textSize, &image)) {
        Log("%s: the game's .text NOT read: no interact hook (hand_interact.txt does nothing)",
            kName);
        return;
    }
    g_imageEnd = base + image;
    sigs::Pattern p;
    uint32_t at = 0;
    bool byPattern = false;
    if (sigs::Parse(kNotifierPattern, p)) {
        if (Matches(base + kNotifierRva, p)) {
            at = kNotifierRva;
        } else {
            size_t where[2] = {};
            if (sigs::FindAll(reinterpret_cast<const uint8_t*>(base + textBegin), textSize, p,
                              where, 2) == 1) {
                at = textBegin + static_cast<uint32_t>(where[0]);
                byPattern = true;
            }
        }
    }
    uint8_t read[sizeof(kStateRead)] = {};
    const bool field = at && Read(base + at + kStateReadAt, read, sizeof(read)) &&
                       std::memcmp(read, kStateRead, sizeof(read)) == 0;
    {
        uintptr_t entry = 0;
        char text[16] = {};
        g_names = ReadValue(base + kClassNames + static_cast<uintptr_t>(kInteractClass + kNameShift) * 8,
                            &entry) &&
                  entry >= base && entry < g_imageEnd && Read(entry, text, 10) &&
                  std::memcmp(text, "CInteract", 10) == 0;
    }
    if (at && field) {
        g_hook = safetyhook::create_mid(reinterpret_cast<void*>(base + at), TSV_PERF_MID(OnNotify, "HandInteractGame: OnNotify"));
    }
    // auto_traverse.txt: the SInteractData's place, SetState and the prompt's IS_HIDDEN setter,
    // each by its bytes at its place (nothing is read or called that is not as expected).
    sigs::Pattern q;
    g_dataOk = sigs::Parse(tr::game::kDataAccessorPattern, q) &&
               Matches(base + tr::game::kDataAccessorRva, q);
    if (sigs::Parse(tr::game::kSetStatePattern, q) && Matches(base + kSetStateRva, q)) {
        g_setState = reinterpret_cast<SetStateFn>(base + kSetStateRva);
    }
    if (sigs::Parse(tr::game::kSetHiddenPattern, q) && Matches(base + tr::game::kSetHiddenRva, q)) {
        g_setHidden = reinterpret_cast<SetHiddenFn>(base + tr::game::kSetHiddenRva);
    }
    Log("%s: the interact's data %s (+0x%X), SetState %s (+0x%X), the prompt's hide %s (+0x%X)",
        tr::kName, g_dataOk ? "as expected" : "NOT as expected: no navigation flag read",
        tr::game::kDataAccessorRva, g_setState ? "as expected" : "NOT as expected: no setstate",
        kSetStateRva, g_setHidden ? "as expected" : "NOT as expected: no hide",
        tr::game::kSetHiddenRva);
    g_hooked.store(static_cast<bool>(g_hook), std::memory_order_release);
    Log("%s: the interact notifier %s (+0x%X%s), its state read %s; the hook %s; class names %s",
        kName, at ? "found" : "NOT found", at ? at : kNotifierRva, byPattern ? ", by its pattern" : "",
        field ? "as expected (+0x5E0)" : "NOT as expected", g_hook ? "installed (records only)"
                                                                    : "NOT installed: hand_interact.txt does nothing",
        g_names ? "read" : "not read (ids only)");
}

void Remove() {
    g_hook = {};
    g_hooked.store(false, std::memory_order_release);
}

bool Hooked() {
    return g_hooked.load(std::memory_order_acquire);
}

void SetConfig(const Config& c) {
    std::lock_guard guard(g_configLock);
    g_config = c;
}

void Measure(const float root[16], const float grips[2][3], const bool valid[2]) {
    if (!Hooked()) return;
    const Config config = CurrentConfig();
    const tr::Config traverse = CurrentTraverse();
    LogChanges((config.on && config.probe) || (traverse.on && traverse.probe));
    const bool wanted = config.on || traverse.on;
    const uint64_t now = GetTickCount64();
    Scene scene;
    scene.known = true;
    MoveOf(root, &scene);
    float hands[2][3] = {};
    bool handKnown[2] = {false, false};
    for (int side = 0; side < 2; ++side) {
        if (!valid[side]) continue;
        const float* g = grips[side];
        for (int k = 0; k < 3; ++k) {
            hands[side][k] = root[12 + k] + g[0] * root[k] + g[1] * root[4 + k] + g[2] * root[8 + k];
        }
        handKnown[side] = std::isfinite(hands[side][0]) && std::isfinite(hands[side][1]) &&
                          std::isfinite(hands[side][2]);
    }
    const float jin[3] = {root[12], root[13], root[14]};
    struct Seen {
        int slot;
        Target target;
    };
    Seen seen[kSlots];
    int count = 0;
    for (int i = 0; i < kSlots; ++i) {
        Slot& s = g_slots[i];
        Info& info = g_info[i];
        const uintptr_t object = s.object.load(std::memory_order_acquire);
        if (!object) {
            info = Info{};
            continue;
        }
        int state = -1;
        const bool readable = ReadValue(object + kState, &state);
        if (info.object != object) {
            Learn(info, object);
        }
        uintptr_t vtable = 0;
        const bool same = readable && ReadValue(object, &vtable) && vtable == info.vtable &&
                          info.vtable != 0;
        if (!same || state == -1 || s.state.load(std::memory_order_acquire) == -1) {
            // The game's CURRENT one dropped: why, once a 5 s per object at most (the scene had
            // never kept one until 2026-12-10: this says where they went).
            static uintptr_t droppedWas = 0;
            static uint64_t droppedAt = 0;
            if (readable && state == 1 && (object != droppedWas || now - droppedAt >= 5000)) {
                droppedWas = object;
                droppedAt = now;
                Log("%s: interact %llX is CURRENT but left out of the scene: %s (class %d, vtable "
                    "%llX, learned %llX, the hook's state %d)",
                    kName, static_cast<unsigned long long>(object),
                    !same ? "its vtable is not the one learned" : "its state reads off",
                    info.classId, static_cast<unsigned long long>(vtable),
                    static_cast<unsigned long long>(info.vtable),
                    s.state.load(std::memory_order_acquire));
            }
            if (config.probe && config.on && info.said) {
                Log("%s: interact %llX off (%s)", kName, static_cast<unsigned long long>(object),
                    !same ? "gone or reused" : "state off");
            }
            info = Info{};
            uintptr_t expected = object;
            s.object.compare_exchange_strong(expected, 0, std::memory_order_acq_rel);
            continue;
        }
        if (!wanted) continue;
        float points[kMostPoints][3];
        const char* what[kMostPoints] = {};
        const int n = Points(info, points, what);
        Target t;
        t.id = object;
        t.state = state;
        t.door = info.door;
        t.facts = ReadFacts(info);
        if (n > 0) {
            t.jin = Nearest(jin, points, n);
            for (int side = 0; side < 2; ++side) {
                t.hand[side] = handKnown[side] ? Nearest(hands[side], points, n) : -1.0f;
            }
            // The way to it: to its nearest point.
            int best = 0;
            for (int k = 1; k < n; ++k) {
                if (Apart(jin, points[k]) < Apart(jin, points[best])) best = k;
            }
            const float d[2] = {points[best][0] - jin[0], points[best][1] - jin[1]};
            const float level = std::hypot(d[0], d[1]);
            if (level > 1.0f) {
                t.toward[0] = d[0] / level;
                t.toward[1] = d[1] / level;
            }
            if (!(t.jin >= 0.0f)) t.jin = -1.0f;
        }
        if (t.jin > kNear) {
            if (state != 1) continue;
            // The game's CURRENT one is near Jin by the game's own test (its distance and angle):
            // a place this far is not where it is. Kept with no place, so the auto interactions
            // (AutoInteract.h) and the prompt's line still see it (2026-12-08: no interact was
            // ever within 20 m in any log, so no prompt ever reached the scene).
            if (!info.farSaid) {
                info.farSaid = true;
                Log("%s: interact %llX is the CURRENT one, but its place reads %.0f m from Jin: "
                    "kept with no place", kName, static_cast<unsigned long long>(object),
                    t.jin / 100.0f);
            }
            t.jin = -1.0f;
            t.toward[0] = t.toward[1] = 0.0f;
            t.hand[0] = t.hand[1] = -1.0f;
        }
        if (!info.textSaid && t.facts.text != 0) {
            const walkup::Config wc = walkup::Current();
            if (wc.on && wc.probe) {
                info.textSaid = true;
                NoteText(t.facts.text);
                const int row = walkup::RowOf(wc, t.facts.text);
                Log("%s: prompt seen: interact %llX text %016llX (%s), %s, %.0f cm from Jin, class "
                    "%s, icon %d, hold %.2f s",
                    walkup::kName, static_cast<unsigned long long>(object),
                    static_cast<unsigned long long>(t.facts.text),
                    row >= 0 ? walkup::kRows[row].name : "no row of the table yet", StateName(state),
                    t.jin, info.label, t.facts.icon, t.facts.hold);
            }
        }
        if (traverse.on) Traverse(traverse, info, object, state, t, t.jin >= 0.0f ? n : 0, now);
        if (!config.on) {
            seen[count++] = Seen{i, t};
            continue;
        }
        if (config.probe && !info.said) {
            info.said = true;
            char where[200] = {};
            size_t used = 0;
            for (int k = 0; k < n && used < sizeof(where); ++k) {
                used += static_cast<size_t>(std::snprintf(where + used, sizeof(where) - used,
                                                          "%s%s (%.0f, %.0f, %.0f)", k ? ", " : "",
                                                          what[k], points[k][0], points[k][1],
                                                          points[k][2]));
            }
            uintptr_t user = 0;
            ReadValue(object + kUser, &user);
            Log("%s: interact %llX (%s) %s, %.0f cm from Jin%s; places: %s; user %llX", kName,
                static_cast<unsigned long long>(object), info.label, StateName(state), t.jin,
                info.door ? ", A DOOR" : "", n > 0 ? where : "NONE readable",
                static_cast<unsigned long long>(user));
        }
        seen[count++] = Seen{i, t};
    }
    TextSummary(now);
    // The nearest kMostTargets to Jin, the ones with no place last.
    const auto before = [](const Target& a, const Target& b) {
        if ((a.jin >= 0.0f) != (b.jin >= 0.0f)) return a.jin >= 0.0f;
        return a.jin < b.jin;
    };
    for (int a = 0; a < count; ++a) {
        for (int b = a + 1; b < count; ++b) {
            if (before(seen[b].target, seen[a].target)) {
                const Seen keep = seen[a];
                seen[a] = seen[b];
                seen[b] = keep;
            }
        }
    }
    scene.count = count < kMostTargets ? count : kMostTargets;
    for (int k = 0; k < scene.count; ++k) scene.t[k] = seen[k].target;
    {
        std::lock_guard guard(g_sceneLock);
        g_scene = scene;
        g_sceneTick = now;
    }
    // Once a second while one is within 3 m: the list.
    static uint64_t lastList = 0;
    if (config.on && config.probe && scene.count > 0 && scene.t[0].jin >= 0.0f &&
        scene.t[0].jin <= 300.0f && now - lastList >= 1000) {
        lastList = now;
        char list[600] = {};
        size_t used = 0;
        for (int k = 0; k < scene.count && k < 6 && used < sizeof(list); ++k) {
            const Target& t = scene.t[k];
            used += static_cast<size_t>(std::snprintf(
                list + used, sizeof(list) - used, "%s%llX %s%s %.0f cm, LG %.0f, RG %.0f",
                k ? "; " : "", static_cast<unsigned long long>(t.id), StateName(t.state),
                t.door ? " door" : "", t.jin, t.hand[0], t.hand[1]));
        }
        const uint32_t lost = g_lostSlots.load(std::memory_order_relaxed);
        Log("%s: near Jin: %s%s", kName, list, lost ? " (the list was full at times)" : "");
    }
}

bool LatestScene(Scene* out, uint64_t maxAgeMs) {
    std::lock_guard guard(g_sceneLock);
    if (g_sceneTick == 0 || GetTickCount64() - g_sceneTick > maxAgeMs) return false;
    *out = g_scene;
    return true;
}

void SetTraverse(const tr::Config& c) {
    std::lock_guard guard(g_traverseLock);
    g_traverse = c;
}

bool RequestSetState(uintptr_t interact) {
    if (!g_setState) return false;
    g_setStateWant.store(interact, std::memory_order_release);
    return true;
}

void NoteTaken(uintptr_t interact) {
    g_takenNote.store(interact, std::memory_order_release);
}

// The feature table's row (docs/FEATURE-BASE.md P3): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "handinteract"; }
    // hand_interact.txt: the game's interact notifier, followed.
    bool Install(const feature::InstallCtx& c) override {
        handinteract::Install(c.base);
        return true;
    }
    void Remove() override {
        handinteract::Remove();
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::handinteract
