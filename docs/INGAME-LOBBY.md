# The lobby in the game: Legends' lobby as the main menu (research, 2026-12-09)

Branch `research/ingame-lobby`, from `test/rolling-25` (27bc4a5). Research, plus one read-only
probe line (section 6). Nothing else changed.

**The owner (2026-12-09), after the VR main menu:** "The lobby main menu is really rough. I'd
prefer not to ship it like that; it should have the 3D geometry in it, and the Jin character in
there. When you finish auto calibration, the lobby should exist IN the game, not outside the game
with a hand-over of control and views. Pull the in-between-story-missions Legends scene and use
that as the base main menu lobby when you first boot in. But I like the screen (New game /
Continue / Settings panel) a lot: keep it."

Tags: **[static]** read in the installed exe (v1053.9.1110.1020) or its archives (read only),
**[live]** seen in the game's own logs in the game folder, **[guess]** inferred. Clean room: the
player's own install and the repo; no code, assets or decompiles from elsewhere. The archive
listing was made with a throwaway script in a scratch folder (only file names were read).

## Short answer

- **There is no separate Legends lobby level.** The game has four worlds only: `ghost_title`
  (one cell), `tsu` (the story island, 1666 cells), `iki` (266) and `raid_a` (Iyo's raid, 324)
  [static: every `gapack_misc_*.psarc` listed]. No `core_legends` package exists: Legends uses
  `core_common` like the story.
- **Legends' lobby is the island `tsu` plus one small mission**, `m_lm_menu` (with its task
  `t_menu`), loaded by the warp `+0x864B30` with flags `0x6622011` [static, earlier research
  confirmed]. `m_lm_menu.sprig.xpps` (588 KB, in `gapack_misc_m`) holds one camera ("Camera
  Placer Editor: Multiplayer Menu"), the four class videos, curves and shaders (one a compute
  shader) and no mesh of its own by name. So what the Legends lobby shows is the island (or set
  dressing the mission places on it by hash) seen from that camera, with the red look the
  mission's data and shaders give.
- **It can very likely load offline.** The warp's network states (`WaitForNetConnection`,
  `WaitForNetPosition`, `WaitForClientsReady`, ...) only wait when a session state global is 5 (a
  Legends session up) or when warp flag bits 0x4000/0x8000 are set; `0x6622011` sets neither
  [static, section 2]. What `m_lm_menu`'s own scripts do with no session is **not known**: that
  is what the probe must show. The mod's `title_scene.txt legends` swap (built 2026-12-07,
  **never run**: no "LEGENDS" line in any of the 11 logs in the game folder) is the way to load it
  without ever starting the Legends session.
- **Jin is already there.** Every warp runs the `SpawnHero` state, and **the title world has a
  Jin of its own** [live: 2026-12-09 14:48:47, the arrival probe and the pair log name a Jin
  object `21B3E61D000` while `ghost_title` is the world; the island's Jin after Continue is
  another object]. The title world lists the hero kinds `hero`, `young_hero`, `heroine` [static].
  So a lobby on the island has the game's own Jin, and his look can be changed for display only
  with `+0x590520` (ARMOUR.md).
- **Recommended:** (a) the Legends lobby as the boot's world, through the existing swap, with the
  VR panel kept as it is, and the game's own loads for New / Continue / Load. **Probe first**
  (three short flat runs, section 7). If the lobby does not load offline, (c) the save's own spot
  as the lobby is the fallback, and it is almost all built already.

## 1. What the "in-between-story-missions" scene is

