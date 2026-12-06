#pragma once

// The game side of the mod's own save (crunch/CrunchSave.h, docs/CRUNCH-SAVE.md): the switch
// file, the hooks on the game's save files and the clock that tells a load.
//
// crunch.txt in the game folder turns it on; without it, Start logs one line and nothing
// else runs: no hook, no thread, no file.

#include <cstdint>
#include <string>

namespace tsv::crunchgame {

inline constexpr const wchar_t* kSwitchFile = L"crunch.txt";

// Nixxes' save layer (class nx::NxSaveImpl, vtable +0x1118A78) [static]. Both take
// (this, const char* fileName, ...) and return 0 when done (1 a bad argument, 2 the save
// system is off; the write: 3 not allowed now, 4 a failed write or move). The write puts
// the bytes in <name>.part and moves it into place (keeping <name>.old until then).
inline constexpr uint32_t kSaveWrite = 0x473F90;  // (this, name, data, size), vtable +0x50
inline constexpr uint32_t kSaveRead = 0x4731E0;   // (this, name, buffer, size, out read), +0x58
inline constexpr uint8_t kSaveWriteBytes[] = {0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41,
                                              0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8D, 0x6C,
                                              0x24, 0xE1, 0x48, 0x81, 0xEC, 0xC8, 0x00, 0x00};
inline constexpr uint8_t kSaveReadBytes[] = {0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41,
                                             0x56, 0x41, 0x57, 0x48, 0x8D, 0x6C, 0x24, 0xE1,
                                             0x48, 0x81, 0xEC, 0xB0, 0x00, 0x00, 0x00};
// The game's clock, 1440 a second; it restarts when an area loads (RE-NOTES "The clock").
inline constexpr uint32_t kClock = 0x149EDF4;

void Start(const std::wstring& gameDir);
void Stop();  // from the DLL's detach: stops the thread, writes nothing

}  // namespace tsv::crunchgame
