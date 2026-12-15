# The Legends hub as the VR main menu (research, 2026-12-15)

The owner (2026-12-15): "Use that bridge to find the in-between loading area used for Legends
(story mode) so we can make the game load that as the VR main menu, and then put our screen on
it." And, on what happens if it can't: "If not, we generate one later in a similar fashion."

This builds on the research already done for the menu, which still holds:
[INGAME-LOBBY.md](INGAME-LOBBY.md) (2026-12-09: the lobby is `tsu` plus `m_lm_menu`; the warp's
network states pass offline), [MAIN-MENU.md](MAIN-MENU.md) ("The Legends scene behind the
title", the `title_scene.txt` swap), [VR-MAIN-MENU.md](VR-MAIN-MENU.md) (the realm and panel as
built) and [LEGENDS-BRIDGE.md](LEGENDS-BRIDGE.md) (the pack request). This page adds what is new
and recommends one path.

Branch `research/legends-hub-menu`, from `test/beta` (8415260). Sources: a read-only copy of the
exe (v1053.9.1110.1020, pefile and capstone), the unpacked package copies in `C:\Apps\_tools`
(read only; only names, sizes and float layouts were read), the game folder's `tsushimavr*.log`
of 2026-12-15 (read only), and public sources (cited). Clean room: no other mod's code or data.
Tags: **[static]** read in code, **[data]** seen in the packages, **[live]** in the logs,
**[public]** a cited web source, **[guess]** inferred.

## Short answer

- **The Legends "in-between area" is not a level of its own.** Legends' lobby is the story
  island `tsu` with one small mission, `m_lm_menu` (task `t_menu`), seen from that mission's
  camera ("Camera Placer Editor: Multiplayer Menu"), with a **flat 2D menu** on top. Sucker Punch
  said as much when describing Yōtei's lobby: "Ghost of Tsushima's lobby was a flat 2D menu"
  [public: blog.playstation.com, 2026-03-09, "Ghost of Yōtei Legends: everything you need to
  know"]. The game has four worlds: `ghost_title`, `tsu`, `iki`, `raid_a` [static,
  INGAME-LOBBY.md]. Between story-mission chapters Legends shows a load screen
  (`legendsmode_oni_loadscreen`, a bitmap) and the storyteller's scenes (`lm_storyteller_intro`
  tandem scenes, the `v_lm_storyteller_intro_ps5` movie). Neither is a walkable space [data].
- **The bridge's pack request cannot bring the area by itself.** `m_lm_menu`'s package (588 KB)
  holds the mission's scripts, its camera placer, four class videos, curves and shaders (one a
  compute shader) [data]. The 3D you see is the island's cells around that camera. Only a world
  warp streams those cells, and only the warp's SpawnMission state places the camera. A request
  for the package would make the data resident and nothing else (LEGENDS-BRIDGE.md 1.4).
