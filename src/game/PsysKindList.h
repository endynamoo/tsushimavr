#pragma once

// The game's loaded particle systems, walked the way the game walks them (docs/GRASS-TOUCH.md
// "Why nothing was fed"). No game or Windows code here: the walk takes a guarded reader, so it is
// tested on its own (grass_touch_selftest).
//
// [static, build v1053.9.1110.1020] Every prefab resource whose kind is 0x2C8 to 0x488 (a particle
// system, kind 0x3C8, among them) is linked into a list of the global scene when its package loads
// (+0x99FE9B calls +0x847C20). The scene is exe+0x1ED1FD0; the list of kind K is {first, last} at
// scene + 0x12078 + K * 16 (+0x85F2C0); a resource's next is at +0x20 (its previous at +0x28),
// its kind at +0x10 and its own name hash at +0x18. The game walks the psys list itself
// (+0x74DB10: mov edx, 0x3C8; lea rcx, [scene]; call +0x85F2C0; next = [res + 0x20]). Each psys
// resource keeps its live instances: handles at [res + 0x90], count [res + 0x98], the instance
// the handle's first word (+0x747BB1).
//
// So a psys is found by its own name hash wherever it was loaded from, not only when one of Jin's
// prefab tables holds it: the old lookup's blind spot.

#include <cstdint>

namespace tsv::psyskinds {

inline constexpr uintptr_t kScene = 0x1ED1FD0;     // the global scene
inline constexpr uintptr_t kKindLists = 0x12078;   // its per-kind lists
inline constexpr uintptr_t kKindStride = 0x10;     // {first, last}
inline constexpr uintptr_t kNext = 0x20;           // a resource's next in its kind's list
inline constexpr uintptr_t kKind = 0x10;           // a resource's kind (32 bits)
inline constexpr uintptr_t kOwnHash = 0x18;        // a resource's own name hash
inline constexpr uintptr_t kInstances = 0x90;      // its live instances' handles
inline constexpr uintptr_t kInstanceCount = 0x98;  // and their count (32 bits)
inline constexpr int32_t kPsysKind = 0x3C8;
inline constexpr int kMostLoaded = 1 << 15;        // a walk's bound
inline constexpr int32_t kMostInstances = 4096;    // a resource's count above this is not one

// The list of `kind`, in the game at `base`.
inline uintptr_t ListHead(uintptr_t base, int32_t kind) {
    return base + kScene + kKindLists + static_cast<uintptr_t>(kind) * kKindStride;
}

enum class Walked {
    kEnd,      // the list's end (a next of 0)
    kStopped,  // the visitor asked to stop
    kCut,      // more than `most`: stopped
    kBroken,   // a read failed, an address too low, or a loop
};

inline const char* WalkedName(Walked w) {
    switch (w) {
        case Walked::kEnd: return "the whole list";
        case Walked::kStopped: return "stopped when found";
        case Walked::kCut: return "CUT at its bound";
        case Walked::kBroken: return "BROKEN (a bad read or a loop)";
    }
    return "?";
}

// Walks the list whose first entry is the word at `head`: `visit(resource)` for each one (false
// stops the walk). `read(address, uint64_t*)` is a guarded read. A next that points back at the
// entry or at the first is a loop (the walk is refused); at most `most` entries are visited.
template <typename Read, typename Visit>
Walked Walk(uint64_t head, Read read, Visit visit, int most, int* count) {
    *count = 0;
    uint64_t first = 0;
    if (!read(head, &first)) return Walked::kBroken;
    uint64_t at = first;
    while (at != 0) {
        if (at < 0x10000) return Walked::kBroken;
        if (*count >= most) return Walked::kCut;
        ++*count;
        if (!visit(at)) return Walked::kStopped;
        uint64_t next = 0;
        if (!read(at + kNext, &next)) return Walked::kBroken;
        if (next == at || next == first) return Walked::kBroken;
        at = next;
    }
    return Walked::kEnd;
}

// The resources with the most live instances (a census), largest first.
struct Ranked {
    uint64_t hash = 0;
    uint64_t res = 0;
    int32_t instances = 0;
};

// `r` put into `top` (n kept, at most `room`) by its instances, largest first; ties keep the
// first seen. Returns the new count.
inline int KeepTop(Ranked* top, int n, int room, const Ranked& r) {
    if (room <= 0) return 0;
    int at = n;
    while (at > 0 && top[at - 1].instances < r.instances) --at;
    if (at >= room) return n;
    const int last = n < room ? n : room - 1;
    for (int i = last; i > at; --i) top[i] = top[i - 1];
    top[at] = r;
    return n < room ? n + 1 : room;
}

}  // namespace tsv::psyskinds
