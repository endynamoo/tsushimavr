# Equipment persistence: what Jin had, per save (equipment.txt)

> **Status (2026-12-10):** 🟡 built and on (`equipment.txt`), not confirmed in the headset (README).

The owner, 2026-12-09 (headset): "I hit Continue and spawned with the sword and the tanto. When
we have our equipment system the save must read and note what equipment we have at the time,
with counts and everything, so we don't load with a sword when we didn't have one. If we have a
different-ID sword (an enemy katana we picked up), saved in our data structure, it must stay
updated, not make stuff up, not glitch, not get lost when you quit and come back. It should
remember your entire equipment system and what you had where. If you threw your tanto somewhere
in the world, track that position, and whenever Jin comes by, render it where it was. Not
tanto-specific: weapon-specific, because we'll add hand-to-hand weapons, spears, wrist-mounted
ballista, wrist-mounted swords (Berserk-style), a big chunky sword."

Code: `src/game/Equipment.h` (pure: the kinds, the record, its text, the slot index, the apply
plan; `equipment_selftest`), `src/game/EquipmentGame.cpp` (the save and load hooks, the files,
the apply), the feed and the tanto's restore in `CameraProbe.cpp`. Build v1053.9.1110.1020,
offsets are RVAs, static reads of the pinned copy (`build/gamebuilds/steam-26564530`).

## 1. Research: how the game saves and loads a slot [static]

MOD-SAVE.md found the root (+0x472C47). The mod-save hook sees only that: the folder, once a
launch, never which slot. The slots go through NxSave's object, whose vtable is at **+0x1118A80**:

| Slot | Function | What |
|---|---|---|
| 9 (+0x48) | **+0x473F90** `Write(this, const char* name, const void* data, uint64 size)` | "Trying to write save data but save system is not active"; builds root + name, writes a temp file, then the atomic move (+0x473860 from +0x474282: the old file to `.old`, the new into place, the `.old` deleted). Returns 0 on success (1, 2: errors) |
| 10 (+0x50) | **+0x4731E0** `Read(this, const char* name, void* buffer, uint64 size, uint64* read)` | "Trying to read save data but save system is not active"; `CreateFileW`, then +0x473B10: the WHOLE file or an error ("Unexpected file size" when it is bigger than the buffer); `*read` = bytes read. Returns 0 on success (1, 2, 4, 5: errors) |
| 11 | +0x4734A0 | remove |
| 13 | +0x4724D0 | find (`FindFirstFileW` on one name) |

