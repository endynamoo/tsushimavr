# The mod's own save folder (save.txt)

> **Status (2026-12-10):** ✅ confirmed in the headset (README: the separate "TsushimaVR Save").

The owner, 2026-12-09: "Since we're breaking saves right now, put our save in a different
location so we don't overwrite the default save: in the root game folder, something simple
like 'TsushimaVR Save' ... Wire it so Load Game pulls from that save. Make it a toggle: carry
your save over, or start a brand new blank save."

Code: `src/game/ModSave.h` (the rules, header only, `mod_save_selftest`),
`src/game/ModSaveGame.cpp` (the hook), the launcher's Home card (`Launcher.cpp`, "Your save";
`LauncherCore.h` `SaveChoices`). Build v1053.9.1110.1020; offsets are RVAs.

## How the game finds its save folder (research)

Static disassembly of `GhostOfTsushima.exe` (imports and their call sites, then the functions).

1. **The platform's paths, +0x427730.** Called once at boot (+0x42440A) with the product
   name from the exe's version info ("Ghost of Tsushima DIRECTOR'S CUT"). It calls
   `SHGetFolderPathW(NULL, CSIDL_PERSONAL (5), NULL, 0, obj + 0x60)` (+0x427AE1), then
   `wcscat_s` "\\", the name, "\\", and `CreateDirectoryW`. That is
   `Documents\Ghost of Tsushima DIRECTOR'S CUT\` (OneDrive's Documents when OneDrive moved
   it). The same function makes `Screenshots\` under it, and a LocalAppData folder
   (`CSIDL_LOCAL_APPDATA`, +0x427C28) for other data. `SHGetKnownFolderPath` is imported but
   never called. +0x420855 calls `SHGetFolderPathW(CSIDL_PERSONAL)` again for something else
   (+0xDB0 of another object). It is not the save system.
2. **NxSave's root, +0x472A90** (the "NxSave" log tag). The save system's start (+0x472E50,
   "Failed to initialize save system.") calls it once. It builds a `wchar_t[MAX_PATH]` at
   `[rsp + 0x70]` in one of three ways:
   - Steam (`SteamUser()->GetSteamID()` through the vtable): +0x471A30 appends the platform
     folder (the singleton +0x4091C0, vfunc +0xB8, which is item 1's folder), then
     `"%llu\"` with the 64-bit Steam id (+0x472B09);
   - Epic: `"%ls\"` with the Epic account (or "Epic");
   - neither: a relative `"Saves\"`.

   All three meet at **+0x472C47**, which calls `SHCreateDirectory` (shell32 ordinal 165,
   recursive). +0x472D51 then copies the buffer into NxSave's root `std::wstring` at
   NxSave + 0x10. If making the folder fails, the game logs "Failed to create root
   directory for savegames".
3. **Every save file API builds on NxSave + 0x10.**
   - The slot list / find: +0x4724D0, `FindFirstFileW`, "Trying to find save data but save
     system is not active".
   - Atomic save, +0x473860: write the new file, move the old one to `.old`
     (`MoveFileExW`), move the new one into place, `DeleteFileW` the `.old`.
   - Read: +0x473B10 and +0x4731E0, `CreateFileW` ("Unexpected file size").
   - Write: +0x473F90 ("Data to write too large").
   - Remove: +0x4734A0 ("Trying to remove file but save system is not active").
   - Backups: NxFileBackup +0x49D840 rotates `backup_NN` with `MoveFileExW`/`DeleteFileW`
     on paths built from the same root.
   - The slot's file name comes from +0x531060: auto, backup_00..09, manual_NNNN, then
     debug_N, each + ".sav". user.sav (the options) is in the same folder.
   - +0x49C200 (`FindFirstFileW` under "Sony Interactive Entertainment Inc\PSPC_") is the
     PlayStation PC SDK's own data, not saves.
4. **Load Game's list and Continue** read the slot list through NxSave (item 3), so they
   follow the root. The title's rows are in docs/MAIN-MENU.md. The mod's own Continue
   (`MainMenuGame.cpp NewestSave`, used by auto-continue and the seamless boot) listed
   Documents itself. It now lists `modsave::SavesBase()`, the folder in use this launch.

So the one place to move every save, load, list, backup and delete is the buffer at
+0x472C47. The hook rewrites it there, before the game makes the folder and keeps the
string. The file APIs need no hooks.

## Steam Cloud

`Steam\userdata\<account>\2215430\remotecache.vdf` lists every synced file as
`Ghost of Tsushima DIRECTOR'S CUT/<steam id>/*.sav` with `"root" "2"`. That is Steam
Auto-Cloud on the Documents folder (WinMyDocuments). The game has no
ISteamRemoteStorage calls of its own for saves.

