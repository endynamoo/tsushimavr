#pragma once

// The sun's shadow mask probe (game_fg.txt `mask_probe=1`; docs/UPSCALE.md "The sun's shadow mask
// per eye"). Read-only: it names, per eye, the D3D12 resource the game's sun shadow mask pass writes,
// so one headset session (with draw_trace.txt) can show its states and whether it is reused, before
// a per-eye copy of it is built for frame generation's made frames (`shadow_hold=mask`, not built).
//
// [static, build v1053.9.1110.1020, read-only copy of the exe]
// - The pass +0x64FB70(rcx, context rdx, camera r8, mask r9) runs once per drawn cascade; r9 is the
//   mask's 0x20-byte texture object ([+0x338AEF0]+0x48). At +0x64FCCF..+0x64FCF2 it copies the object
//   to [rsp+0x60] (+0x6C overwritten with 0x202001), and +0x64FCF7 calls +0x7E0FE0(&copy), which makes
//   the mask's UAV (ID3D12Device::CreateUnorderedAccessView with the looked-up resource).
// - The hook is right after that call (+0x64FCFC, `lea rcx, [rsp+0x80]`): the texture exists by then
//   (+0x7E0FE0 makes sure of it through +0x4FCD50), and [rsp+0x70] is the object's +0x10 (its record),
//   [rsp+0x7C] its +0x1C (flags; bit 0x4000000: made).
// - +0x501810(record), the game's lookup, done here with reads only: i = [record+0x38]; when it is
//   negative the entry is [record+0x20] itself (+0x50183F; the 11:31 session's mask took that path
//   every time: `failed: no index`, fix/fg-distant-shadows); k = [record+0x3C] when the dword +0x149CEA8 is not 0, else 0; entry =
//   [[[+0x149CD38] + i*24] + k*8]; the ID3D12Resource* is [entry+8].
// - The record's description from +0x40: format, width (+0x44), height (+0x48), dimension (+0x50).
//
// Pure: no Windows code. tests/shadow_mask_probe_selftest.cpp checks it.

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