The names come from +0x531060: `auto`, `backup_%02i`, `manual_%04i`, `debug_%i`, then `.sav`
(the owner's folder: `auto.sav`, `backup_00.sav`, ...; `user.sav` is the options). The backups
are the autosave rotated by NxFileBackup (+0x49D840, `MoveFileExW`): **a file can change its name
without a write**, so a record keyed by the slot's name would follow the wrong save.

**The key is the save's bytes, not its name.** The write gets the file's exact bytes, the read
returns the exact bytes of the whole file: FNV-1a 64 of those bytes is the same at the save and
at the load, whatever the file is called by then (rotated, copied by hand, carried from
Documents). A save the mod never wrote has no record, by construction: nothing is guessed.

**Corrected 2026-12-22.** The read does NOT hand back only the file: the game reads into one
555008-byte buffer and reports all of it, zeros after the file's end. The read's key was made of the
whole buffer, so no record was ever found (0 of 113 reads, bouts to 409; 78 of the 78 that could be
checked differ from the write's key by exactly those zeros). The save's second 32-bit word is the
file's length (63 of 63 of the owner's saves): `Equipment.h SaveBytes` cuts the read there.

**So nothing below that needs a record had run before this date.** Restoring the gear inventory is
now live. The katana and the tanto are NOT taken off him by a record (`KeepOwnOnHim`): the game
saves as the onryo dies, so a sword dropped in that fight would be gone from the belt and, not being
shown where it lies (3.5), nowhere to be seen. Sections 3.4 and 3.5 wait for that.

Not known: whether the load list reads a save it only shows. The gear inventory follows a save as it
is read (GearGame.cpp LoadForRecord), without waiting for the load. All 114 logged reads were auto.sav.

## 2. What is stored

`<the player's save folder>\TsushimaVR Equipment\` (with `save.txt` carry or fresh:
`<game>\TsushimaVR Save\<steam id>\TsushimaVR Equipment\`; with `original` the same folder under
the game's `TsushimaVR Save\<steam id>\`, never Documents, which Steam Cloud syncs):

- `<key>.equip`: one record per save the game wrote, key = the 16 hex digits of the hash.
- `slots.index`: the index, one line per slot name: its last key and time (for the logs: "auto.sav
  was saved by the mod at ... with key X; this read is Y").
- `live.equip`: the state now, every 30 s and at each save (a diagnostic and the crash trail;
  never applied: a load applies the record of the save it loads).

A record is text, a line per thing, written whole to `<file>.tmp` and renamed over the old one
(`std::filesystem::rename`, MoveFileExW with replace): a crash leaves the old record or the new,
never half. Its last line is `end <checksum>` (FNV-1a 32 of everything before): a cut or changed
file is refused whole ("broken"), and the game's own gear stands (logged loudly).

    tsushimavr-equipment 1
    key 8f3a...            the save's hash
    slot auto.sav          the name it was saved under
    source save            save / timer
    time 2026-12-09 14:02:11
    mode normal            or no_katana (the dev switch was on: the record keeps the truth)
    jin 1234.5 -880 42     where Jin was (cm, the world's)
    next 5                 the next instance id
    item id=1 kind=katana source=own place=mounted mount=hip
    item id=3 kind=tanto source=own place=world m=<16 floats> stuck=1 depth=4.5 surface=3
    item id=5 kind=enemy_sword source=enemy tag=8 place=hand side=right grip=reverse
    count kunai 5
    end 1a2b3c4d

An instance: a stable `id` (the own katana 1, its scabbard 2, the tanto 3, its sheath 4; others
from `next`), its `kind` (the table below), `source` (own, enemy with the game's weapon `tag`,
gear), and where it is: `mounted` (with `mount`: hip, back, wrist_left, wrist_right), `hand`
(`side`, `grip`), `world` (its frame `m`, the world's rows as the mod keeps them, `stuck`,
`depth`, `surface`), `flying` (thrown, its frame when saved: restored falling), `pending` (in
the record but not in the game now: carried forward, never dropped). Unknown keys on a line and
unknown lines are kept and written back as they were (a newer build's record survives an older
one). Counts: Jin's kunai, sticky and smoke bombs as the game had them (the game's save keeps
them: the mod only compares them after a load and logs a difference).

### The kinds are data (`Equipment.h kKinds`)

| id | class | mounts | restored by |
|---|---|---|---|
| katana | blade | hip, hand | the kit (owned or not); in the world: see 3 |
| katana_scabbard | holder | hip, hand | the game gives it back on a load (logged) |
| tanto | blade | hip, hand | the kit; in the world: put back lying where it was |
| tanto_sheath | holder | hip, hand | the game gives it back on a load (logged) |
| enemy_sword | blade | hand | not yet (the enemy's object is gone): carried as `pending` |
| enemy_spear | polearm | hand, back | not yet: carried |
| spear | polearm | back, hand | not yet (no such weapon yet) |
| fist_weapon | fist | hand | not yet |
| wrist_ballista, wrist_blade | wrist | wrist_left, wrist_right | not yet |
| great_sword | heavy | back, hand | not yet |

A new weapon is a row (its id, name, class, mounts, how it is restored) and a feed line in
`CameraProbe.cpp FeedEquipment`; the record, the index, the carry and the logs need nothing new.
A kind a record names that this build does not know is kept and carried, never dropped.

## 3. What a load does

1. The read hook hashes the slot's bytes and looks for `<key>.equip` (on the loader's thread).
   It logs `equipment: the game read auto.sav (337585 bytes, key ...): record found` / `NO record`
   / `BROKEN record (why)`.
2. The plan (pure, `PlanApply`): no record or a broken one: **the game's own gear** (the katana
   and the tanto on him, nothing pending), logged. A record: the katana and the tanto owned if
   they were on him (hip or hand); one in the world is **not on him** until it is back; enemy
   weapons and unknown kinds are carried as pending.
3. Applied on the pose's thread once all hold: 3 s after the read, a load seen after it (the
   load's give-back signal, or a new Jin object), and Jin within 300 m of where the record has
   him. A read with no load after it (the load list opened and closed in play) waits and is
   dropped after 10 min, logged (`... plan waits: ...`); what Jin has stays as it was. The kit goes through JinArms (`arms::Kit`), the same machinery as
   `no_katana.txt`: what he does not have is not on the belt, cannot be drawn, is not pulled,
   LB never draws a katana he does not have. `no_katana.txt` still applies on top (both must
   say owned).
4. **The tanto in the world**: when Jin is within 100 m (`radius`, streaming-safe) of where it
   lay, it is put back there as the tanto's own dropped state (`Tanto.h Draw::PlaceDropped`,
   `NativeDrop.h Fallen::Rest`, resting, stuck as it was; a thrown one falls from where it was).
   Everything that works on a dropped tanto works on it: the force pull, the finder's marker and
   highlight, the pick-up. Until then the tanto is not on his belt.
5. **The katana in the world (interim)**: showing the game's katana lying needs the game to
   draw it under the draw machine's Dropped state, which is not built (the machine is verified
   and not touched blind). Until it is: the katana is not on him, and when Jin walks within
   2.5 m (`pickup`) of where it lay it is back on his belt (`equipment: the katana, where it lay
   ...: back on his belt`). Logged once a load at 100 m: "the katana lies 63 m away".
6. **New game, or a save with no record yet** (carried from before this build): nothing is
   applied: the game's own gear (the beta's rule: Jin has his katana, tanto and armour). Play
   beginning with no slot read is logged as "a new game, or a load the mod did not see".

## 4. What a save does

The write hook calls the game's write; on success it hashes the bytes the game wrote and writes
`<key>.equip` from the last snapshot of the hands, the belt and the world (fed every image), plus
whatever is still pending (an unrestored tanto or katana in the world keeps its place; a carried
enemy sword stays carried). `slots.index` gets the slot's line. Old records are pruned to the 200
newest plus every key the index names. Logged: `equipment: saved auto.sav (key ..., 337585
bytes): the katana at the hip, the tanto in the world (stuck), 1 carried; kunai 5`.

## 5. The switch: equipment.txt

On with no file (shipped `on`). `off`: nothing recorded or applied (the hooks pass through).
`probe`: records are written and read and every decision is logged, but nothing is applied.
`radius <m>` (100), `pickup <m>` (2.5), `timer <s>` (30, 0 off). Registered in LauncherCore.h
(dev switches), ShippedDefaults.h and the uninstaller (which leaves the records: they are save
data, under `TsushimaVR Save`).

## 6. Logs (all `equipment:`)

Install (hooks in, or NOT with the bytes that differ), each save, each read, the plan, the apply
(the kit, each pending thing and its distance), each restore, each interim pick-up, the timer's
write failures, the count comparison after a load, every refusal.

## 7. Risks and what is not done

- **The read that loads.** The title may read slots for its list; the last read before play
  wins. If Continue loads from a buffer read earlier, the wrong record could apply: the log names
  every read (`probe` to check without applying).
- The game's own restarts after a death read `auto.sav` again: the record of that save applies,
  as the game's own state does.
- Not done: showing the katana lying (5); enemy weapons restored (no spawner of a game weapon
  object yet: they are carried, never lost); Legends gear loot (`tsushimavr_gear.json` is one
  file for all saves, GearGame.h) and the armour (the game's save keeps it) are not in the
  record yet; the world's island (Tsushima or Iki) is not stored, only the place.

## 8. To test in the headset

1. Drop the tanto in the open (let it lie, or stick it in the ground). Save (manual or wait for
   the autosave). Log: `equipment: saved ... the tanto in the world`.
2. Quit to the title, Continue. Log: `the game read auto.sav ... record found`, then 3 s in:
   `applied: ... the tanto lies 4 m away`, then `the tanto put back where it lay`. It lies where it
   was; force pull it.
3. Throw the katana away from you, save, reload: no katana at the hip, no draw; walk to where it
   lay: it is back on the belt.
4. Load an old save (from before this build): `NO record ... the game's own gear`: both on him.
5. `probe` in equipment.txt: the same logs, nothing changes.

## Who asked for each save (2026-12-15)

The owner's log of 2026-12-15 showed `auto.sav` written every 2 to 5 s for 80 s (13:35:12 to
13:36:29, 27 saves) while the world map was open; no mod line (fortress_react, territory, overrun,
quests) ran in that window, and the game's own autosaves before it came 20 to 60 s apart, each
with the SaveNotification screen. The trigger is not in the log, so it is logged now.

The game's autosave request is `+0x525AB0(flow, reason bits, flag)` [static]: AutoSaveGameState's
native (`+0xD08F40` -> `+0x987250` -> `+0x525AA0`, flag 1), about 50 callers in the flow's own code
(`+0x518xxx` to `+0x530xxx`) and four others (`+0x6C5AD3`, `+0x6CA4F1`, `+0x7EFB65`, `+0xB5EA1B`).
It ORs the reason into the queued request of kind 0 (`+0x523630`) when the flow allows saves
(`+0x91318`). `EquipmentGame.cpp` hooks it read only (its bytes checked) and notes each caller's
return address; every slot write then logs:

`equipment: the game wrote auto.sav: 2310 ms after the last; asked by +0x52C5DE (reason 0x02) x3,
120 ms before, ...` or `NO autosave request seen since the last save (another path)`.

The next burst names its callers; a caller in the mod's own call chain (a task-graph write) or the
game's menu code then says which to fix.
