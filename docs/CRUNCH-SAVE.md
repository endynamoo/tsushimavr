# The mod's own save (0.2, "the Big Crunch")

0.2 keeps state that the game does not save: freed, contested and retaken villages, raid
timers, unlocks and loadouts (docs/BIG-CRUNCH-0.2.md, hole 3, "Saves"). This is the
groundwork: the file format, the guarantees, the API for the later 0.2 systems, and the hooks
that tie each file to the game's save slot.

**Switch:** it is on only with `crunch.txt` in the game folder. Without the file, the mod
logs `crunch save: off (no crunch.txt)` and does nothing else: no hooks, no thread, no
files. `crunch.txt` is a development switch (`DevSwitches()` in src/launcher/LauncherCore.h)
and the uninstall script removes it. The uninstaller leaves `tsushimavr_saves\`, because it
is the player's data.

| File | What |
|---|---|
| src/crunch/SaveFormat.h | The state, JSON reader and writer, checksum, migrations, the game's slot names |
| src/crunch/SaveFile.h, .cpp | Atomic writes, the rolling backup, reads with recovery |
| src/crunch/CrunchSave.h, .cpp | The API (`tsv::crunch::save`), thread safe |
| src/crunch/SlotTracker.h | Decides which slot was loaded, and when; the play clock |
| src/game/CrunchSaveGame.h, .cpp | `crunch.txt`, the hooks on the game's save files, the clock thread |
| tests/crunch_save_selftest.cpp | 76 checks: round trips, corruption, the atomic replace, migrations, slots, threads |

## The format

There is one file for each game save slot: `<game folder>\tsushimavr_saves\slot_<slot>.json`.
`<slot>` is the game's own name for the slot: `auto`, `manual_0003`, and so on. `current`
is the fallback (see "Slot detection" below). The file is UTF-8 JSON that describes itself:

```json
{
  "format": "tsushimavr-crunch-save",
  "schema": 1,
  "slot": "manual_0003",
  "written_by": "TsushimaVR",
  "play_clock_s": 5400.25,
  "zones": {
    "komatsu_forge": {"state": "freed", "changed_s": 4100.5, "raid_at_s": 9000}
  },
  "flags": {
    "loadout": "ronin",
    "unlock.fast_travel": "true"
  },
  "checksum": "fnv1a64:0123456789abcdef"
}
```

- **format** and **schema** identify the file. This build writes schema 1.
- **play_clock_s** is the mod's play clock, in seconds. It advances with the game's own clock
  (`+0x149EDF4`, 1440 ticks a second), so it stops when the game is paused and in loading
  screens. Jumps of more than 10 s are not counted. All times in the file use this clock, so
  raid timers survive a reload and do not run while the game is off.
- **zones**: each zone has a `state` (`occupied`, `freed`, `contested` or `retaken`),
  `changed_s` (the play clock at its last change of state) and `raid_at_s` (when its next raid
  is due; `-1` means none). Zone ids are free-form; 0.2b picks the names.
- **flags**: free-form strings. Unlocks use `"true"` or `"false"`; other values, such as a
  loadout's name, are stored as they are.
- **checksum**: FNV-1a 64 over every byte before the line `,\n  "checksum": ...`. It catches a
  torn or damaged file that still happens to parse. A file without a checksum line (written by
  hand) is still read. Members may come in any order. Booleans and numbers in `flags` are read
  as strings.

### Migrations

`kMigrations[n]` (SaveFormat.h, `DefaultMigrations()`) upgrades a parsed document from schema
`n` to `n + 1`, in place. On a read, the steps run in order from the file's schema up to
`kSchema`. The upgraded state is written in the new schema at the next save. To add schema 2,
add a step at index 1 and raise `kSchema`.

Schema 0 (`villages` as plain strings and `unlocks` as an array) is the worked example. It was
never shipped, and the tests use it. A file whose schema is newer than the build is
**TooNew**: it is not read, and that slot is **never overwritten**. The mod uses the defaults
for that session. A newer mod's save is not destroyed by an older one.

## Guarantees

**Writes are atomic** (SaveFile.cpp `WriteAtomic`):

1. The new text goes to `slot_X.json.tmp`. The file is opened with `FILE_FLAG_WRITE_THROUGH`
   and flushed with `FlushFileBuffers`.
2. `MoveFileExW(tmp, slot_X.json, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)`
   replaces the old file in one step on NTFS.

At every moment, `slot_X.json` holds either the old save or the new one, whole. A crash or
power loss loses at most the save in progress. A leftover `.tmp` is ignored, and the next write
replaces it.

**Rolling backup:** before each write, the current `slot_X.json` is copied to
`slot_X.json.bak` with the same atomic write, but **only if it reads back whole**. A corrupt
save never replaces a good backup.

**Reads recover** (`LoadSlot`): the mod tries `slot_X.json`, then `slot_X.json.bak`, then the
defaults (an empty state, where every zone is occupied). A missing or corrupt file, the
fallback and its reason all go to the mod's log, for example `crunch save: slot manual_0001:
the save is corrupt (...); read its backup`.

**Thread safety:** the state is behind one mutex, and file I/O is behind another, so only one
save or load runs at a time. Listeners are called outside the lock. The game's save thread
(in the hook), the clock thread and the game's threads (later 0.2 systems) can all call the API.

## The API (`tsv::crunch::save`, src/crunch/CrunchSave.h)

```cpp
Zone Get(zone);                         // unknown: occupied, changed 0, no raid
bool Has(zone);
void Set(zone, ZoneState);              // stamps changed_s with the play clock
void Set(zone, const Zone&);            // as it is
void SetRaidIn(zone, seconds);          // raid due at play clock + seconds; < 0 for none
std::vector<std::pair<std::string, Zone>> Zones();
bool Flag(name);  void SetFlag(name, bool);
std::string Value(name, fallback);  void SetValue(name, value);  void ClearFlag(name);
double PlayClock();  void AdvancePlayClock(seconds);
bool OnGameSaved(slot);                 // writes the state to slot_<slot>.json
LoadResult OnGameLoaded(slot);          // replaces the state with the file (or the defaults)
std::string CurrentSlot();  bool Dirty();
int OnSavedListener(fn);  int OnLoadedListener(fn);  void RemoveListener(id);
State Snapshot();
```

The state in memory always belongs to the game's current save. A slot id that is not file-safe
(`[a-z0-9_-]`, up to 48 characters) becomes `current`.

## Slot detection

**Result: found by static reverse engineering, not yet confirmed live.** The PC port's save
layer (Nixxes' `nx::NxSaveImpl`) reads and writes whole files by name. The name is the slot.

The save folder is `Documents\Ghost of Tsushima DIRECTOR'S CUT\<steam id>\`. The files found
there are `auto.sav`, `manual_0000.sav` to `manual_0030.sav`, `backup_00.sav` to
`backup_09.sav` (the game's own copies) and `user.sav` (settings). Only `auto` and `manual_N`
are game slots (`SlotFromGameFile`). The others are ignored.

| What | Address (build v1053.9.1110.1020) | Confidence |
|---|---|---|
| `nx::NxSaveImpl` vtable (RTTI `.?AVNxSaveImpl@nx@@`) | `+0x1118A78` | high [static] |
| NxSave **write** `(this, const char* name, data, size)`, vtable `+0x50` | `+0x473F90` | high [static]: it checks that `name[0]` is not 0 and the data and size are not null, appends `.part`, writes, then moves the file into place (`+0x473860`, keeps `.old`). It returns 0 on success, 1 for a bad argument, 2 when the save system is off, 3 when not allowed, 4 for a failed write |
| NxSave **read** `(this, name, buffer, size, out bytes)`, vtable `+0x58` | `+0x4731E0` | high [static]: `CreateFileW(GENERIC_READ)` on the save folder + name. It returns 0 on success |
| NxSave remove (vtable `+0x60`), exists / info (`+0x68`), find (`+0x70`), backups | `+0x4734A0`, `+0x4722A0`, `+0x4724D0`, `+0x471780` | high for the strings each one logs, medium for their roles [static]; not hooked |
| `manual_%04i` (format), `backup_%02i`, `user.sav` strings | `+0x112E150`, `+0x112E140`, `+0x114B828` | high [static]; the user of `manual_%04i` was not traced |
| the game's clock, which restarts on every area load | `+0x149EDF4` | high [live], RE-NOTES "The clock" |

Whether `name` carries `.sav` or a folder is not known. `SlotFromGameFile` takes either form.

**How it is used** (CrunchSaveGame.cpp): the mod puts inline hooks on the write and the read,
after checking the first 24 and 23 bytes at each address.

- **Save:** after the game's write returns 0 for a game slot, the mod writes
  `slot_<slot>.json` at once, on the game's save thread. One save of the game is one save of
  the mod.
- **Load:** a read of a game slot is only a **candidate**. The load is taken as done at the
  next restart of the game's clock (an area load) within 120 s, with the last slot read
  (`SlotTracker`). Then `OnGameLoaded(slot)` runs. If the clock restarts with no read before it
  (a death, fast travel, or a load from memory), the state is kept, and the mod logs it.
- Every game read and write is logged with its file name and result. The first session with
  `crunch.txt` will confirm the names and the order of events.

**Fallback:** if the bytes do not match (another build) or a hook fails, the mod keeps one save,
`slot_current.json`. It reads that save at start and writes it every minute while changed.
Nothing is written at exit: the DLL's detach runs under the loader lock.

### What is missing, and needs a live session

1. **Confirm the names** the game gives the write and read (log lines
   `crunch save: the game wrote ...` / `read ...`).
2. **Does the load menu read every slot?** If it reads headers or whole files to list them,
   only the last read before the area load counts, which should still be the loaded slot.
   Check that the log shows `the game loaded slot X` for the slot that was picked.
3. **Death and reload from a checkpoint:** if the game reloads from memory, the clock restarts
   without a read, and the mod's state stays as it is, which can be ahead of the game's.
   0.2b may want to revert to the last saved state on a death (`OnGameLoaded(CurrentSlot())`).
   That is a design choice, so it is left open here.
4. **New game:** the first area load after the start of a new game has no read, so the slot
   stays `current` until the first save. That save writes it under the game's slot name, and
   from then on the slot is right.
5. **Deleting a save in the game's menu** does not delete the mod's `slot_<slot>.json`. A
   later save to the same slot overwrites it, but a load of a slot number reused before any
   save would read old state. Hooking NxSave's remove (`+0x4734A0`, which logs `Trying to
   remove file`) would close this gap.
6. Neither hook has run in the game yet. Like every hook, they need a live check (`crunch.txt`,
   save, load, look at the log and the folder).
