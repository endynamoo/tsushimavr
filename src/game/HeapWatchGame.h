#pragma once

#include <cstdint>

// The small-block heap's tripwire, the game's side (HeapWatch.h says what and why). Behind the
// heap net's switch: heap_net.txt with `watch 0` turns it off (on when the file or word is
// missing). Logged as "heap watch: ...".
namespace tsv::heapwatch {

// Once, at the mod's start. `base`: the game's image.
void Install(uintptr_t base);
// A mod event that touches the game's memory ran (any thread): recorded, and the heap's lists are
// checked now if this is the heap's own thread. `what`: a static string.
void Event(const char* what);
// The game's thread, as often as it likes: a check every 500 ms, the summary every 10 s.
void Sweep();

}  // namespace tsv::heapwatch