- **The mod's save folder is local only.** Steam Cloud never sees `<game>\TsushimaVR Save\`.
  It is not backed up and does not follow the player to another PC. Uninstalling the game
  with Steam can delete it with the game folder (Steam deletes what it installed; a player's
  folder there can go too). Players who care should copy it.
- The original saves stay in the cloud as they were: the mod never writes them, so the cloud
  never gets a broken mod save.
- `steam_autocloud.vdf` is Steam's file in the original folder. It is not copied.

## The toggle: save.txt

| save.txt                    | Where the game saves                         | The first time the mod folder has no saves |
|-----------------------------|----------------------------------------------|--------------------------------------------|
| `carry` (no file, the default) | `<game>\TsushimaVR Save\<steam id>\`      | the original `.sav` files copied in (originals only read) |
| `fresh`                     | the same                                     | only `user.sav` (the options) copied: the title offers New Game |
| `original` (or `off`)       | `Documents\Ghost of Tsushima DIRECTOR'S CUT\<steam id>\` (no hook) | none |

- **When is it "empty"?** It counts as empty while it has no `.sav` other than `user.sav`.
  Once the game saved there, nothing is ever copied again: the mod's saves are the
  player's. To carry again, empty the mod folder.
- **A file that is there is never written over.** The copy skips files the mod folder
  already has, in any case. The original folder is only listed and read.
- **When a choice takes effect.** The root is built once a launch, at the save system's
  start, so a new choice applies at the game's next start.
- **Flat, safe mode and Play flat.** It applies there too: it is installed first in
  `probe::Start`, before the flat and build gates, and checks its own bytes. The player's
  save is the same however the game is started.
- **Fresh and the intro.** The owner wants "fresh" to skip the intro and spawn in the open
  world. That is a separate, queued task. `modsave::StartedFresh()` is its hook, and the log
  says "fresh start". Since built (2026-12-09): the story stamp's spirit start
  ([STORY-STAMP.md](STORY-STAMP.md), `story.txt` `stamp`) runs on a New game in the mod's folder
  under any `save.txt` choice but `original`, and backs the player's folder up first to
  `TsushimaVR Save\backup-<time>\<steam id>\` (kept by the uninstaller).
- **The launcher.** Home's "Your save" card offers "Carry my save over", "Start fresh" and
  "Use my original save". It writes save.txt as soon as it changes; it is the player's own
  setting, not touched by Save, Default or presets. "Open save folder" opens the folder for
  the choice. The VR-start saves warning names the folder in use.
- **The menu's API** (`game/ModSaveGame.h`, for the VR main menu's New / Load / start fresh):
  `ActiveWhere()`, `SavesBase()`, `PlayerFolder()`, `FirstRunDone()`, `StartedFresh()`,
  `CurrentChoice()`, `ChooseSave(Choice)` (writes save.txt for the next start).
- **Shipped and uninstalled.** `core/ShippedDefaults.h` ships `carry`. `tools/uninstall.ps1`
  removes save.txt but never `TsushimaVR Save`: it names the folder in its output and leaves
  it for the player to delete.

## The log

All lines start with `modsave:`.

- at install: the setting and the folders, and whether the hook is in (or "NOT available"
  with the bytes that differ);
- once per root the game builds: the move (original root, new root, player), the first run
  (existing / carry / fresh / nothing to carry), and for a copy the counts copied, kept and
  failed;
- the refusals, which leave the game's own folder: a root that is not a player's folder
  under Documents (no Steam), a path longer than MAX_PATH, or a folder that could not be made
  (the game folder not writable).

## Testing it safely

1. Back up `Documents\Ghost of Tsushima DIRECTOR'S CUT\<steam id>\` anyway. The mod only
   reads it, but a backup is cheap.
2. Start the game from the launcher with "Carry my save over". In tsushimavr.log, look for
   `modsave: the game's save root ... moved to ...\TsushimaVR Save\<id>\` and the copy counts.
   Load Game should list the same saves. Save once, then check that the new file is in
   `TsushimaVR Save` and that the original folder's dates did not change.
3. "Start fresh" on a second PC profile, or after renaming `TsushimaVR Save` away: the title
   offers New Game only.
4. "Use my original save": the log says "the game's own save folder", and Load Game lists
   Documents again.

## Risks

- **The hook comes too late.** The hook goes in from the mod's start thread. If the game's
  save system started first, the root stays the game's. The log then has "hook in; waiting"
  and no "moved" line. This was not measured yet. The game's log shows Steam ready 0.1 s
  after start, and the save system follows later.
- **Local only.** There is no Steam Cloud for the mod's saves (above).
- **Program Files.** The game folder must be writable. Steam's `steamapps` normally is, and
  the launcher checks it. If it is not, the hook refuses and the game's own folder is used
  (logged).
- **A new game build** changes the bytes. The hook then stays out, the saves stay in the
  game's own folder, and the log says so.
