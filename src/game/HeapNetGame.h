#pragma once

#include <cstdint>

// The small-block heap's net, the game's side (HeapNet.h says what and why). Install puts a
// vectored exception handler in front of the crash reporter's; it acts only on an access
// violation at one of HeapNet.h's three pops, with the game's code there as expected.
namespace tsv::heapnet {

// Once, at the mod's start, after crash::Install (so it runs before the reporter). `base`: the
// game's image.
void Install(uintptr_t base);
// How many times a bin's list was dropped since the start.
uint64_t Drops();

}  // namespace tsv::heapnet
