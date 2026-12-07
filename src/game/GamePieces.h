#pragma once

// A piece of the game's code the mod relies on, found at its place on the pinned build or, if the
// code moved, by its pattern (it must match once in .text); a rip-relative address in it then
// gives a global. No game code here, so it is tested on its own (title_scene_selftest,
// systemic_dump_selftest, jin_buffs_selftest); the game side is GamePiecesGame.cpp.

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "core/SigScan.h"

namespace tsv::pieces {

struct Piece {
    const char* name;      // for the log
    uint32_t rva;          // where it is on build v1053.9.1110.1020
    const char* pattern;   // "48 8B ?? 05": checked there, else searched for
    int32_t dataAt = -1;   // an instruction with a rip-relative address, from the pattern's start
    uint8_t dispAt = 0;    // that instruction's int32 displacement, from the instruction
    uint8_t insnSize = 0;  // that instruction's length
    uint32_t dataRva = 0;  // the global it reaches on the pinned build (for the log)
};

struct Found {
    uint32_t at = 0;    // 0: not found
    uint32_t data = 0;  // the global, when the piece has one (0: not read)
    bool moved = false;  // found by its pattern, not at its place
    bool ok(const Piece& p) const { return at && (p.dataAt < 0 || data); }
};

// Does `bytes` (pattern-long, or nullptr) match the pattern?
inline bool Matches(const uint8_t* bytes, const char* pattern) {
    sigs::Pattern p;
    if (!bytes || !sigs::Parse(pattern, p)) return false;
    for (size_t i = 0; i < p.bytes.size(); ++i) {
        if (p.keep[i] && bytes[i] != p.bytes[i]) return false;
    }
    return true;
}

inline size_t PatternSize(const char* pattern) {
    sigs::Pattern p;
    return sigs::Parse(pattern, p) ? p.bytes.size() : 0;
}

// `fetch(rva, size)` gives the image's bytes there or nullptr; `find(pattern)` the only match's
// rva in .text, or 0.
template <typename Fetch, typename Find>
Found Locate(const Piece& piece, Fetch&& fetch, Find&& find) {
    Found f;
    const size_t n = PatternSize(piece.pattern);
    if (!n) return f;
    if (Matches(fetch(piece.rva, n), piece.pattern)) {
        f.at = piece.rva;
    } else {
        f.at = find(piece.pattern);
        f.moved = f.at != 0;
    }
    if (!f.at || piece.dataAt < 0) return f;
    const uint32_t insn = f.at + static_cast<uint32_t>(piece.dataAt);
    const uint8_t* d = fetch(insn + piece.dispAt, 4);
    if (!d) return f;
    int32_t disp = 0;
    std::memcpy(&disp, d, sizeof(disp));
    const int64_t data = static_cast<int64_t>(insn) + piece.insnSize + disp;
    if (data > 0 && data < 0x7FFFFFFF) f.data = static_cast<uint32_t>(data);
    return f;
}

}  // namespace tsv::pieces