| Candidate | What it is in the data | Fit |
|---|---|---|
| **Legends' lobby** (between missions, the mode's main menu) | world `tsu` + mission `m_lm_menu` / task `t_menu`, camera "Multiplayer Menu" [static] | **The one the owner means** [guess, high]: it is where a Legends player returns between story missions |
| The storyteller's intro | `lm_storyteller_intro_a10#tandem#0..7` (in-engine scene packages, `gapack_misc_l`) and the movie `v_lm_storyteller_intro_ps5.webm` | A cutscene (Gyozen's tale), played with `m_lm_training` |
| Legends' load screen | `legendsmode_oni_loadscreen` (a bitmap) | A flat image |
| Mission intros | `lm_*_intro#tandem#0` (survival, raid, tengu, ...), `lm_quick_cam`, `lm_quick_cam_trainer` | Short in-engine shots on the mission's own map |
| Iyo's realm | world `raid_a` (324 cells), `m_lm_raid_a_01..03` | A whole other world: a raid, not a lobby |

Legends-only meshes in the mesh pack [static, names]: `legends_wormhole_mask`,
`rock_legends_spire_c_background`, `roots_legend_a`, `statue_lantern_a_legends`,
`bridge_shrine_a_legends`, `building_castle_tenshu_a_legends`, `iyo_tunnel_a`, the Gyozen
(`storyteller_*`) body and costume, and the class armours (`hero_samurai_armor_legends_*`,
`heroine_legends_*`, ...). Packages refer to meshes by a hash that is not the name hash the mod
knows (`h*101+c` finds none of them in `m_lm_menu`), so **which of these the lobby places is not
known statically**. The probe gives the lobby's position on the island; the screenshots give the
look.

## 2. Can it load in single player, offline? [static]

The warp runs 44 states (names at `+0x180BD00`; the dispatch at `+0x918731`, table `+0x919344`).
The network ones:

| State | Handler | What it waits for |
|---|---|---|
| `WaitForNetConnection` (6) | `+0x91BD30` | Reads the session state `[+0x3496740]` (`mov edx, [rip+...]` at `+0x91BD3A`): 4 skips; only **5** (a session) tests the warp's flag bits 15 and 14 against the session object |
| `WaitForNetPosition` (29) | `+0x918CA6` | `cmp [+0x3496740], 5`; anything else goes on |
| `WaitForClientsReady` (38) | `+0x91911D` | Flag bit 0 and a list of connected clients (none offline) |
| `WaitForCoopChecks` (39) | `+0x9191C5` | A byte on the warp (`+0x2D9`) |
| `FinishInstall` (12) | `+0x918A74` (its checks at `+0x91B71E..+0x91B856`) | Install progress; on failure **warps to the title** (`+0x50FB20`) or calls `+0x86BB40` (0x100) and ends the warp |

- Legends' flags `0x6622011` have bits 0, 4, 13, 17, 21, 22, 25 and 26: **not** 14 or 15. With no
  session (the story's state) these states pass at once, as they do for every story warp in the
  logs (`... WaitForNetConnection > ... > WaitForCoopChecks > ... Done in 4.1 s`) [live for the
  story's flags; static for Legends'].
- The "Legends mode unavailable for the current user, boot to title" message (`+0x545090`, wants
  `[+0x34CBB70] == 6`) is reached only from the **platform invite** handlers (`+0x4C27B0`,
  `+0x4C37E0`) [static]. The swap never goes through it.
- The online path is `WARP_TO_LOBBY` (session state 5) and `REQUEST_ENTER_LEGENDS_MODE` (MAIN-MENU.md).
  **The mod must never call either.** The swap only changes the title's own warp request (world and
  mission path), so no session is made.
- **Unknown until the probe:** what `m_lm_menu`'s scripts do offline (show Legends' menu UI, ask for
  PSN, wait, or send the game back to the title). The swap already watches for a bounce (a title
  warp within 20 s of the island loading: it then keeps `ghost_title` for the rest of the launch).

**Cost** [live, this PC, 2026-12-09 logs]: the title world's warp is about 4.1 s (`LoadWorld`
1.6 s); a save's island warp about 5.2 s. The lobby is an island warp (about 5 s) in place of the
title's, and Continue is a second island warp (about 5 s) from it. The island's memory is what
play uses anyway. While the swapped island is up its hash is stored as `ghost_title`'s, so the
game's 17 title checks say "title": **no autosave in the lobby** (it cannot touch a save).

## 3. The options

