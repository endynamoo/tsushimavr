#pragma once

#include <cstdint>
#include <string>

// Exact-build gate. Ghost of Tsushima has no public symbols and every hook in
// this mod is bound to one executable; a game patch silently turns offsets into
// writes into the wrong object. Check the identity once at startup and refuse
// the game-memory features when the running exe is not the pinned build.
//
// See docs/BUILDS.md for the pinned hashes and the revalidation procedure.

namespace tsv::build {

struct Identity {
    std::wstring path;
    std::string sha256;      // lowercase hex, 64 chars, empty on failure
    uint64_t size = 0;
    uint32_t peTimestamp = 0;
};

// Identifies the running executable (SHA-256 via CNG, PE timestamp from the
// headers). Never throws; fields are zero/empty on failure.
Identity Current();

// The build this source tree was validated against.
const char* PinnedLabel();
const char* PinnedSha256();
uint64_t PinnedSize();

// True when the identity has a hash and it equals the pinned hash.
bool IsPinned(const Identity& identity);

// One-shot check used by Probe::Start: computes, logs a single
// "build: ..." summary and remembers the result.
bool Check();
bool Supported();
const Identity& Loaded();

}  // namespace tsv::build
