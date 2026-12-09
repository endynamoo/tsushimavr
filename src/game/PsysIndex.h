#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

// The global particle-system index: a one-time, read-only scan of the game's memory for its
// psys resources, for the names no object's prefab table near Jin holds (docs/CHI-HOMURA.md
// "The global scan"). Pure, no game code; tested in tests/psys_index_selftest.cpp. The game's
// side (the walk of the address space, the guarded reads, the thread) is PsysIndexGame.cpp.
//
// Why (bout 243, 2026-12-09): with the holder fixed, the 27 tables of the katana, Jin, their
// parents and Jin's things held NO particle system at all ("list: 0"). The fire blade's
// `fire_blade` is a row of a 72-row table in core_common.sprig (beside `arrow_fire`, and the
// short name `BELL`): the table of a script resource, not of a prefab near Jin. TRIGGER_PSYS
// (+0xCEFC60) takes the table of the SCRIPT that runs ([ctx+0x10]), and no exe global points at
// it. So the scan finds the psys itself, two ways in one pass:
// - **a row**: a word equal to a wanted name hash, the next word a holder whose first word is a
//   resource of kind 0x3C8 (exactly what the game's search +0x9D4D70 reads, then +0x58DA86);
// - **its own name**: a resource whose kind at +0x10 is 0x3C8, whose first word is a vtable in
//   the exe's image, and whose +0x18 is its name hash (+0x6DAF6D writes a name hash there).
// A row agrees with the resource's own name when the resource's +0x18 is the row's hash (logged).
namespace tsv::psysindex {

inline constexpr int32_t kPsysKind = 0x3C8;
inline constexpr uintptr_t kResKind = 0x10, kResName = 0x18;

// A 64K-bit filter on a value's mix (a multiply's top 16 bits): almost every word of memory
// misses it with one load. Pointers and hashes both spread well.
struct Filter {
    uint64_t bits[1024] = {};
    static constexpr uint32_t Key(uint64_t v) {
        return static_cast<uint32_t>((v * 0x9E3779B97F4A7C15ull) >> 48);
    }
    void Add(uint64_t v) { bits[Key(v) >> 6] |= 1ull << (Key(v) & 63); }
    bool Maybe(uint64_t v) const { return (bits[Key(v) >> 6] >> (Key(v) & 63)) & 1; }
};

// The values a pass looks for (name hashes, or pointers for the owner chase): a few, filtered.
inline constexpr int kMostWanted = 96;
struct Wanted {
    Filter filter;
    uint64_t values[kMostWanted] = {};
    int count = 0;
    bool Add(uint64_t v) {
        if (!v || Has(v)) return true;
        if (count >= kMostWanted) return false;
        values[count++] = v;
        filter.Add(v);
        return true;
    }
    bool Has(uint64_t v) const {
        if (!filter.Maybe(v)) return false;
        for (int i = 0; i < count; ++i) {
            if (values[i] == v) return true;
        }
        return false;
    }
};

// The pass over `n` words at `q` (address `at` of q[0], 8-aligned). For each word:
// - its low half the psys kind (a resource's +0x10): `sink.Self(res, vtable, name)` when the word
//   two before is in the image (`sink.InImage`) and the word after (the name) is not 0;
// - a wanted value: `sink.Hit(address, value, next)` (`next` the word after it, 0 at the end).
// Returns how many words were read. Pure: the caller guards the reads.
template <typename Sink>
size_t ScanWords(const uint64_t* q, size_t n, uintptr_t at, const Wanted* wanted, bool selves, Sink& sink) {
    for (size_t i = 0; i < n; ++i) {
        const uint64_t v = q[i];
        if (selves && static_cast<uint32_t>(v) == static_cast<uint32_t>(kPsysKind) && i >= 2 && i + 1 < n) {
            const uint64_t vt = q[i - 2], name = q[i + 1];
            if (name && sink.InImage(vt)) sink.Self(at + (i - 2) * 8, vt, name);
        }
        if (wanted && wanted->filter.Maybe(v) && wanted->Has(v)) {
            sink.Hit(at + i * 8, v, i + 1 < n ? q[i + 1] : 0);
        }
    }
    return n;
}

// How a psys was found.
enum class Way : uint8_t { None, Row, Self };

inline const char* WayName(Way w) {
    switch (w) {
        case Way::Row: return "a table row (name hash, holder, resource of kind 0x3C8)";
        case Way::Self: return "its own name (kind 0x3C8 at +0x10, name at +0x18, vtable in the exe)";
        case Way::None: break;
    }
    return "not found";
}

struct Entry {
    uint64_t hash = 0;
    uintptr_t res = 0;
    uintptr_t vtable = 0;
    uintptr_t row = 0;     // the row's address (Way::Row), else 0
    uintptr_t holder = 0;  // the row's holder (Way::Row), else 0
    Way way = Way::None;
    bool agrees = false;   // a row whose resource's own +0x18 is the row's hash
    int copies = 1;        // how many found for this hash
};

// The index: entries sorted by hash, one per hash (a row beats its own name; the first of a kind
// stays). `Sort` after adding, then `Find`.
struct Index {
    Entry* entries = nullptr;
    int count = 0;
    int room = 0;
    int dropped = 0;  // past the room

