#include "game/BambooCutGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "game/GamePiecesGame.h"
#include "game/GroundRay.h"
#include "game/PlaceJin.h"  // SetWorldMatrix, TransformChanged and the two setters
#include "game/PropKind.h"

namespace tsv::bamboocut {
namespace {

constexpr const char* kTag = "walkup: bamboo: cut";

// --- The game's code and fields (static, build v1053.9.1110.1020; section 13) ---------------------

// kBreakTo  (breakable, sequence, state, HitInfo*): runs the sequence's actions up to that state.
// kSpawn    (breakable, piece def, place, speed, spin) -> the piece: what the sequence's action 13
//           makes the top with. Hooked: it hands the piece over during the mod's own kBreakTo.
// kShow/kHide        (object, first, last): its mesh parts, the sequence's actions 3 and 4.
// kBodyOn/kBodyOff   (object + 0x300, first, last): its collision entries, actions 6 and 7.
// kSetMatrix         (object, matrix): place and turn, its scale +0x100 kept; then TransformChanged.
// kDisable           (object): out of the world, the sequence's own action 9.
// kProxyMoved        (render proxy): takes the joints' matrix, the last thing TransformChanged does.
enum PieceId : int {
    kBreakTo, kSpawn, kShow, kHide, kBodyOn, kBodyOff, kDisable, kProxyMoved, kSetMatrix, kSetVelocity, kSetSpin,
    kTransformChanged, kPieceCount
};
constexpr pieces::Piece kPieces[kPieceCount] = {
    {"the breakable's break to a state (+0x769430)", 0x769430,
     "4C 89 4C 24 20 44 89 44 24 18 89 54 24 10 53 56 57 41 55 41 56 41 57 48 83 EC 68 48 8B 41 28 45 "
     "8B D8 4C 63 EA 48 8B F1 4D 6B C5 38 4C 8B 90 D8"},
    {"its piece's maker (+0x76D630)", 0x76D630,
     "48 8B C4 48 89 58 18 55 56 57 41 56 41 57 48 8D A8 C8 FE FF FF 48 81 EC 10 02 00 00 0F 29 70 C8 "
     "0F 29 78 B8 44 0F 29 40"},
    {"the mesh parts' show (+0x587770)", 0x587770,
     "48 89 5C 24 08 57 48 83 EC 20 48 8B 99 E8 02 00 00 48 8B F9 48 8B CB E8 14 F8 44 00 48 8B CB E8"},
    {"the mesh parts' hide (+0x58F1C0)", 0x58F1C0,
     "48 89 5C 24 08 57 48 83 EC 20 48 8B 99 E8 02 00 00 48 8B F9 48 8B CB E8 B4 AD 44 00 48 8B CB E8"},
    {"the collision entries on (+0x9DC800)", 0x9DC800,
     "41 3B D0 7D 53 57 48 83 EC 20 48 89 5C 24 30 48 8B F9 48 63 C2 48 89 74 24 38 48 8D 1C 80 48 C1 "
     "E3 03 44 2B C2 41 8B F0 0F 1F 84 00 00 00 00 00 48 8B 57 18 48 8B CF 48 03 D3 E8 21 00 00 00"},
    {"the collision entries off (+0x9E32D0)", 0x9E32D0,
     "41 3B D0 7D 53 57 48 83 EC 20 48 89 5C 24 30 48 8B F9 48 63 C2 48 89 74 24 38 48 8D 1C 80 48 C1 "
     "E3 03 44 2B C2 41 8B F0 0F 1F 84 00 00 00 00 00 48 8B 57 18 48 8B CF 48 03 D3 E8 01 02 00 00"},
    {"out of the world (+0x848240)", 0x848240,
     "0F B6 81 E2 00 00 00 A8 01 75 17 0C 01 88 81 E2 00 00 00 A8 02 75 0B A8 04 74 07 48 8B 01 48 FF "
     "60 48 C3"},
    {"the render proxy's matrix (+0x9DBF80)", 0x9DBF80,
     "40 53 48 83 EC 20 F6 81 89 00 00 00 20 48 8B D9 75 4A 83 79 3C 00 7C 0F 48 8B D1 48 8D 0D"},
    placejin::kPieces[placejin::kSetWorldMatrix], placejin::kPieces[placejin::kSetVelocity],
    placejin::kPieces[placejin::kSetSpin], placejin::kPieces[placejin::kTransformChanged],
};

constexpr uintptr_t kBreakableVtable = 0x1149A88, kFragmentVtable = 0x1149CE0;
// An object: its data, world flags (byte: bit 4 in the world), local scale, turn and place (48
// bytes), world matrix, transform number, joints (64 bytes each, the root first) and its body.
constexpr uintptr_t kData = 0x28, kWorldFlags = 0xE2, kLocal = 0x100, kMatrix = 0x150, kStamp = 0x1D4,
                    kProxy = 0x2E8, kJoints = 0x278, kJointCount = 0x280, kBody = 0x300, kBreaks = 0x478, kBorn = 0x5C4;
constexpr uintptr_t kModelPoses = 0x508, kPoseNow = 0x2DA;  // the ring of model poses, and which is now
constexpr uint8_t kInWorld = 4;
constexpr uintptr_t kSlotTransformChanged = 0x160, kSlotVelocity = 0x178, kSlotSpin = 0x180;
// Its data: its name, its bounds (low, high), its sequences {array, count}.
constexpr uintptr_t kDataName = 0x18, kDataLow = 0x290, kDataHigh = 0x2A0, kDataBreaks = 0x2D8;
// A sequence (0x38): name, states {array, count}; a state (0x30): actions {array, count}; an action
// (0x20): its type, then a range. [object + kBreaks] -> the sequences' states now, 12 bytes each.
constexpr uintptr_t kSequenceSize = 0x38, kStatesAt = 0x10, kStateCount = 0x18, kStateSize = 0x30,
                    kActionsAt = 0x20, kActionCount = 0x28, kActionSize = 0x20, kNowSize = 12;

constexpr uint64_t kStumpOffMs = 700;   // the stump's collision stays off while its top falls past
constexpr uint64_t kTopSaidMs = 1500;   // then where the top is, for the log
constexpr uint64_t kMetMs = 2000;
constexpr float kStandLevel = 200.0f;   // cm, a stalk to its stand's place

uintptr_t g_base = 0;
bool g_ready = false;  // the game's thread, after Install
pieces::Found g_found[kPieceCount];
safetyhook::InlineHook g_spawnHook;
uintptr_t At(int piece) { return g_base + g_found[piece].at; }

bool Read(uintptr_t at, void* out, size_t size) {
    if (at < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(at), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool Write(uintptr_t at, const void* from, size_t size) {
    if (at < 0x10000) return false;
    __try {
        std::memcpy(reinterpret_cast<void*>(at), from, size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
template <typename T>
T Get(uintptr_t at, T fallback = T{}) {
    T v{};
    return Read(at, &v, sizeof(v)) ? v : fallback;
}

// --- The game's calls (SEH only, no C++ objects) ----------------------------------------------------

struct HitInfo {
    uint64_t list = 0;
    uint64_t count = 0;
};
thread_local uintptr_t t_prop = 0;   // the stalk the mod is cutting on this thread
thread_local uintptr_t t_piece = 0;  // the top the game made for it
std::atomic<uint32_t> g_pieces{0};

uintptr_t __fastcall OnSpawn(uintptr_t prop, uintptr_t def, const float* at, float speed, float spin) {
    const uintptr_t piece = g_spawnHook.unsafe_call<uintptr_t>(prop, def, at, speed, spin);
    if (t_prop != 0 && prop == t_prop) {
        t_piece = piece;
        g_pieces.fetch_add(1, std::memory_order_relaxed);
    }
    return piece;
}

bool CallBreak(uintptr_t prop, int sequence, int state) {
    alignas(16) HitInfo none;
    __try {
        reinterpret_cast<void(__fastcall*)(uintptr_t, int, int, const HitInfo*)>(At(kBreakTo))(prop, sequence,
                                                                                              state, &none);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool CallRange(int piece, uintptr_t object, int first, int last) {
    __try {
        reinterpret_cast<void(__fastcall*)(uintptr_t, int, int)>(At(piece))(object, first, last);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool CallVector(int piece, uintptr_t object, const float* v) {  // SetWorldMatrix and the two setters
    __try {
        reinterpret_cast<void(__fastcall*)(uintptr_t, const float*)>(At(piece))(object, v);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool CallObject(int piece, uintptr_t object) {
    __try {
        reinterpret_cast<void(__fastcall*)(uintptr_t)>(At(piece))(object);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// --- A stalk ----------------------------------------------------------------------------------------

struct Stalk {
    uintptr_t prop = 0, data = 0;
    uint64_t name = 0;
    int sequence = -1, states = 0, now = 0;
    bool whole = false;  // no sequence of it has begun
    Shape shape;
};

// `prop` as a stalk of a bamboo stand, in the world; false for any other thing.
bool ReadStalk(uintptr_t prop, Stalk* out) {
    Stalk s;
    s.prop = prop;
    if (!prop || Get<uintptr_t>(prop) != g_base + kBreakableVtable || !(Get<uint8_t>(prop + kWorldFlags) & kInWorld)) {
        return false;
    }
    s.data = Get<uintptr_t>(prop + kData);
    s.name = Get<uint64_t>(s.data + kDataName);
    const uintptr_t breaks = s.data ? Get<uintptr_t>(s.data + kDataBreaks) : 0;
    const uintptr_t list = Get<uintptr_t>(breaks);
    const int count = Get<int32_t>(breaks + 8);
    const uintptr_t nowList = Get<uintptr_t>(Get<uintptr_t>(prop + kBreaks));
    if (!list || !nowList || count < 1 || count > 16) return false;
    s.whole = true;
    for (int i = 0; i < count; ++i) {
        const int32_t now = Get<int32_t>(nowList + i * kNowSize, -1);
        s.whole = s.whole && now == 0;
        if (Get<uint64_t>(list + i * kSequenceSize) == kCleanCut) {
            s.sequence = i;
            s.states = Get<int32_t>(list + i * kSequenceSize + kStateCount);
            s.now = now;
        }
    }
    if (s.sequence < 0 || s.states < 1 || s.states > 8) return false;
    s.shape.low = Get<float>(s.data + kDataLow + 8);
    s.shape.high = Get<float>(s.data + kDataHigh + 8);
    s.shape.slope = SlopeOf(s.name);
    *out = s;
    return true;
}

// The clean cut's own ranges: what it hides (action 4) and shows (3) of the mesh, and turns off (7)
// and on (6) of the collision.
struct Ranges {
    int hide[2] = {}, show[2] = {}, off[2] = {}, on[2] = {};
    bool ok = false;
};
Ranges ReadRanges(const Stalk& s) {
    Ranges r;
    int seen = 0;
    const uintptr_t list = Get<uintptr_t>(Get<uintptr_t>(s.data + kDataBreaks));
    const uintptr_t states = Get<uintptr_t>(list + s.sequence * kSequenceSize + kStatesAt);
    for (int k = 0; k < s.states; ++k) {
        const uintptr_t actions = Get<uintptr_t>(states + k * kStateSize + kActionsAt);
        const int count = Get<int32_t>(states + k * kStateSize + kActionCount);
        for (int i = 0; i < count && i < 64; ++i) {
            const uintptr_t a = actions + i * kActionSize;
            int* to = nullptr;
            switch (Get<int32_t>(a)) {
                case 3: to = r.show; break;
                case 4: to = r.hide; break;
                case 6: to = r.on; break;
                case 7: to = r.off; break;
                default: continue;
            }
            to[0] = Get<int32_t>(a + 8);
            to[1] = Get<int32_t>(a + 12);
            ++seen;
        }
    }
    const auto sane = [](const int range[2]) { return range[0] >= 0 && range[1] > range[0] && range[1] <= 64; };
    r.ok = seen == 4 && sane(r.hide) && sane(r.show) && sane(r.off) && sane(r.on);
    return r;
}

// One stalk cut: what it was, and what it is now.
struct Felled {
    uintptr_t prop = 0, data = 0;
    float stand[2] = {};  // its stand's place
    int sequence = 0;
    Ranges ranges;
    float was[12] = {};   // its local scale, turn and place
    bool placed = false;  // the mod moved it
    float rows[16] = {};  // the stump's world matrix
    uint32_t stamp = 0;
    unsigned again = 0;   // the rows written again (the game rebuilt them)
    uint64_t bodyAt = 0;  // its collision back on then (0: it is on)
    uintptr_t top = 0;    // the piece
    uint32_t born = 0;    // its birth tick: another piece at the same address has another
    float from = 0.0f;    // its height when cut
    uint64_t sayAt = 0, goneAt = 0;
};
constexpr int kFelledMost = 16;
Felled g_felled[kFelledMost];  // the game's thread
int g_felledCount = 0;
float g_lastStand[2] = {};  // of the last cut
uint64_t g_restoreAt = 0;   // 0: none due
float g_restoreStand[2] = {};
const char* g_restoreWhy = "";
bool OfStand(const Felled& f, const float stand[2]) {
    return std::hypot(f.stand[0] - stand[0], f.stand[1] - stand[1]) < 100.0f;
}
void Drop(int i) {
    for (--g_felledCount; i < g_felledCount; ++i) g_felled[i] = g_felled[i + 1];
}

std::mutex g_metLock;
struct MetProp {
    uintptr_t prop = 0;
    uint64_t at = 0;
};
MetProp g_met[8];  // g_metLock

// Still the stalk that was cut, and cut (one unloaded and made again at its address is whole).
bool Same(const Felled& f) {
    Stalk s;
    return ReadStalk(f.prop, &s) && s.data == f.data && s.now >= s.states;
}
bool TopThere(const Felled& f) {
    return f.top && Get<uintptr_t>(f.top) == g_base + kFragmentVtable &&
           (Get<uint8_t>(f.top + kWorldFlags) & kInWorld) && Get<uint32_t>(f.top + kBorn) == f.born;
}

// The stump's matrix with its shear, which the object's own scale, turn and place cannot hold: its
// world rows (both palette fills, +0x59EC90 and +0x59F050, turn its model pose by them), its joints
// and its render proxy (+0x7BA2D0 copies the joints' matrix there). The game writes them only when
// the thing moves (TransformChanged); Step looks whether it has.
bool WriteRows(uintptr_t prop, const float rows[16]) {
    if (!Write(prop + kMatrix, rows, 12 * sizeof(float))) return false;
    const uintptr_t joints = Get<uintptr_t>(prop + kJoints);
    const int count = Get<int32_t>(prop + kJointCount);
    if (!joints || count < 1 || count > 64) return true;
    float root[16];
    std::memcpy(root, rows, sizeof(root));
    Write(joints, root, sizeof(root));
    const int8_t now = Get<int8_t>(prop + kPoseNow);
    const uintptr_t poses = now >= 0 && now < 8 ? Get<uintptr_t>(prop + kModelPoses + now * 0x18) : 0;
    for (int j = 0; poses && j < count - 1; ++j) {
        float p[16], w[16];
        if (!Read(poses + j * 64, p, sizeof(p))) break;
        for (int r = 0; r < 4; ++r) {
            for (int c = 0; c < 4; ++c) {
                w[r * 4 + c] = p[r * 4] * root[c] + p[r * 4 + 1] * root[4 + c] + p[r * 4 + 2] * root[8 + c] +
                               (r == 3 ? root[12 + c] : 0.0f);
            }
        }
        if (!Write(joints + 64 + j * 64, w, sizeof(w))) break;
    }
    const uintptr_t proxy = Get<uintptr_t>(prop + kProxy);
    return proxy && CallObject(kProxyMoved, proxy);
}

// Its own setters are the ones the mod calls.
bool Moves(uintptr_t object) {
    const uintptr_t vtable = Get<uintptr_t>(object);
    return vtable && Get<uintptr_t>(vtable + kSlotTransformChanged) == At(kTransformChanged) &&
           Get<uintptr_t>(vtable + kSlotVelocity) == At(kSetVelocity) &&
           Get<uintptr_t>(vtable + kSlotSpin) == At(kSetSpin);
}

bool SetStretch(uintptr_t object, float stretch) {  // along its own Z
    const float z = Get<float>(object + kLocal + 8);
    const float to = z * stretch;
    return std::isfinite(to) && to > 0.01f && to < 100.0f && Write(object + kLocal + 8, &to, sizeof(to));
}

float Degrees(float slope) { return std::atan(slope) * 57.29578f; }

// One stalk cut. True when it came apart.
bool CutOne(uintptr_t prop, int index, const Blade& blade, const Fall& fall, uint64_t now) {
    const auto id = static_cast<unsigned long long>(prop);
    Stalk s;
    if (!ReadStalk(prop, &s)) {
        Log("%s: %llX NOT cut: no whole stalk there", kTag, id);
        return false;
    }
    if (!s.whole) {
        Log("%s: %llX NOT cut: it is cut already (state %d of %d)", kTag, id, s.now, s.states);
        return false;
    }
    Felled f;
    f.prop = prop;
    f.data = s.data;
    f.sequence = s.sequence;
    f.stand[0] = g_lastStand[0];
    f.stand[1] = g_lastStand[1];
    f.ranges = ReadRanges(s);
    if (!f.ranges.ok) {
        Log("%s: %llX NOT cut: its sequence is not the one known (it could not be made whole again)", kTag, id);
        return false;
    }
    float m[16];
    Frame frame;
    Cut plan;
    const bool framed = Moves(prop) && Read(prop + kLocal, f.was, sizeof(f.was)) && Read(prop + kMatrix, m, sizeof(m)) &&
                        FrameOf(m, &frame);
    if (framed) plan = Plan(frame, s.shape, blade, fall, index);
    if (!framed) plan.why = "its matrix is not a plain one";
    alignas(16) float at[16];
    if (plan.ok) {  // its origin, the game's cut, to the blade's plane; the top is made from there
        FrameRows(plan.frame, at);
        f.placed = CallVector(kSetMatrix, prop, at);
    }
    t_prop = prop;
    t_piece = 0;
    const bool called = CallBreak(prop, s.sequence, s.states);
    t_prop = 0;
    if (!called) g_ready = false;  // the game's own code faulted: never called again this run
    f.top = t_piece;
    Stalk after;
    const bool broke = called && ReadStalk(prop, &after) && after.now >= after.states;
    if (!broke) {
        if (f.placed) {
            Write(prop + kLocal, f.was, sizeof(f.was));
            CallObject(kTransformChanged, prop);
        }
        Log("%s: %llX NOT cut: the game's sequence %s", kTag, id, called ? "did not run" : "FAULTED: no stalk is cut again until the game restarts");
        return false;
    }
    if (f.placed) {
        StumpRows(plan, f.rows);
        if (SetStretch(prop, plan.stump)) CallVector(kSetMatrix, prop, at);
        WriteRows(prop, f.rows);
        f.stamp = Get<uint32_t>(prop + kStamp);
        if (CallRange(kBodyOff, prop + kBody, f.ranges.on[0], f.ranges.on[1])) f.bodyAt = now + kStumpOffMs;
    }
    bool flies = false;
    if (f.top) {
        f.born = Get<uint32_t>(f.top + kBorn);
        Frame top;
        if (TopThere(f) && Moves(f.top) && Read(f.top + kMatrix, m, sizeof(m)) && FrameOf(m, &top)) {
            if (f.placed) {  // squeezed or stretched along the stalk, its foot still at the cut
                float up = 0.0f;
                for (int k = 0; k < 3; ++k) up += (top.at[k] - plan.frame.at[k]) * plan.frame.z[k];
                if (SetStretch(f.top, plan.top)) {
                    for (int k = 0; k < 3; ++k) top.at[k] += plan.frame.z[k] * up * (plan.top - 1.0f);
                    FrameRows(top, at);
                    CallVector(kSetMatrix, f.top, at);
                }
            }
            alignas(16) const float v[4] = {plan.velocity[0], plan.velocity[1], plan.velocity[2], 0.0f};
            alignas(16) const float w[4] = {plan.spin[0], plan.spin[1], plan.spin[2], 0.0f};
            flies = plan.ok && CallVector(kSetVelocity, f.top, v) && CallVector(kSetSpin, f.top, w);
            f.from = top.at[2];
            f.sayAt = now + kTopSaidMs;
        }
        if (fall.gone > 0.0f) f.goneAt = now + static_cast<uint64_t>(fall.gone * 1000.0f);
    }
    if (g_felledCount == kFelledMost) Drop(0);  // the oldest stays as it is
    g_felled[g_felledCount++] = f;
    if (plan.ok) {
        Log("%s: stalk %d, %llX (%016llX): CUT %.0f cm up its %.0f (the blade's plane at %.0f), the face %.0f deg "
            "(the blade %.0f, the game's own %.0f): stump x%.2f, shear %.2f; its top %llX %s x%.2f, %.0f cm/s along the "
            "swing and %.0f up, %.1f rad/s; state %d of %d",
            kTag, index + 1, id, static_cast<unsigned long long>(s.name), plan.height, s.shape.high - s.shape.low,
            plan.wanted, Degrees(plan.slope), Degrees(plan.bladeSlope), Degrees(s.shape.slope), plan.stump, plan.shear,
            static_cast<unsigned long long>(f.top), !f.top ? "NOT handed over" : flies ? "flies" : "NOT pushed", plan.top,
            std::hypot(plan.velocity[0], plan.velocity[1]), plan.velocity[2], std::hypot(plan.spin[0], plan.spin[1]),
            after.now, after.states);
    } else {
        Log("%s: stalk %d, %llX (%016llX): CUT at the game's own place (%s); its top %llX; state %d of %d", kTag,
            index + 1, id, static_cast<unsigned long long>(s.name), plan.why,
            static_cast<unsigned long long>(f.top), after.now, after.states);
    }
    return true;
}

// One stalk whole again: the sequence's ranges the other way round, its state 0, its own place.
bool MakeWhole(const Felled& f) {
    if (!Same(f)) return false;
    const Ranges& r = f.ranges;
    bool ok = CallRange(kHide, f.prop, r.show[0], r.show[1]) && CallRange(kShow, f.prop, r.hide[0], r.hide[1]) &&
              CallRange(kBodyOff, f.prop + kBody, r.on[0], r.on[1]) &&
              CallRange(kBodyOn, f.prop + kBody, r.off[0], r.off[1]);
    const int32_t none = 0;
    ok = Write(Get<uintptr_t>(Get<uintptr_t>(f.prop + kBreaks)) + f.sequence * kNowSize, &none, sizeof(none)) && ok;
    if (f.placed) ok = Write(f.prop + kLocal, f.was, sizeof(f.was)) && CallObject(kTransformChanged, f.prop) && ok;
    return ok;
}

}  // namespace

void Install(uintptr_t base) {
    g_base = base;
    g_ready = base && pieces::FindAll(kTag, kPieces, kPieceCount, g_found);
    if (g_ready) {
        g_spawnHook = safetyhook::create_inline(reinterpret_cast<void*>(At(kSpawn)), reinterpret_cast<void*>(&OnSpawn));
    }
    Log("%s: the game's own clean cut %s%s", kTag, g_ready ? "ready" : "NOT ready: the stalks stay whole",
        !g_ready ? "" : g_spawnHook ? ", the tops handed over" : "; the tops NOT handed over: they fall as the game drops them");
}

void Remove() {
    g_ready = false;
    g_spawnHook = {};
}

void Met(uintptr_t prop) {
    std::lock_guard lock(g_metLock);
    const uint64_t now = GetTickCount64();
    MetProp* to = &g_met[0];
    for (MetProp& m : g_met) {
        if (m.prop == prop) {
            m.at = now;
            return;
        }
        if (m.at < to->at) to = &m;
    }
    *to = MetProp{prop, now};
}

int FindStalks(const float pos[3], float feet, uintptr_t jin, uintptr_t out[kStalksFound]) {
    if (!jin || !groundray::CanCast()) return -1;
    int count = 0;
    constexpr float kHalf = 150.0f, kSide = 90.0f, kEach = 6.0f, kThrough = 12.0f;
    const float ways[2][2] = {{1.0f, 0.0f}, {0.0f, 1.0f}};
    for (const float up : {80.0f, 105.0f, 130.0f}) {
        for (const auto& w : ways) {
            for (float o = -kSide; o <= kSide; o += kEach) {
                const float x = pos[0] - w[1] * o, y = pos[1] + w[0] * o;
                float from[3] = {x - w[0] * kHalf, y - w[1] * kHalf, feet + up};
                const float to[3] = {x + w[0] * kHalf, y + w[1] * kHalf, feet + up};
                for (int n = 0; n < 6; ++n) {  // and on behind each one met
                    groundray::BladeHit hit;
                    int type = -1;
                    const uintptr_t prop = groundray::CastProp(from, to, jin, &hit, &type);
                    if (!prop) break;
                    Stalk s;
                    bool known = type != propkind::kBreakable || !ReadStalk(prop, &s) || !s.whole;
                    for (int i = 0; i < count && !known; ++i) known = out[i] == prop;
                    if (!known && count < kStalksFound) out[count++] = prop;
                    from[0] = hit.at[0] + w[0] * kThrough;
                    from[1] = hit.at[1] + w[1] * kThrough;
                    if ((to[0] - from[0]) * w[0] + (to[1] - from[1]) * w[1] <= 1.0f) break;
                }
            }
        }
    }
    return count;
}

int Fell(const float pos[3], const uintptr_t* found, int count, const Blade& blade, const Fall& fall, uint64_t now) {
    if (!g_ready || !fall.on) return 0;
    uintptr_t all[kStalksFound] = {};
    int n = 0;
    const auto add = [&](uintptr_t prop) {
        for (int i = 0; i < n; ++i) {
            if (all[i] == prop) return;
        }
        if (prop && n < kStalksFound) all[n++] = prop;
    };
    for (int i = 0; i < count; ++i) add(found[i]);
    {
        std::lock_guard lock(g_metLock);
        for (const MetProp& m : g_met) {
            Stalk s;
            if (!m.prop || now > m.at + kMetMs || !ReadStalk(m.prop, &s) || !s.whole) continue;
            const float x = Get<float>(m.prop + kMatrix + 48), y = Get<float>(m.prop + kMatrix + 52);
            if (std::hypot(x - pos[0], y - pos[1]) <= kStandLevel) add(m.prop);
        }
    }
    g_lastStand[0] = pos[0];
    g_lastStand[1] = pos[1];
    int cut = 0;
    for (int i = 0; i < n; ++i) cut += CutOne(all[i], i, blade, fall, now) ? 1 : 0;
    Log("%s: %d of %d stalk(s) came apart (%u piece(s) from the game so far)", kTag, cut, n,
        g_pieces.load(std::memory_order_relaxed));
    return cut;
}

void Step(uint64_t now) {
    if (!g_ready || g_felledCount == 0) return;
    if (g_restoreAt != 0 && now >= g_restoreAt) {
        g_restoreAt = 0;
        int whole = 0, tops = 0, of = 0;
        for (int i = g_felledCount - 1; i >= 0; --i) {
            if (!OfStand(g_felled[i], g_restoreStand)) continue;
            ++of;
            whole += MakeWhole(g_felled[i]) ? 1 : 0;
            if (TopThere(g_felled[i])) tops += CallObject(kDisable, g_felled[i].top) ? 1 : 0;
            Drop(i);
        }
        Log("%s: %s: %d of %d stalk(s) whole again, %d top(s) taken away", kTag, g_restoreWhy, whole, of, tops);
    }
    int gone = 0;
    for (int i = g_felledCount - 1; i >= 0; --i) {
        Felled& f = g_felled[i];
        if (!Same(f)) {
            Log("%s: %llX is no longer there (the stand was unloaded): left", kTag,
                static_cast<unsigned long long>(f.prop));
            Drop(i);
            continue;
        }
        if (f.placed) {
            const uint32_t stamp = Get<uint32_t>(f.prop + kStamp);
            if (stamp != f.stamp) {  // the game rebuilt its matrix, without the shear
                f.stamp = stamp;
                WriteRows(f.prop, f.rows);
                if (++f.again <= 3) {
                    Log("%s: %llX: the game rebuilt the stump's matrix: its slant written again (%u)", kTag,
                        static_cast<unsigned long long>(f.prop), f.again);
                }
            }
            if (f.bodyAt != 0 && now >= f.bodyAt) {
                f.bodyAt = 0;
                CallRange(kBodyOn, f.prop + kBody, f.ranges.on[0], f.ranges.on[1]);
            }
        }
        if (f.sayAt != 0 && now >= f.sayAt) {
            f.sayAt = 0;
            float m[16];
            const bool there = TopThere(f) && Read(f.top + kMatrix, m, sizeof(m));
            Log("%s: the top %llX %.1f s after the cut: %s, %.0f cm lower, its axis %.0f deg from upright", kTag,
                static_cast<unsigned long long>(f.top), kTopSaidMs / 1000.0, there ? "there" : "GONE",
                there ? f.from - m[14] : 0.0f,
                there ? std::acos(std::fmin(1.0f, std::fabs(m[10]) / std::fmax(0.01f, std::sqrt(Dot(m + 8, m + 8))))) * 57.29578f
                      : 0.0f);
        }
        if (f.goneAt != 0 && now >= f.goneAt) {
            f.goneAt = 0;
            if (TopThere(f)) gone += CallObject(kDisable, f.top) ? 1 : 0;
            f.top = 0;
        }
    }
    if (gone > 0) Log("%s: %d top(s) taken away", kTag, gone);
}

void Restore(const char* why, uint64_t now, uint64_t wait, const float* pos) {
    if (g_felledCount == 0) return;
    for (int k = 0; k < 2; ++k) g_restoreStand[k] = pos ? pos[k] : g_lastStand[k];
    g_restoreAt = now + wait;
    g_restoreWhy = why;
}

void Forget() {
    g_felledCount = 0;
    g_restoreAt = 0;
}

}  // namespace tsv::bamboocut
