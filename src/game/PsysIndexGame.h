#pragma once

#include <cstdint>

#include "game/PsysIndex.h"

// The global particle-system index, the game's side (PsysIndex.h says why): a one-time scan of
// the game's memory on a background thread, read only (VirtualQuery, every read guarded), for
// the psys resources by name, wherever their table is. Nothing here calls the game.
namespace tsv::psysindex {

enum class State : uint8_t { Idle, Scanning, Done };

// A name to look for as a table row (the catalogue's names are wanted from the start). A name
// first wanted after a scan asks for another one (at most a few scans a session).
void Want(uint64_t hash);

// Starts the scan (once; again only for names wanted since). `who` is logged.
void Request(const char* who);

State Now();

// The psys named `hash` from the last scan, checked again now (its vtable and kind, a row's
// holder still pointing at it), or 0. `*how` says how it was found. A stale one asks a rescan.
uintptr_t Lookup(uint64_t hash, Entry* how = nullptr);

// "the global scan: a table row at X (holder Y; its own name agrees)" for the log.
void Describe(const Entry& e, char* out, size_t size);

}  // namespace tsv::psysindex
