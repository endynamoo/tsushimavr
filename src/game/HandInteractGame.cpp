#include "game/HandInteractGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <mutex>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "core/SigScan.h"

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

// --- Classes ------------------------------------------------------------------------------------

// The object's class id from its vtable's slot 8 (`mov eax, id; ret`), -1 if not one.
int ClassOf(uintptr_t object, uintptr_t* vtableOut = nullptr) {
    uintptr_t vtable = 0, getter = 0;
    if (!ReadValue(object, &vtable) || !InImage(vtable) || !ReadValue(vtable + 8 * 8, &getter) ||
        !InImage(getter)) {
        return -1;
    }
    uint8_t code[6] = {};
    if (!Read(getter, code, sizeof(code)) || code[0] != 0xB8 || code[5] != 0xC3) return -1;
    int32_t id = 0;
    std::memcpy(&id, code + 1, 4);
    if (id < 0 || id >= kMostClass) return -1;
    if (vtableOut) *vtableOut = vtable;
    return id;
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
    uintptr_t site = 0;     // a CPromptSite it points to
    uintptr_t parent = 0;
    char label[160] = {};   // the class chain, for the log
    bool said = false;
};
Info g_info[kSlots];  // by slot; only the camera update

// What it is, once: the class chain through +0x38, a door anywhere in it or pointed to, the
// prompt site it points to.
void Learn(Info& info, uintptr_t object) {
    info = Info{};
    info.object = object;
    info.classId = ClassOf(object, &info.vtable);
    char name[48];
    ClassName(info.classId, name, sizeof(name));
    size_t used = static_cast<size_t>(std::snprintf(info.label, sizeof(info.label), "%s", name));
    info.door = info.classId == kDoorClass || DoorName(name);
    uintptr_t at = object;
    for (int depth = 0; depth < 3; ++depth) {
        uintptr_t parent = 0;
        if (!ReadValue(at + kParent, &parent) || parent < 0x10000 || parent == at) break;
        if (depth == 0) info.parent = parent;
        const int id = ClassOf(parent);
        ClassName(id, name, sizeof(name));
        if (used < sizeof(info.label)) {
            used += static_cast<size_t>(
                std::snprintf(info.label + used, sizeof(info.label) - used, " < %s", name));
        }
        info.door = info.door || id == kDoorClass || DoorName(name);
        at = parent;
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
        g_hook = safetyhook::create_mid(reinterpret_cast<void*>(base + at), &OnNotify);
    }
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
    LogChanges(config.on && config.probe);
    const uint64_t now = GetTickCount64();
    Scene scene;
    scene.known = true;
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
            if (config.probe && config.on && info.said) {
                Log("%s: interact %llX off (%s)", kName, static_cast<unsigned long long>(object),
                    !same ? "gone or reused" : "state off");
            }
            info = Info{};
            uintptr_t expected = object;
            s.object.compare_exchange_strong(expected, 0, std::memory_order_acq_rel);
            continue;
        }
        if (!config.on) continue;
        float points[kMostPoints][3];
        const char* what[kMostPoints] = {};
        const int n = Points(info, points, what);
        if (n == 0) continue;
        Target t;
        t.id = object;
        t.state = state;
        t.door = info.door;
        t.jin = Nearest(jin, points, n);
        for (int side = 0; side < 2; ++side) {
            t.hand[side] = handKnown[side] ? Nearest(hands[side], points, n) : -1.0f;
        }
        if (!(t.jin >= 0.0f) || t.jin > kNear) continue;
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
                info.door ? ", A DOOR" : "", where, static_cast<unsigned long long>(user));
        }
        seen[count++] = Seen{i, t};
    }
    // The nearest kMostTargets to Jin.
    for (int a = 0; a < count; ++a) {
        for (int b = a + 1; b < count; ++b) {
            if (seen[b].target.jin < seen[a].target.jin) {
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
    if (config.on && config.probe && scene.count > 0 && scene.t[0].jin <= 300.0f &&
        now - lastList >= 1000) {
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

}  // namespace tsv::handinteract