namespace tsv::maskprobe {

inline constexpr uint32_t kPass = 0x64FB70;
inline constexpr uint32_t kCopy = 0x64FCCF;    // lea rcx, [rsp+0x60] ... the object copied
inline constexpr uint32_t kUavCall = 0x64FCF7;  // call +0x7E0FE0
inline constexpr uint32_t kSite = 0x64FCFC;     // lea rcx, [rsp+0x80]: the hook
inline constexpr uint32_t kUavMake = 0x7E0FE0;
inline constexpr uint32_t kLookup = 0x501810;
inline constexpr uint32_t kSubFlag = 0x149CEA8;  // dword: records have per-frame copies (k)
inline constexpr uint32_t kTable = 0x149CD38;    // pointer to the rows (24 bytes each)
inline constexpr uint32_t kRecordAt = 0x70;      // rsp + this at the hook: the object's +0x10
inline constexpr uint32_t kFlagsAt = 0x7C;       // rsp + this at the hook: the object's +0x1C
inline constexpr uint32_t kMade = 0x4000000;
inline constexpr uint32_t kIndex = 0x38, kSub = 0x3C;
inline constexpr uint32_t kDirect = 0x20;  // the entry when the index is negative (+0x50183F)
inline constexpr uint32_t kFormat = 0x40, kWidth = 0x44, kHeight = 0x48, kDimension = 0x50;
inline constexpr int kMostSub = 8;  // a k beyond this is not read

// The bytes at kCopy (through the call and the hook's instruction), and at the lookup.
inline constexpr const char* kCopyPattern =
    "48 8D 4C 24 60 0F 10 0F 0F 10 47 10 66 0F 7E CB 0F 11 4C 24 60 C7 44 24 6C 01 20 20 00 0F B7 FB "
    "C1 EB 10 0F 11 44 24 70 E8 ?? ?? ?? ?? 48 8D 8C 24 80 00 00 00";
inline constexpr const char* kLookupPattern =
    "48 63 41 38 85 C0 78 27 83 3D ?? ?? ?? ?? 00 74 05 8B 51 3C EB 02 33 D2 48 8B 0D ?? ?? ?? ?? 48 8D "
    "04 40 48 63 D2 48 8B 04 C1 48 8B 04 D0 C3 48 8B 41 20 C3";

inline size_t PatternSize(const char* pattern) {
    size_t n = 0;
    for (const char* p = pattern; *p;) {
        while (*p == ' ') ++p;
        if (!*p) break;
        ++n;
        p += 2;
    }
    return n;
}

// Whether `bytes` (PatternSize long) match; "??" matches anything.
inline bool Matches(const uint8_t* bytes, const char* pattern) {
    if (!bytes) return false;
    size_t i = 0;
    for (const char* p = pattern; *p;) {
        while (*p == ' ') ++p;
        if (!*p) break;
        if (p[0] != '?') {
            const auto hex = [](char c) { return c <= '9' ? c - '0' : (c & ~0x20) - 'A' + 10; };
            if (bytes[i] != static_cast<uint8_t>(hex(p[0]) * 16 + hex(p[1]))) return false;
        }
        ++i;
        p += 2;
    }
    return true;
}

inline int32_t Rel32(const uint8_t* at) {
    int32_t v = 0;
    std::memcpy(&v, at, sizeof(v));
    return v;
}

// `fetch(rva, size)` gives the image's bytes (or null). The call is +0x7E0FE0's, and the lookup's
// two globals are kSubFlag and kTable.
template <typename Fetch>
bool CheckPlaces(Fetch&& fetch) {
    const uint8_t* copy = fetch(kCopy, PatternSize(kCopyPattern));
    if (!Matches(copy, kCopyPattern)) return false;
    const uint32_t call = kUavCall - kCopy;
    if (kUavCall + 5 + Rel32(copy + call + 1) != kUavMake) return false;
    if (kSite != kUavCall + 5) return false;
    const uint8_t* look = fetch(kLookup, PatternSize(kLookupPattern));
    if (!Matches(look, kLookupPattern)) return false;
    // cmp dword [rip+rel], 0 at +8 (7 bytes); mov rcx, [rip+rel] at +0x18 (7 bytes).
    if (kLookup + 0x8 + 7 + Rel32(look + 0x8 + 2) != kSubFlag) return false;
    if (kLookup + 0x18 + 7 + Rel32(look + 0x18 + 3) != kTable) return false;
    return true;
}

// --- The walk --------------------------------------------------------------------------------------

enum class Step : uint8_t { Ok = 0, NotMade, NoRecord, NoIndex, BadSub, NoTable, NoRow, NoEntry, NoResource, Count };

inline const char* StepName(Step s) {
    switch (s) {
        case Step::Ok: return "ok";
        case Step::NotMade: return "not made";
        case Step::NoRecord: return "no record";
        case Step::NoIndex: return "no index";
        case Step::BadSub: return "k out of range";
        case Step::NoTable: return "no table";
        case Step::NoRow: return "no row";
        case Step::NoEntry: return "no entry";
        case Step::NoResource: return "no resource";
        default: return "?";
    }
}

struct Found {
    Step step = Step::NotMade;
    uint64_t record = 0;
    int32_t index = -1;
    int32_t k = 0;
    bool perFrame = false;  // kSubFlag set: the record has per-frame copies
    uint64_t resource = 0;  // the ID3D12Resource* (never called: a number for the log and the trace)
    uint64_t other = 0;     // the other copy's resource (k ^ 1) when perFrame, else 0
    uint32_t format = 0, width = 0, height = 0, dimension = 0;
};

inline bool Plausible(uint64_t p) { return p >= 0x10000 && p < 0x800000000000ull && (p & 7) == 0; }

// `read(address, out, size)` is a guarded read. `flags` and `record` as the hook read them.
template <typename Read>
Found Walk(uint64_t base, uint32_t flags, uint64_t record, Read&& read) {
    Found f;
    if (!(flags & kMade)) return f;
    f.record = record;
    if (!Plausible(record)) {
        f.step = Step::NoRecord;
        return f;
    }
    if (!read(record + kIndex, &f.index, sizeof(f.index))) {
        f.step = Step::NoIndex;
        return f;
    }
    int32_t sub = 0;
    read(record + kFormat, &f.format, sizeof(f.format));
    read(record + kWidth, &f.width, sizeof(f.width));
    read(record + kHeight, &f.height, sizeof(f.height));
    read(record + kDimension, &f.dimension, sizeof(f.dimension));
    if (f.index < 0) {
        // +0x50183F: the record's own entry, no table.
        uint64_t direct = 0;
        if (!read(record + kDirect, &direct, sizeof(direct)) || !Plausible(direct)) {
            f.step = Step::NoEntry;
            return f;
        }
        if (!read(direct + 8, &f.resource, sizeof(f.resource)) || !Plausible(f.resource)) {
            f.resource = 0;
            f.step = Step::NoResource;
            return f;
        }
        f.step = Step::Ok;
        return f;
    }
    if (!read(base + kSubFlag, &sub, sizeof(sub))) sub = 0;
    f.perFrame = sub != 0;
    if (f.perFrame && (!read(record + kSub, &f.k, sizeof(f.k)) || f.k < 0 || f.k >= kMostSub)) {
        f.step = Step::BadSub;
        return f;
    }
    uint64_t table = 0, row = 0, entry = 0;
    if (!read(base + kTable, &table, sizeof(table)) || !Plausible(table)) {
        f.step = Step::NoTable;
        return f;
    }
    if (!read(table + static_cast<uint64_t>(f.index) * 24, &row, sizeof(row)) || !Plausible(row)) {
        f.step = Step::NoRow;
        return f;
    }
    if (!read(row + static_cast<uint64_t>(f.k) * 8, &entry, sizeof(entry)) || !Plausible(entry)) {
        f.step = Step::NoEntry;
        return f;
    }
    if (!read(entry + 8, &f.resource, sizeof(f.resource)) || !Plausible(f.resource)) {
        f.resource = 0;
        f.step = Step::NoResource;
        return f;
    }
    if (f.perFrame) {
        uint64_t otherEntry = 0, other = 0;
        if (read(row + static_cast<uint64_t>(f.k ^ 1) * 8, &otherEntry, sizeof(otherEntry)) &&
            Plausible(otherEntry) && read(otherEntry + 8, &other, sizeof(other)) && Plausible(other)) {
            f.other = other;
        }
    }
    f.step = Step::Ok;
    return f;
}

// --- The 10 s line's numbers -----------------------------------------------------------------------

inline constexpr int kMostResources = 4;

struct EyeStats {
    uint32_t calls = 0;  // mask passes (one per drawn cascade)
    uint32_t steps[static_cast<int>(Step::Count)] = {};
    uint64_t resource[kMostResources] = {};
    uint32_t seen[kMostResources] = {};
    uint32_t more = 0;  // passes whose resource did not fit the list
    uint32_t k[2] = {0, 0};
    uint64_t other = 0;  // the last other copy's resource
    uint32_t format = 0, width = 0, height = 0, dimension = 0;
    bool perFrame = false;
};

inline void Note(EyeStats* s, const Found& f) {
    ++s->calls;
    ++s->steps[static_cast<int>(f.step)];
    if (f.step != Step::Ok) return;
    s->format = f.format, s->width = f.width, s->height = f.height, s->dimension = f.dimension;
    s->perFrame = f.perFrame;
    if (f.k == 0 || f.k == 1) ++s->k[f.k];
    if (f.other) s->other = f.other;
    for (int i = 0; i < kMostResources; ++i) {
        if (s->resource[i] == f.resource) {
            ++s->seen[i];
            return;
        }
        if (!s->resource[i]) {
            s->resource[i] = f.resource;
            s->seen[i] = 1;
            return;
        }
    }
    ++s->more;
}

// A pair tick's two renders: the left render's first resource of the tick, then the right's.
struct PairStats {
    uint32_t counter = 0;
    uint64_t left = 0;
    bool haveLeft = false, comparedRight = false;
    uint32_t same = 0, different = 0;
};

inline void NotePair(PairStats* p, int eye, uint32_t counter, uint64_t resource) {
    if (!resource) return;
    if (eye == 0) {
        if (!p->haveLeft || p->counter != counter) {
            p->counter = counter;
            p->left = resource;
            p->haveLeft = true;
            p->comparedRight = false;
        }
        return;
    }
    if (eye == 1 && p->haveLeft && p->counter == counter && !p->comparedRight) {
        p->comparedRight = true;
        ++(p->left == resource ? p->same : p->different);
    }
}

// "0x1234 x12, 0x5678 x3" for the log.
inline std::string ResourceList(const EyeStats& s) {
    std::string out;
    char item[48];
    for (int i = 0; i < kMostResources && s.resource[i]; ++i) {
        std::snprintf(item, sizeof(item), "%s0x%llX x%u", out.empty() ? "" : ", ",
                      static_cast<unsigned long long>(s.resource[i]), s.seen[i]);
        out += item;
    }
    if (s.more) {
        std::snprintf(item, sizeof(item), ", %u more", s.more);
        out += item;
    }
    return out.empty() ? "none" : out;
}

// "not made 2, no index 1" (the failed steps), or "none".
inline std::string FailList(const EyeStats& s) {
    std::string out;
    char item[48];
    for (int i = 1; i < static_cast<int>(Step::Count); ++i) {
        if (!s.steps[i]) continue;
        std::snprintf(item, sizeof(item), "%s%s %u", out.empty() ? "" : ", ", StepName(static_cast<Step>(i)), s.steps[i]);
        out += item;
    }
    return out.empty() ? "none" : out;
}

// mask_probe=1 in game_fg.txt (the last line that says it wins; '#' comments; any case).
inline bool ParseWord(const std::string& text) {
    bool on = false;
    size_t at = 0;
    while (at <= text.size()) {
        size_t end = text.find_first_of("\r\n", at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        for (char& c : line) c = (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
        const size_t first = line.find_first_not_of(" \t");
        if (first != std::string::npos && line.compare(first, 10, "mask_probe") == 0) {
            size_t v = first + 10;
            if (v < line.size() && line[v] != ' ' && line[v] != '\t' && line[v] != '=') v = std::string::npos;
            if (v != std::string::npos) {
                v = line.find_first_not_of(" \t=", v);
                std::string value = v == std::string::npos ? "" : line.substr(v);
                value.resize(value.find_last_not_of(" \t") + 1);
                if (value == "1" || value == "on" || value == "yes") on = true;
                else if (value == "0" || value == "off" || value == "no") on = false;
            }
        }
        if (end == text.size()) break;
    }
    return on;
}

}  // namespace tsv::maskprobe
