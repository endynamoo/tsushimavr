#pragma once

// Finding the signatures of src/core/Signatures.h in a block of code. No game or Windows
// code here, so it can be tested on its own (signatures_selftest), and later used by the
// mod on a game build it does not know.

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

#include "core/Signatures.h"

namespace tsv::sigs {

struct Pattern {
    std::vector<uint8_t> bytes;
    std::vector<uint8_t> keep;  // 1 = must match, 0 = any byte (??)
};

// "48 8B ?? 05": hex bytes and ??, separated by spaces. False for anything else, or for a
// pattern with no fixed byte.
inline bool Parse(const char* text, Pattern& out) {
    out = {};
    auto hex = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    bool fixed = false;
    for (const char* c = text; *c;) {
        if (*c == ' ') {
            ++c;
            continue;
        }
        if (!c[1] || (c[2] && c[2] != ' ')) {
            return false;
        }
        if (c[0] == '?' && c[1] == '?') {
            out.bytes.push_back(0);
            out.keep.push_back(0);
        } else {
            const int hi = hex(c[0]);
            const int lo = hex(c[1]);
            if (hi < 0 || lo < 0) {
                return false;
            }
            out.bytes.push_back(static_cast<uint8_t>(hi << 4 | lo));
            out.keep.push_back(1);
            fixed = true;
        }
        c += 2;
    }
    return fixed;
}

// Where the pattern matches in data, up to `max` places. Returns how many there are, up to
// max + 1, so a caller can tell "once" from "more than once" cheaply.
inline size_t FindAll(const uint8_t* data, size_t size, const Pattern& p, size_t* where,
                      size_t max) {
    const size_t n = p.bytes.size();
    if (n == 0 || size < n) {
        return 0;
    }
    size_t first = 0;  // the first fixed byte, found with memchr
    while (first < n && !p.keep[first]) {
        ++first;
    }
    if (first == n) {
        return 0;
    }
    size_t count = 0;
    const uint8_t* end = data + (size - n) + first + 1;
    for (const uint8_t* c = data + first; c < end;) {
        c = static_cast<const uint8_t*>(std::memchr(c, p.bytes[first], end - c));
        if (!c) {
            break;
        }
        const uint8_t* start = c - first;
        size_t j = first + 1;
        while (j < n && (!p.keep[j] || start[j] == p.bytes[j])) {
            ++j;
        }
        if (j == n) {
            if (count < max && where) {
                where[count] = static_cast<size_t>(start - data);
            }
            if (++count > max) {
                return count;
            }
        }
        ++c;
    }
    return count;
}

// The offset a signature points to, given where it matched. data is the code block, which
// starts at offset `base` in the game's image (the .text section's offset). False when the
// instruction would be outside the block.
inline bool Resolve(const uint8_t* data, size_t size, uint32_t base, size_t match,
                    const Signature& s, uint32_t& rva) {
    const int64_t at = static_cast<int64_t>(match) + s.at;
    if (at < 0 || static_cast<uint64_t>(at) >= size) {
        return false;
    }
    if (s.resolve == Resolve::Direct) {
        rva = static_cast<uint32_t>(base + at);
        return true;
    }
    if (static_cast<uint64_t>(at) + s.insnSize > size || s.dispOffset + 4u > s.insnSize) {
        return false;
    }
    int32_t disp = 0;
    std::memcpy(&disp, data + at + s.dispOffset, 4);
    rva = static_cast<uint32_t>(static_cast<int64_t>(base) + at + s.insnSize + disp);
    return true;
}

}  // namespace tsv::sigs