- **And not at the title anyway (by the game's own rule).** The runtime request the bridge copies
  (`ENSURE_DEFAULT_CHARACTERS`) runs only when the loaded world's record lists kind 3 or 22 first.
  The warp marks the title's warp FullyUnload, which it does when either end is not 3 or 22. So
  the title world is very likely neither, and no runtime pack request is allowed there
  (section 2) [static; guess medium-high for the title's kind]. The new probe `bridge_hub`
  confirms it in one run.
- **The way to load it is the warp, and that is already built.** `title_scene.txt legends`
  sends the boot's title warp to `tsu` with Legends' menu mission path. It keeps `ghost_title`'s
  hash so the game's 17 title checks still say "title" (no autosave), and it falls back by itself
  on a bounce. It has **never been run** (every 2026-12-15 log: `title scene: off (no
  title_scene.txt)`) [live].
- **Recommended path:**
  1. One flat run with `bridge_hub` and `title_scene.txt probe` (read only).
  2. One flat run with `title_scene.txt legends`.
  3. If the island comes up as the title with no bounce and no session, put the VR menu panel
     (VrMainMenuPanel, unchanged) in front of the player there, and pose the menu camera from
     the head (INGAME-LOBBY.md phase 3).
  4. If it bounces or wants the session, the fallback is the owner's "generate one": our own
     space (section 5). Most of it is built.

## 1. What the area is, piece by piece

| Piece | What it is | Where | Tag |
|---|---|---|---|
| World | `tsu`, the story island (1666 cells) | the warp's world name; `+0x864B30` builds Legends' menu warp with world `tsu` (`+0x112ED28`) | [static] |
| Package(s) | `m_lm_menu.sprig` (hash `0x1085E9F04A374F5D`), listed in the pack table; the island's own packages come with the warp. `m_lm_training` is the tutorial area's (the "Trainer"), the other place the lobby flag targets | `gapack_misc_m`; pack table | [data, static] |
| Mission / task | `m_lm_menu` + `t_menu` (`0x11E30490D44`), pushed as one mission path (`+0x923B70`) | `+0x864B30` | [static] |
| Warp flags | `0x6622011` = RespawnAll, NoFadeOut, ResetMissions, AllowDevRespawn, ForceReloadLangData, ResetWarpTaskDiscovery, **TargetLegendsLobbyOrTrainer** (`0x2000000`), AcknowledgeHeroUpgrades. `| 0x40` (SuppressPulse) for the trainer. The title's `0x200303` = RespawnAll, RollbackToCheckpoints, AllowQueue, **FullyUnload**, ForceReloadLangData | the flag-name switch `+0x831D70` (value -> name, every bit checked) | [static, high] |
| Camera | one camera placer, "Camera Placer Editor: Multiplayer Menu"; its place on the island is in the package's compressed data and was not decoded. 13 repeated float triples in the package (x 1050..2950, y -86..855) look like 2D layout values, not island positions [guess] | `m_lm_menu.sprig.xpps` `+0x19E08` | [data] |
| Lighting, sky | the island's own time of day and weather. The red look is the mission's data and shaders (not decoded). LEGENDS-WORLD.md: no Legends-only sky; the look is grading plus effects | | [guess, medium] |
| Scripts and UI | `t_menu` starts the lobby UI: class select, the hero reveal (`SHOULD_HIDE_FOR_HERO_REVEAL`, `HeroReadyLobbyStateChanged`), arena hover (`LegendsArenaHoveredInLobbyChanged`), the pre-lobby test (`IS_AT_PRE_LOBBY` `+0xCF9D90 -> +0x864060`), weekly rewards and dailies (`CURRENT_REWARDS_WEEK`, `TRY_REROLL_DAILY`), friends and invites (`FRIENDS_LIST`, `TRY_INVITE_FRIEND`, `CAN_MMIP`) | native names `+0x128B840..+0x128BBD0` | [static, names] |
| Online in it | the UI's natives above, the session (`WARP_TO_LOBBY`, `REQUEST_ENTER_LEGENDS_MODE`, `UpdateConnection +0x709850`), net packs (LEGENDS-BRIDGE.md 3.4) | | [static] |

**Our rule: nothing online runs.** With the swap the session is never made, because the mod does
not call `WARP_TO_LOBBY` or `REQUEST_ENTER_LEGENDS_MODE`. The warp's network states only wait when
the session state is 5 or on flag bits 14/15 (DeduceWorldFromHost, WaitForUnspawnSync), and
`0x6622011` has neither (INGAME-LOBBY.md 2). What `t_menu`'s scripts do with no session (ask for
PSN, show the lobby UI, bounce to the title) is the one unknown. It is what run 2 below answers.

## 2. Can the game load anything at the title? [static]

- **The title is a world of its own**, `ghost_title` (one cell, about 4 s to load: the katana in
  the grass), loaded by `WarpForTitleWorld +0x50FB20` with flags `0x200303` (MAIN-MENU.md). So the
  title *does* render a 3D scene, and its background can be swapped for another world by its
  warp. That is what `title_scene.txt legends` does.
- **The world record** (game `+0x1ED1FD0` + `0x1E988`) is filled at each world load (`+0x59C210`
  -> `+0x599E60`, from the catalogue entry `+0x510240` finds by the world's name). It holds:
  - `+0x00`: the name (a refcounted string, letters at `+4`);
  - `+0x08` / `+0x10`: a list of rows (0x18 bytes each, a kind at `+0x10`).
- **`+0x5102F0(record)`** returns the first row's kind that is 1, 3, 14 or 22 (-1 if none).
  - **ENSURE's flow test** `+0x59A9F0` lets the runtime request run only when that kind is 3 or 22.
  - **The warp** (`+0x917411..+0x91743E`) tests the same on the world it goes to and the world it
    leaves. If both are 3 or 22 it sets RespawnAll (bit 0); otherwise it sets FullyUnload (bit 9).

  So 3 and 22 are the gameplay worlds' kinds. The title's warp carries FullyUnload, so the title
  is most likely not one of them. The bridge's loader keeps ENSURE's test (it waits for "now"), so
  **`bridge_load` would wait forever at the title**, by design.
- **A correction to LEGENDS-BRIDGE.md:** ENSURE's "registration flag" (`mov rax, [+0x1EF0958];
  cmp byte [rax+4], 0`) is the world record's name pointer: it asks "is a world named?", not a
  registration switch. `+0x1EF0958` = `+0x1ED1FD0 + 0x1E988`.
- Even if a pack request were allowed at the title, `m_lm_menu`'s data would sit unused: its
  camera and scripts belong to a mission on `tsu`, and `ghost_title` has no `tsu` cells.

## 3. How to make it the VR main menu

| # | Way | What happens | Verdict |
|---|---|---|---|
| **A** | **Boot into the lobby**: `title_scene.txt legends` (the title's warp goes to `tsu` + {`m_lm_menu`, `t_menu`}); `flags legends` uses Legends' own `0x6622011` | the island loads as the title (about 5 s more than today); its hash is stored as `ghost_title`'s, so no autosave and the title checks hold; Continue / Load / New game from our panel queue the game's own loads (live calls) | **Recommended**, after the probe runs. Built, never run |
| B | Boot into the island at the lobby's spot with **no** menu mission (`tsu`, no mission path): a quiet place, no Legends scripts at all | the island at its default spawn; we would need the camera's place (not decoded) or our own pick | The safe middle if A's scripts misbehave: no online code can start. Needs a small change to the swap (a `world` mode without the path) |
| C | Load a save, then warp to the lobby (a "hub" state before play) | a second island warp; the save's story state is live, so autosave and the task graph are running | Worse than A: two loads, and a save is exposed |
| D | `bridge_load m_lm_menu` at the title | refused by ENSURE's rule (section 2), and would show nothing | **No** |
| E | Our own space (section 5) | the realm as now, or the training yard backdrop | The fallback ("we generate one later") |

**"Put our screen on it":** the panel is a quad layer (VrMainMenuPanel / MenuPanelLayer), not part
of the game's image, so it floats in front of whatever world is up. In A, the game's flat menu
does not exist (the Ghost title's script is not loaded; Legends' menu UI is the one thing we do
not want). So "our screen" is **our panel**, and the game's flat title is not needed. The game's
Options stay in the pause menu once in play, and our panel's Settings page covers the boot.

**The view in the lobby** (INGAME-LOBBY.md 3): if the game poses its main view at Jin there
(`title scene: lobby ... main view posed N`, N > 0), the player stands in it, 6DoF, as in play.
If the menu camera holds the view (N = 0), pose that scripted camera from the head, as the
cutscene POV already does (CameraProbe `PoseCutscene`).

## 4. Risks

| Risk | Where | How it stays small |
|---|---|---|
| `t_menu`'s scripts with no session: a PSN prompt, a stuck lobby UI, or a bounce to the title | the menu mission | the swap's `tries 3` / `bounce 20` (it falls back to `ghost_title` for the launch); run 2 shows it; way B has no scripts at all |
| Something online starts | the session natives, net packs | never called by the mod; the lobby report's `session` value (5 = a session) is the watch; abort the path if it ever reads 5 |
| The save | the lobby is the title by hash | no autosave on a title world; no save loaded; nothing written |
| Streaming and time | a whole island warp at boot | about 5 s more than the 4 s title [live, 2026-12-09], and Continue is a second island warp |
| Crashes | the warp with a mission path the title never sends | every address byte-checked at start (TitleSceneGame.cpp); one flat run first |
| The camera / floor | the panel's anchor in a world that is not ours | the panel follows the head's floor, as the realm does |

## 5. If it cannot load: our own space ("we generate one later")

The owner: "If not, we generate one later in a similar fashion." Two ways, both with **no game
files copied out** (the project rule: no game-derived files ship; the game's own assets are only
used in place, at runtime, by the game itself).

**(a) Assembled in the game, at runtime, from what is already loaded.** A quiet place on the
island, or the training yard, turned into a spirit-realm look:

- **Grade and sky:** the Legends red already written into the blended environment set (LEGENDS-WORLD.md,
  `legends_world.txt red everywhere`; since 2026-12-15 the sun turns red too). Fog, desaturation
  and cloud writes are proven (Mushin's storm).
- **Time and weather:** dusk held and Thunder or Clear asked of the weather maker (Sunshine.h,
  MushinStorm.h), both live.
- **Props and life:** the training yard's dummies (TrainingYard.h, built) and the game's own
  spawns (SpawnSystem). Particle effects on objects: the psys lookup (Chi-Homura's path).
- **Place:** the practice yard / training yard save, or a fixed spot (a remote shore) teleported
  to after the load.
- **Effort:** about 1 to 2 agent-days, all levers live. It needs a save loaded (the seamless boot
  already does this).

**(b) Drawn by the mod, composited by OpenXR, no game scene at all.** This is what ships today.
The realm (`render/MenuRealm.h`, `shaders/menu_realm.hlsl`: black to red sky, a red ground, the
pillar of light, drifting flakes) is drawn into each eye behind the panel. The panel
(`render/VrMenuPanel.*`) is a quad layer. It is confirmed in the headset (VR-MAIN-MENU.md status,
2026-12-10).

- Making it "similar" to the Legends area means more of our own shapes: ink-stroke ground,
  layered paper flakes, a stylised mask of our own in the sky, and depth layers for parallax.
  It means no game art (Iyo's mask is game art: drawn from scratch only).
- **Effort:** 1 to 2 agent-days for a richer realm (pure shader maths with a selftest, as now).
  It works with no world loaded, from the first frame.

**What the mod already has for either:** the realm shader and its pipeline guard; the floating
screen and the panel layer; the title grade (`render/TitleGrade.cpp`, the red Legends grade of the
game's image); the Legends red blend writes; the training yard and its dummies; the quad and
black layers of the seamless boot.

**Recommendation if A fails:** use (a) with the training yard as the backdrop for the beta's
"in the game, with a body" wish (INGAME-LOBBY.md option c), and keep (b) as the loading veil.

## 6. The proof step (built: oni.txt `bridge_hub`, find-only)

**Built on `research/legends-hub-menu`:**
- `src/game/LegendsBridge.h`: `FirstWorldKind`, `PackRequestAllowed`, `WorldNameOf`, `HubDue`,
  the record's offsets. Pure, checked in `tests/legends_bridge_selftest.cpp`.
- `src/game/LegendsBridgeGame.cpp` (`HubWorker`, `HubLook`).
- oni.txt's word `bridge_hub` (OniGroups.h, development, never in the shipped text).

A thread of its own reads, so it also runs at the title, where the game-thread tick may not.
Nothing is written and nothing in the game is called. On each world change and every 10 s:

```
legends bridge: hub probe ON (oni.txt `bridge_hub`, development): ... (the game object +0x1ED1FD0, its world record +0x1E988)
legends bridge: hub: world "ghost_title" (hash 0362F519A3D60AEA: ghost_title (the title)); its record (+0x1E988): N rows, kinds [...]; first kind K (+0x5102F0's pick of 1/3/14/22): a runtime pack request is NOT allowed here by ENSURE's rule (3 or 22); m_lm_menu listed #i, m_lm_training listed #j; pack requests now: R registered, E entries, Legends packs asked for: none; the mode byte 0; the bridge's game-thread tick: T (P while playing) in the last 10.0 s
```

It answers:
- the title's kind (is a pack request ever allowed there);
- the island's kind after a load;
- whether `m_lm_menu` is listable;
- what the game itself requests at the title;
- whether the game-thread tick runs at the title (where a later dev word would act).

With `title_scene.txt legends` it also shows the lobby's world and whether `t_menu` pulls Legends
packages (the "Legends packs asked for" field).

### What the owner should run (flat, about 6 minutes, no save is touched)

1. **The title and a save.** `oni.txt`: add the word `bridge_hub`. Write `probe` in
   `title_scene.txt`. Start from the launcher. Wait 30 s at the title, Continue, wait 30 s,
   quit. Expected:
   - `legends bridge: hub: world "ghost_title" ... NOT allowed here`;
   - after Continue, `world "tsu" ... ALLOWED here`;
   - the `title scene: warp ...` lines.
2. **The lobby.** Same files, `title_scene.txt`: `legends`. Start, wait 60 s pressing nothing,
   take screenshots at 10 s and 50 s, and quit with Alt+F4. Look for:
   - `title scene: LEGENDS`;
   - the warp `... Done in N s`;
   - `legends bridge: hub: world "tsu"` (as the title);
   - any `bounced`;
   - the `title scene: lobby` lines (`session` must stay below 5; `main view posed`).
3. Afterwards, remove `bridge_hub` and delete `title_scene.txt`.

**What decides:**
- Run 2 reaches `Done`, with no bounce, no session and the lobby on screen: build way A (the
  panel in the lobby, the view posed from the head).
- A bounce or a prompt: try way B (the island with no menu mission) once, else section 5.

## Sources

- [public] PlayStation.Blog, "Ghost of Yōtei Legends: everything you need to know about the online
  co-op multiplayer mode", 2026-03-09 (blog.playstation.com/?p=416331): "Ghost of Tsushima's
  lobby was a flat 2D menu."
- [public] earlier citations in VR-MAIN-MENU.md 1.1 and INGAME-LOBBY.md (blog.playstation.com
  2020-10-05; gameinformer.com 2020-10-16 and 2024-05-06; playstation.com Legends page).
- [static] GhostOfTsushima.exe v1053.9.1110.1020 (read-only copy): `+0x59A9F0`, `+0x5102F0`,
  `+0x59C210`, `+0x599E60`, `+0x510240`, `+0x917400..+0x91743E`, `+0x91A888`, `+0x831D70` (the
  warp flags' names), `+0x864B30`, `+0xCF9D90`; strings `+0x1196880..+0x1196CB8` and
  `+0x128B840..+0x128BBD0`.
- [data] `m_lm_menu.sprig.xpps` (587,676 bytes): its readable names and float layout only.
- [live] `tsushimavr.1.log` .. `tsushimavr.10.log`, 2026-12-15: `title scene: off (no
  title_scene.txt)` in every launch.
