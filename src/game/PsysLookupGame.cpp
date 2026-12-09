#include "game/PsysLookupGame.h"

#include "game/PsysIndexGame.h"

#include <windows.h>

#include <cstdio>
#include <cstring>

namespace tsv::psyslookup {
namespace {

// An object's prefab data at +0x28; its tables' holder at data+0x30, the table its first word;
// rows {hash, holder} (16 bytes, sorted signed) at table+0x30, count table+0x38 (+0x9D4D70).
constexpr uintptr_t kObjData = 0x28, kDataTables = 0x30, kTableRows = 0x30, kTableCount = 0x38;
// A resource's kind at +0x10, its own name hash at +0x18 (+0x59F740, +0x6DAF78).
constexpr uintptr_t kResKind = 0x10, kResHash = 0x18;
// A node's parent at +0x38; its children: the first at +0x2C8, each one's next at +0x40.
constexpr uintptr_t kParent = 0x38, kChildren = 0x2C8, kNextChild = 0x40;
constexpr int32_t kTableMost = 1 << 16;
constexpr int kMostAncestors = 6;
constexpr int kMostChildren = 256;
constexpr int kMostThings = 32;

// No C++ objects in the functions with __try.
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

bool ReadWord(uint64_t address, uint64_t* out) { return ReadValue(static_cast<uintptr_t>(address), out); }

// `object` and its parents (up to six), each with its table, as `self` then `parent` sources.
int Chain(uintptr_t object, fxcat::Source self, fxcat::Source parent, fxcat::Owner* out, int room) {
    int n = 0;
    uintptr_t at = object;
    for (int k = 0; at >= 0x10000 && k <= kMostAncestors && n < room; ++k) {
        n = fxcat::AddOwner(out, n, room, at, PrefabTable(at), k == 0 ? self : parent);
        uintptr_t up = 0;
        if (!ReadValue(at + kParent, &up) || up < 0x10000 || up == at) break;
        at = up;
    }
    return n;
}

// The live psys under `object` whose own name hash is `hash`, or 0.
uintptr_t LiveUnder(uintptr_t object, uint64_t hash, bool (*skip)(uintptr_t), uintptr_t* instance) {
    uintptr_t child = 0;
    if (object < 0x10000 || !ReadValue(object + kChildren, &child)) return 0;
    for (int k = 0; child >= 0x10000 && k < kMostChildren; ++k) {
        uintptr_t res = 0;
        uint64_t own = 0;
        if (!(skip && skip(child)) && ReadValue(child + kObjData, &res) && IsPsys(res) &&
            ReadValue(res + kResHash, &own) && own == hash) {
            *instance = child;
            return res;
        }
        if (!ReadValue(child + kNextChild, &child)) break;
    }
    return 0;
}

}  // namespace

uintptr_t PrefabTable(uintptr_t object) {
    uintptr_t data = 0, tables = 0, table = 0;
    return object >= 0x10000 && ReadValue(object + kObjData, &data) &&
                   ReadValue(data + kDataTables, &tables) && ReadValue(tables, &table) &&
                   table >= 0x10000
               ? table
               : 0;
}

bool TableRows(uintptr_t table, uintptr_t* rows, int32_t* count) {
    return table && ReadValue(table + kTableRows, rows) && ReadValue(table + kTableCount, count) &&
           *rows >= 0x10000 && *count > 0 && *count <= kTableMost;
}

bool Row(uintptr_t rows, int32_t i, uint64_t* hash, uintptr_t* res) {
    uint64_t row[2] = {};
    if (!Read(rows + static_cast<uintptr_t>(i) * 16, row, sizeof(row))) return false;
    *hash = row[0];
    *res = static_cast<uintptr_t>(fxcat::RowResource(row[1], ReadWord));
    return true;
}

bool IsPsys(uintptr_t res) {
    int32_t kind = 0;
    return res >= 0x10000 && ReadValue(res + kResKind, &kind) && fxcat::IsPsys(kind);
}

uintptr_t PsysIn(uintptr_t table, uint64_t hash) {
    uintptr_t rows = 0;
    int32_t count = 0;
    if (!TableRows(table, &rows, &count)) return 0;
    int lo = 0, hi = count - 1;
    while (lo <= hi) {
        const int mid = lo + (hi - lo) / 2;
        uint64_t got = 0;
        if (!ReadValue(rows + static_cast<uintptr_t>(mid) * 16, &got)) return 0;
        if (got == hash) {
            uint64_t h = 0;
            uintptr_t res = 0;
            return Row(rows, mid, &h, &res) && IsPsys(res) ? res : 0;
        }
        if (static_cast<int64_t>(got) < static_cast<int64_t>(hash)) {
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }
    return 0;
}

int Owners(uintptr_t jin, uintptr_t katana, bool bladeFirst, fxcat::Owner* out, int room) {
    fxcat::Owner k[kMostAncestors + 1], j[kMostAncestors + 1], t[kMostThings];
    const int kn = katana ? Chain(katana, fxcat::Source::Katana, fxcat::Source::KatanaParent, k,
                                  kMostAncestors + 1)
                          : 0;
    const int jn = jin ? Chain(jin, fxcat::Source::Jin, fxcat::Source::JinParent, j, kMostAncestors + 1) : 0;
    int tn = 0;
    uintptr_t child = 0;
    if (jin && ReadValue(jin + kChildren, &child)) {
        for (int c = 0; child >= 0x10000 && c < kMostChildren && tn < kMostThings; ++c) {
            uintptr_t res = 0;
            // A psys instance's own data is its psys, not a prefab with a table: left out.
            if (!(ReadValue(child + kObjData, &res) && IsPsys(res))) {
                tn = fxcat::AddOwner(t, tn, kMostThings, child, PrefabTable(child), fxcat::Source::JinThing);
            }
            if (!ReadValue(child + kNextChild, &child)) break;
        }
    }
    return fxcat::SearchOrder(bladeFirst, k, kn, j, jn, t, tn, out, room);
}

uintptr_t Find(uintptr_t jin, uintptr_t katana, bool bladeFirst, uint64_t hash, Found* found,
               bool (*skip)(uintptr_t object)) {
    Found f;
    fxcat::Owner owners[kMostOwners];
    const int n = Owners(jin, katana, bladeFirst, owners, kMostOwners);
    f.searched = n;
    const int at = fxcat::FirstOwner(owners, n, hash, [](uint64_t table, uint64_t h) {
        return PsysIn(static_cast<uintptr_t>(table), h) != 0;
    });
    if (at >= 0) {
        f.res = PsysIn(static_cast<uintptr_t>(owners[at].table), hash);
        f.source = owners[at].source;
        f.owner = static_cast<uintptr_t>(owners[at].object);
        f.table = static_cast<uintptr_t>(owners[at].table);
    } else {
        uintptr_t instance = 0;
        uintptr_t res = LiveUnder(bladeFirst ? katana : jin, hash, skip, &instance);
        if (!res) res = LiveUnder(bladeFirst ? jin : katana, hash, skip, &instance);
        if (res) {
            f.res = res;
            f.source = fxcat::Source::Live;
            f.owner = instance;
        }
    }
    if (!f.res) {
        // No table near Jin holds it (bout 243: they held no psys at all): the global scan.
        psysindex::Want(hash);
        psysindex::Entry how;
        if (const uintptr_t res = psysindex::Lookup(hash, &how)) {
            f.res = res;
            f.source = fxcat::Source::Global;
            f.owner = how.holder;
            f.global = how;
        } else {
            psysindex::Request("a psys not in the tables near Jin");
            f.scanning = psysindex::Now() == psysindex::State::Scanning;
        }
    }
    if (found) *found = f;
    return f.res;
}

void Describe(const Found& f, char* out, size_t size) {
    if (!f.res) {
        std::snprintf(out, size, "NOT in any of the %d table(s) searched (the katana's and Jin's, "
                      "their parents', Jin's things') nor live under them%s", f.searched,
                      f.scanning ? "; the global scan still runs (tried again)"
                                 : "; nor in the global scan of the game's memory");
    } else if (f.source == fxcat::Source::Global) {
        psysindex::Describe(f.global, out, size);
    } else if (f.source == fxcat::Source::Live) {
        std::snprintf(out, size, "%s (instance %llX)", fxcat::SourceName(f.source),
                      static_cast<unsigned long long>(f.owner));
    } else {
        std::snprintf(out, size, "%s (owner %llX, table %llX; %d table(s) in the search)",
                      fxcat::SourceName(f.source), static_cast<unsigned long long>(f.owner),
                      static_cast<unsigned long long>(f.table), f.searched);
    }
}

}  // namespace tsv::psyslookup
