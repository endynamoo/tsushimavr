#pragma once

// The mod's save files on disk (docs/CRUNCH-SAVE.md): written atomically, with a rolling
// backup, and read with recovery. Windows file calls only, no game code, so
// tests/crunch_save_selftest.cpp checks it on its own.
//
// For slot "manual_0003" in <dir>:
//   slot_manual_0003.json      the save
//   slot_manual_0003.json.bak  the one before it (only ever a save that read back whole)
//   *.tmp                      a write in progress; left over only by a crash, then ignored
//
// A write: the new text goes to slot_X.json.tmp, written through and flushed to the disk,
// then MoveFileEx replaces slot_X.json with it in one step (MOVEFILE_REPLACE_EXISTING |
// MOVEFILE_WRITE_THROUGH). Before that, if the old slot_X.json reads back whole, it is
// copied to .bak the same way. So at every moment slot_X.json is the old save or the new
// one, never a part of either; a crash or power loss loses at most the save in progress.
//
// A read: slot_X.json; if it is missing or corrupt, the .bak; if that is too, the defaults
// (an empty state: every zone occupied). Each step is logged.

#include <string>
#include <string_view>

#include "crunch/SaveFormat.h"

namespace tsv::crunch::save {

// Where the save's log lines go (the mod's log in the game; the tests catch them).
using LogSink = void (*)(const char* line);
void SetLogSink(LogSink sink);

// slot_<slot>.json in dir (dir ends with a slash or is empty).
std::wstring SlotPath(const std::wstring& dir, std::string_view slot);

// Writes bytes to path atomically (see above), without a backup.
bool WriteAtomic(const std::wstring& path, std::string_view bytes, std::string* error);

// For the tests: stop a write after the temp file is flushed, as a power loss there would.
void SimulateCrashBeforeReplaceForTests(bool on);

bool ReadWholeFile(const std::wstring& path, std::string* out);

enum class Source { Main, Backup, Defaults };
inline const char* SourceName(Source s) {
    return s == Source::Main ? "the save" : s == Source::Backup ? "its backup" : "the defaults";
}

struct LoadResult {
    Source source = Source::Defaults;
    ParseStatus status = ParseStatus::Ok;  // of the file used (Ok for the defaults)
    bool tooNew = false;  // the save is from a newer mod: it must not be overwritten
    std::string note;     // what happened, for the log
};

// Reads the slot into *out (its defaults, with out->slot set, if there is nothing to read).
LoadResult LoadSlot(const std::wstring& dir, std::string_view slot, State* out);

// Writes the slot, keeping the previous save as .bak. Refuses to overwrite a save from a
// newer mod. Creates dir if needed.
bool SaveSlot(const std::wstring& dir, std::string_view slot, const State& state,
              std::string* error);

}  // namespace tsv::crunch::save