    void Add(const Entry& e) {
        if (count < room) {
            entries[count++] = e;
        } else {
            ++dropped;
        }
    }
    // Sorted by hash (rows before selves for one hash, then by address), duplicates merged.
    void Sort() {
        std::sort(entries, entries + count, [](const Entry& a, const Entry& b) {
            if (a.hash != b.hash) return a.hash < b.hash;
            if (a.way != b.way) return a.way == Way::Row;
            return a.res < b.res;
        });
        int out = 0;
        for (int i = 0; i < count; ++i) {
            if (out > 0 && entries[out - 1].hash == entries[i].hash) {
                Entry& kept = entries[out - 1];
                if (entries[i].res != kept.res) ++kept.copies;
                if (entries[i].res == kept.res && entries[i].way == Way::Self && kept.way == Way::Row) {
                    kept.agrees = true;
                }
                continue;
            }
            entries[out++] = entries[i];
        }
        count = out;
    }
    const Entry* Find(uint64_t hash) const {
        int lo = 0, hi = count - 1;
        while (lo <= hi) {
            const int mid = lo + (hi - lo) / 2;
            if (entries[mid].hash == hash) return &entries[mid];
            if (entries[mid].hash < hash) {
                lo = mid + 1;
            } else {
                hi = mid - 1;
            }
        }
        return nullptr;
    }
};

// A row's table start: from the row at `row` (its hash `hash`), back while the rows before stay
// sorted (signed, as +0x9D4D70 compares) with readable holders, up to `most` rows.
// `readRow(address, &hash, &holder)` reads one row. Returns the first row's address; `*index` is
// the row's place in the table.
template <typename ReadRow>
uintptr_t RowsStart(uintptr_t row, uint64_t hash, int most, ReadRow readRow, int* index) {
    uintptr_t at = row;
    int64_t above = static_cast<int64_t>(hash);
    int k = 0;
    for (; k < most; ++k) {
        uint64_t h = 0, holder = 0;
        if (!readRow(at - 16, &h, &holder) || holder < 0x10000 || static_cast<int64_t>(h) >= above) break;
        above = static_cast<int64_t>(h);
        at -= 16;
    }
    if (index) *index = k;
    return at;
}

// The rows' count from the start: forward while sorted with readable holders, up to `most`.
template <typename ReadRow>
int RowsCount(uintptr_t start, int most, ReadRow readRow) {
    int k = 0;
    int64_t below = INT64_MIN;
    bool first = true;
    for (; k < most; ++k) {
        uint64_t h = 0, holder = 0;
        if (!readRow(start + static_cast<uintptr_t>(k) * 16, &h, &holder) || holder < 0x10000) break;
        if (!first && static_cast<int64_t>(h) <= below) break;
        first = false;
        below = static_cast<int64_t>(h);
    }
    return k;
}

}  // namespace tsv::psysindex