What the player sees, how the calibration flows into it, and how the panel's picks hand over. In
every option **the panel is the one built** (VrMainMenuPanel: New game, Continue, Load, Settings,
Quit, the Auto load box, both lasers), and the picks call **the game's own queue**, all live:
Continue and Load (`QueueLoadSlot +0x525BB0`), New game (`NewGame +0x9933C0 -> +0x525C40`, kind 2;
"queued ... the realm holds until Jin", 2026-12-09 14:31:56).

| Rank | Option | Feasibility | Risk | What the player sees |
|---|---|---|---|---|
| **1** | **(a) Legends' lobby as the boot's world**: `title_scene.txt legends` (the title's warp goes to `tsu` + `m_lm_menu`); the panel floats in it; picks queue the game's loads | **Medium-high**: the swap is built behind byte checks; the warp's net states pass offline [static]; Jin spawns with the island | **Medium**: the menu mission's scripts offline are unknown (UI, bounce, a stuck state); its camera may be a fixed menu shot (see below); 5 s more at boot | The game's own Legends lobby in 3D, in both eyes, Jin in it |
| **2** | **(c) The save's own spot as the lobby**: the seamless boot loads the newest save (live), Jin stands where the player left; the panel floats beside him; Legends red (`legends_world.txt red everywhere`, built) and the practice yard's dummies (built) while the panel is up | **High**: every piece is built; only the "panel in the world after the load" order is new | **Low** | The island where the save was, red-lit, Jin's body, the panel. Continue = close the panel (no load at all) |
| 3 | (d) The title world in 3D: pose the title's scripted camera (`+0xA38D31`) from the head, as the cutscene POV does, and bring the title's own Jin in front | Medium: head-posed scripted cameras are live (cutscene POV, bout 131); the title Jin exists [live] but his place is unknown | Medium: the title is a katana in grass under a storm, not Legends; moving the title Jin is new | The Ghost title scene around the player |
| 4 | (b) Stream the lobby's prefabs into the title world | **Low**: no lobby prefab is identified (above); making entities from prefabs is groundwork only (BATTLEFIELD-DEAD.md 6) | High: lifetimes, the title's one cell | Pieces of a set, not the lobby |

**(a) in detail.**
- *Calibration into it:* the launcher's T-pose runs before the game (AUTO-CALIBRATION.md). The
  boot shows the mod's realm only as a **veil** while the splash skip and the lobby's warp run
  (about 7 s), then the realm fades onto the game's lobby. The realm stops being the hub.
- *The view:* two cases, which the probe tells apart.
  - The game poses its main view at Jin (the probe's "main view posed N times"): the lobby is
    played like the world, standing at Jin, 6DoF; nothing new.
  - The menu mission holds its "Multiplayer Menu" camera (a scripted camera, "posed 0 times"):
    pose that camera from the head at a spot in the lobby (the cutscene POV's `PoseCutscene` path
    in CameraProbe.cpp does this for scripted shots), so the player stands in the lobby in
    stereo. The floating screen is not used.
- *New / Continue / Load:* the panel queues the game's request; the game unloads the lobby and
  warps to the save (its own loading screen; then the arrival as today). **The view never changes
  hands**: the lobby and the play are both the game's own image through the same camera hook.
  The swap gives the island its own hash back at that warp's `LoadWorld` (built).
- *Settings:* the game's own Options need the title's rows, which the lobby does not have (the
  Ghost title's script is not loaded). Keep the VR menu's own settings page; the game's Options
  from the pause menu once in play.
- *Quit:* `WM_CLOSE` as today.
- *If the probe fails:* the swap falls back by itself (the bounce rule, the tries), and the menu
  falls back to (c).

**(c) in detail.** Already almost the shipped flow with Auto load on: the realm covers the load,
Jin arrives. The change: when the menu should show (first launch, Auto load off, hold B), it
shows **after** the arrival, in the world, instead of in the realm before it. Continue closes it.
Load and New game queue the game's load as now. No save: New game straight away (or the title
world with (d)). This meets "in the game, with Jin, no hand-over", but it is the player's own
spot, not the Legends scene.

## 4. Jin (or a Legends samurai) in the lobby

- **On the island (a, c):** the warp's `SpawnHero` makes Jin [static]; the probe reads his place
  and whether the game poses its view at him. With no save loaded he wears whatever the title's
  story state gives (the last save's, or the default) [guess].
- **In the title world (d):** a Jin exists [live, above]; the probe gives his place against the
  title camera. He is never on screen at the title, so he is hidden or out of the shot [guess].
- **The look, display only:** `SetDisplayedGearInSlot` `+0x590520(actor, slot, kind, cosmetic,
  tier)` changes what he wears without the inventory (ARMOUR.md section 2); the game redraws it at
  its own refreshes, which do not happen in a lobby. Candidates: `ChestSamurai` (GEARK 270) with a
  Legends dye if its cosmetic list has one, the Legends helmet `hero_samurai_helmet_rank_5_legends`
  and an Oni mask (`HeadOniMask01..06`). Their meshes are on Jin's model (`hero.xpps`) [static].
- **A true Legends class body is not reachable:** Legends skins go through
  `SET_DISPLAYED_LEGENDS_SKIN_IN_SLOT` (handler not found), and the bank byte `+0x1D865F8` is 0 in
  story; "the armour with many swords" is still not identified (VR-MAIN-MENU.md 4.1).
- **First person:** in VR the player *is* Jin; the lobby shows his body from his eyes. A Jin to
  look at (a mirror figure) would need a second hero, which the game does not make. If the lobby
  camera stays scripted (the second case above), the player stands in it and Jin can stand
  in front of him, posed by the menu, as Legends shows its heroes [guess].

## 5. The plan

| Phase | What | Needs | Risk |
|---|---|---|---|
| **0** | **The probe** (built on this branch, section 6): three short flat runs (section 7) | the owner's runs, about 10 min | none: read only |
| 1 | **(c) now, for the beta**: the VR menu shows in the world after the seamless arrival (not in the realm before it); Continue closes it; Load / New game queue as today; Legends red `everywhere` while it is up; the realm stays only as the loading veil | VrMainMenuGame / SeamlessBoot order; `legends_world` red | low |
| 2 | **(a) if the probe passes**: the boot's title warp swapped to the lobby (`title_scene.txt legends`, the flags the probe picks); the panel placed at the lobby; a pick queues the game's load (the swap gives the hash back, built) | phase 0 results; the panel's anchor in a world with no fixed floor of ours | medium |
| 3 | The view in the lobby: Jin's own camera, or the menu camera posed from the head (cutscene POV path) at the probe's camera spot | phase 2 | medium |
| 4 | The look: display-only Samurai chest, Legends helmet, Oni mask on the lobby's Jin; the yard's dummies near him (built, untested) | ARMOUR probe ids | medium |
| 5 | Polish: Legends' load screen look for the veil, sounds, the lobby's Settings | | low |

The menu's code stays: the panel, the lasers, the Auto load key, the picks. Only **where** the
panel shows changes (in a game world, after a load) and what is behind it (the game's image, not
the realm).

## 6. Built on this branch: the lobby report (read only)

`title_scene.txt` in any mode (`probe`, `legends`, `mission`) now also starts a **lobby report**:
after each world the game loads, every 2 s for 40 s (20 lines a world, 100 a launch), one line:

```
title scene: lobby 4.0 s after "tsu" loaded (the island as the title): camera (x y z) looking (x y z),
  12 ms old; main view posed 0 times since the last line (the game's own camera: the floating screen);
  Jin 0x... at (x y z), 320.5 units from the camera; bank 0, session 0, Legends gate 3
```

- **camera**: the camera palette's latest pose (CameraProbe `GetSnapshot`), position and forward.
- **main view posed**: how many times the mod's camera hook posed the main view since the last line
  (`camera::MainPoses`): more than 0 means the VR view path works in that world as in play.
- **Jin**: the local hero (`[+0x34DBC30]`, by the code that reads it at `+0x4E470F`) and his place
  (`+0x120`), and his distance to the camera, in game units.
- **bank / session / Legends gate**: `[+0x1D865F8]` (1 is Legends' inventory bank), the session
  state `[+0x3496740]` (5 is a Legends session up: the online sign), and `[+0x34CBB70]` (6 is what
  the Legends entry gate wants). Each global is found through an instruction that uses it (byte
  checked, or by its pattern); not found, it prints `?`.
- Nothing is written. The worker reads with exception guards. Code: `src/game/TitleScene.h`
  (`LobbyDue`, `LobbyLine`, tested by `title_scene_selftest`), `src/game/TitleSceneGame.cpp`
  (`LobbyWorker`, the pieces `kLobbyPieces`).

## 7. What the owner should run (flat is enough, about 10 minutes)

Before: the agent copies the current `title_scene.txt`, `seamless_boot.txt` and `main_menu.txt`
aside (the owner's OK first: they are in the game folder). Every run starts from the launcher,
with the recording on.

1. **The title and a save (the baseline).** `title_scene.txt`: `probe`. `seamless_boot.txt`:
   `off`. `main_menu.txt`: `vr off`. Start; wait **45 s at the title** without pressing anything;
   Continue; wait 45 s in the world; quit.
2. **The lobby, the title's flags.** `title_scene.txt`: `legends` (same other files). Start; wait
   **60 s** on whatever shows, pressing nothing; take **two screenshots** (F12) at about 10 s and
   50 s; if a Legends menu or any sign-in / network message shows, screenshot it and press
   nothing on it; then press the panel-less way out: Alt+F4 (or quit from the launcher).
3. **The lobby, Legends' own flags.** `title_scene.txt`: two lines, `legends` and `flags legends`.
   Same as 2.
4. After: put the three files back as they were.

**What to capture:** `tsushimavr.log` of each run (the agent reads it: `title scene: LEGENDS`,
`warp ... Done in`, `the island ... is loaded as the title`, any `bounced`, and the `title scene:
lobby` lines), the screenshots, and the recording. If a run sits on a loading screen for more than
60 s, quit: the log shows the state it stuck in.

**What decides the plan:**
- Run 2 or 3 reaches `Done`, no bounce, `session` stays below 5, and the screenshots show the
  lobby: phase 2 goes ahead with that run's flags.
- `main view posed` > 0 in the lobby: Jin's own camera works there (phase 3 is free); 0: the
  menu camera is scripted, phase 3 poses it from the head at the logged camera spot.
- Jin's place against the camera in run 1 (the title) decides whether (d) is worth anything.
- A bounce, a stuck state, or any online prompt: (a) is off, (c) is the lobby.

## 8. Risks

- `m_lm_menu`'s scripts with no Legends session: unknown (the probe).
- The swap has never run; it is all byte-checked and falls back to `ghost_title`, but a stuck warp
  would need a restart (the game's, not the save's: nothing is saved in the lobby).
- The lobby's camera may be a fixed menu shot; standing in it needs the head-posed scripted camera.
- Boot time: about 5 s more than today's title, and one more island load on Continue.
- The panel's floor and anchor in a world that is not ours (the realm gave a known floor).
- Settings: the game's Options are not reachable from the lobby (the title's script is gone).
- Online: the mod never calls `WARP_TO_LOBBY` or `REQUEST_ENTER_LEGENDS_MODE`; the report's
  `session` value is the watch for anything that does.

## Sources

In the repo: MAIN-MENU.md ("How Legends gets its red background", "The Legends scene behind the
title"), VR-MAIN-MENU.md, LEGENDS-WORLD.md, ARMOUR.md, BATTLEFIELD-DEAD.md section 6,
CUTSCENE-POV.md, AUTO-CALIBRATION.md, FLOATING-UI.md. The game's logs in the game folder
(`tsushimavr.log`, `tsushimavr.1..10.log`, 2026-12-09). The installed exe and the archive
listings (read only).
