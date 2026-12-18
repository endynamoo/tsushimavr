# "Create your samurai" at the spirit start, and the dead samurai's weapons (research and stage A, 2026-12-18)

> **Status (2026-12-18):** stage A built behind `spirit_creator.txt`, shipped off (no file), **untested
> in the headset**. Stage B (the body and the weapons beside it) is research only: next week.

The owner (2026-12-18): "Research how we can do a "Create your samurai" moment in the spirit start so
users make their user first, and we put their starting weapons with a dead jin nearby (ship this off)
but if we get it in today we do if not it'll be next week."

Branch `feat/spirit-creator` from `test/beta` b5b049429. Tags: **[code]** read in this repo,
**[doc]** from an earlier research page of this repo (cited), **[live]** a game log quoted there,
**[guess]** not checked. Nothing was run in the game for this page; no game file was read for it
beyond what the cited pages already hold. Player text: "the onryō", "your samurai", "you".

## Short answer

1. **The moment fits the spirit start's own end.** The spirit start (SpiritStart.h, driven by
   StoryStampGame.cpp) ends with its summary line, the view back after a 3 s fade-in, Jin the grown
   Jin on the shore, the prologue stamped. The flag `storystamp::SpiritStartDone()` goes true at
   exactly that line and only there (never at a load; cleared at the title) [code]. So "once per new
   game" is free: a rising edge of that flag. **Built (stage A):** 2 s after the edge, with the
   play view up, the in-game VR menu opens on the **Samurai** page (`ingamemenu::OpenPage`), which
   already has the out-of-body preview, the near stop of the game's time (0.01) and the look saved
   per slot. A line "Create your samurai, then Rise." and a **Rise** row are added to the page while
   the moment is open; Rise (or closing the menu any other way) ends it. The spirit's wake smoke
   (the Legends spawn-in on the shore) waits for Rise, so the onryō rises when the samurai is made.
2. **The dead samurai** (the old Jin in his own armour, lying near): there is **no known way today to
   make a second body of the hero's model**. Every candidate is listed below with its cost; the
   cheapest real ones are (a) the game's own samurai corpse props (`corpse_samurai_a/b_*`, resident,
   but placing a prefab is not solved: BATTLEFIELD-DEAD.md 6) and (b) a frozen copy of the player's
   own body drawn by the mod's renderer from the game's model at runtime (the inventory v2 work's
   "draw the game's model" path). Next week.
3. **The weapons beside it:** the beta starts armed (the stamp keeps the gear rows: katana from
   `t_inside_armory_collect_katana`, the tanto the new game's own; STORY-STAMP.md "What it does").
   The way that never edits the save: JinArms' `Kit` (NO-KATANA.md) says katana and tanto are not
   owned until picked up; the game's objects stay in his things, hidden, and the mod's hard-mode
   machinery (a katana Dropped at a world place, the finder, force pull, the pick-up) puts them on
   the ground beside the body. A new "lay it Dropped at (x, y, z)" entry in CameraProbe.cpp's katana
   update and the tanto's is the missing piece. Next week.

## 1. The moment (stage A)

### 1.1 When [code]

The spirit start's steps (SpiritStart.h `Step`): Watch, FadeOut, Stamp, (Dismount), Place, Stay,
Adult, (Restamp), GameView, FadeIn, Done. At FadeIn's end (3 s) `Advance` sets `summary`;
StoryStampGame.cpp logs `spirit start: done in N s (...)` and stores `g_spiritDone = true`
(StoryStampGame.cpp, `if (a.summary)`). It is set nowhere else; `Reset` (at the title) clears it. A failed
sequence (`ENDED EARLY ... FAILED`) also reaches the summary: the moment still opens then (the
player still needs a samurai; the failure line says what else went wrong).

What else runs at that edge:
- the spirit's **wake** (Spirit.h `Why::Wake`, SpiritGame.cpp `in.wake = s.wake && spiritDone &&
  !g_wasSpiritDone`): the Legends spawn-in smoke and sound 600 ms later;
- the **stray pause watch** (SpiritStart.h `PauseWatch`, 5 s after Done): the game's pause count the
  warp left is let go. The menu's pause is a clock slot (`clockslot::WantMenuPause`), not that count
  (GamePause.h), so the two do not meet; the 2 s delay keeps the menu out of the fade anyway.
- overrun's camp requests, which waited for the spirit start (`HoldsWorldRequests`), run at their next
  pass: graph requests, not time; they are not slowed by the menu.

**Chosen:** the rising edge, then `delay` ms (2000 by default), then the first moment a play image
(the hub's `ImageCtx::gameplay`: Jin's own camera, no cutscene, no title) is fresh (within 1 s).
The page ask waits for the panel to be allowed (no game menu screen, no VR main menu, no controls
guide; `InGameMenuGame.cpp`), and is dropped after 5 s (`kPageAskMs`): asked again up to 3 times,
then given up loudly.

### 1.2 The world held [code, doc]

Nothing new is needed: opening the in-game VR menu with `menu_button.txt pause on` (shipped) stops
the game's clock (the focus slot at 0); the Samurai page then asks its near stop
(`ingamemenu::KeepPlayView`, creator.txt `preview_time`, 0.01: one second of the game's in 100 s)
so the gameplay camera keeps posing for the preview (SAMURAI-CREATOR-RESEARCH.md 6.2, verified in
bout 354). Enemies, arrows and fire move at 1/100. The pad the game sees is neutral while the panel
is up. With `pause off` in menu_button.txt the world runs: logged as such.

### 1.3 Confirm and play

- **Rise** (one word, InGameMenu.h `OneWord`): a row added to the Samurai page only while the moment
  is open. Clicking it closes the panel (`ingamemenu::Close`); the menu's own let-go returns the
  controls; the creator's preview ends with the page (its own rule).
- Closing the menu any other way (the menu button, Back then Resume) also ends the moment: nobody is
  kept in a menu.
- The spirit's wake smoke waits while the moment is pending or open (`wake hold`, the default), and
  plays as the menu closes: "the onryō rises". `wake free` plays it at the edge as before.

### 1.4 One time per save

- The edge is once per new game (above). A load never sets the flag, so a save loaded later never
  opens the moment (its look is the creator's per-slot record).
- Quitting during the moment: the look chosen so far is already in `tsushimavr_look.json` (the
  creator saves each click). The game's autosave after the stamp is a save past the spirit start: no
  moment on its load.
- A second new game in the same session: the title clears the flag; the moment's state resets with
  it and the next spirit start gets the moment again.
- `test` in spirit_creator.txt: the moment once per mod start at the first settled play image, on any
  save, without the spirit start (for headset tests on a throwaway save).

### 1.5 Built (stage A; untested in the headset)

- `src/game/SpiritCreator.h` (pure; `spirit_creator_selftest`): the words, the moment's stages
  (Idle, Wait, Asked, Open, Done, GaveUp), the wake hold, the page's line and Rise row.
- `src/game/SpiritCreatorGame.cpp/.h`: the feature row `spiritcreator` (control thread: the stages;
  game thread: the play image's time), the Rise click.
- **Minimal hooks in other files:** SamuraiCreatorGame.cpp (two calls: the page's line and row in
  `Content`, the Rise click first in `Row`), SpiritGame.cpp (the wake latched and held while
  `spiritcreator::HoldsWake()`), Features.cpp (the row after `creator`).
- `spirit_creator.txt`: not shipped (no file: off), listed with the launcher's development switches
  and in the uninstaller.

Words: `on` (an empty file is on too), `off`, `delay <ms>` (0..30000, 2000), `wake hold|free`,
`test`.

Log lines (prefix `spirit creator:`; the spirit's own two with `spirit:`):
```
spirit creator: spirit_creator.txt read: on: the Samurai page opens 2.0 s after the spirit start (create your samurai, then Rise); the wake smoke waits for Rise
spirit start: done in N s (...)
spirit: the wake on the shore waits for the samurai creator's Rise (spirit_creator.txt)
spirit creator: the spirit start is done: the Samurai page opens in 2.0 s (create your samurai, then Rise); the wake smoke waits for it
spirit creator: asking the in-game VR menu for the Samurai page (ask 1 of 3); the world held by the menu's pause (the page's near stop while it is shown)
vr menu (in game): page "Samurai" shown (the spirit start: create your samurai): the panel opened on it
creator: page opened (...); the view steps out of the body while it is shown
spirit creator: the Samurai page is up (ask 1, 0.4 s after asking): the moment is open
spirit creator: Rise clicked: closing the menu
vr menu (in game): closed (Rise: the samurai is made (the spirit start)); ...
spirit creator: done: the menu closed after 42.3 s (Rise); the wake smoke may play
spirit: the wake on the shore let go (the samurai creator's moment ended)
spirit: smoke on Jin (...) at the spirit start's wake on the shore ...
```
Failures (loud, `spirit creator: FAILED: ...`): `the Samurai page was NOT shown after 3 asks: given
up (...)`, `no play view for 60 s after the spirit start: given up (...)`, `the Samurai page is not in
the in-game VR menu (creator.txt off?): given up`. Each lets the wake go.

## 2. The dead samurai and the weapons (stage B: research, next week)

### 2.1 A body of the hero's model: the candidates

| Way | What it takes | Looks like "the old Jin" | Risk | Cost |
|---|---|---|---|---|
| **a. The game's samurai corpse props** | `corpse_samurai_a/b_<pose>` (22 prefabs; most resident in core_common, BATTLEFIELD-DEAD.md 1.1) placed by the game's make-from-prefab `+0x5A3760` and place `+0x93BA70` | a samurai, not Jin's own armour | medium-high: `+0x5A3760` takes a proxy-site object, not a name; who frees it (BATTLEFIELD-DEAD.md 6) | 1-2 days, a probe first |
| **b. A frozen copy drawn by the mod** | at the spirit start's black, read the hero's skinning palette once (the pose under the black) and draw his model's meshes from the game's own buffers at runtime with the mod's renderer, at the body's spot; no file shipped | **yes**: his model, his worn armour (whatever groups are shown) | medium: reading the model's vertex and index buffers and his palette at runtime; lighting the copy (the gadget meshes' scene-lit path, GadgetShade.h) | 2-3 days; shares the inventory v2 work's "draw the game's own model" path |
| c. A person killed on arrival | the spawn system's person path (SPAWN-NEVER-APPEARS.md) in a host roster, then `SNAP_TO_DEAD_IMMEDIATELY`/`ENSURE_DEAD` | the roster's soldier (a Mongol in the overrun world: no friendly rosters left) | medium: a full person while alive, AI notices bodies (`CCorpseMarker`) | 1 day; the wrong body |
| d. The hero's model on a person | the model is picked for the hero at spawn (`+0x79C140` the package, `+0x79C280` its registered model; SAMURAI-CREATOR-RESEARCH.md 12.3, the heroine hook); a person's model comes from its archetype's prefab | yes | high: no path found to give a non-hero pawn the hero's model | unknown |
| e. A second hero | the warp's `SpawnHero` makes the one hero; "a second hero, which the game does not make" (INGAME-LOBBY.md) | yes | very high (one hero everywhere in the game's code) | not advised |

**Recommended:** (b) for the look the owner asked for ("the old Jin in his own armour"), with (a) as
the fallback when (b) is not ready: a samurai corpse is still "a samurai who fell here". Pose for (b):
the hero's own ragdoll at the moment the black falls (LIVE-RAGDOLL.md; the dismount throws Jin off the
horse) or a fixed lying pose; read once, frozen.

### 2.2 The weapons beside it

What the player holds at the spirit start [doc: STORY-STAMP.md "What it does" step 3]: the katana
(`t_inside_armory_collect_katana`, kept in the stamp: "the beta starts armed"), the tanto (the new
game's own), no bow (`t_train_bow_acquired` is not stamped), the gadgets of the gifts.

The plan, without touching the save or the inventory (NO-KATANA.md "build around, not remove"):
1. At the moment's Rise: `JinArms` Kit katana and tanto **not owned** (the no-katana mode's rules,
   live, for this world only: no draw from the hip, the belt's katana hidden, no game katana moves).
2. The katana and the tanto put **Dropped** at two spots beside the body (the hard mode's state: the
   world place kept, the finder marks them, force pull and the pick-up work; SPIRIT-RESPAWN.md 4).
   Missing: an entry in CameraProbe.cpp's katana update (and the tanto's `PlaceDropped`) that lays a
   blade Dropped at a given world place instead of launching it from the hand.
3. Picked up: the Kit owns it again (the JinArms Owned event); the rest of the play as today.
4. Persistence: the "picked up" mark in the mod's own record beside the save (`equipment.txt`'s
   per-slot record), so a load before the pick-up lays them there again, and after it never.

The bow: not part of the start (not given by the stamp). A bow beside the body would need the game's
bow item granted at the pick-up (the gear natives, not researched for the bow).

### 2.3 Where the body lies

The shore spot is `storystamp::kShore` (60334, -266742, -453), Jin placed there by PlaceJin with the
ground found. The body 2..3 m ahead of where he faces (so the preview's 3/4 view and the first look
after Rise both see it), its ground from the game's ray (the sword's three-ray landing); never in
water (the shore: the landing's water test, as the dropped sword's).

## 3. Risks

- **The hero's model is the player's model.** Whatever the creator puts on the player, a copy drawn
  from the live model (2.1 b) shows the new look unless the copy is read before the creator opens
  (under the spirit start's black: the old Jin's armour, as the owner asked). Read it then.
- **Saves:** stage A writes nothing (the creator's own look file only, as before). Stage B's Kit and
  Dropped blades are the mod's; the game's save keeps the katana and the tanto; a "picked up" mark
  is the mod's record. Nothing in the game's save changes.
- **Quests:** none. The prologue is stamped before the moment; the moment asks nothing of the graph.
- **The menu at the spirit start:** a game menu screen up at that time (a tutorial card is stamped
  away before the fade: `tutorials::PassNow`) would hold the page ask; it is asked 3 times over
  about 18 s, then given up loudly (the player can still open the Samurai page from the menu).
- **The wake held:** if the moment never opens (given up), the wake is let go at once.
- **Flat mode:** the mod does nothing there (no VR menu): no moment.

## 4. The staged plan

| Stage | What | When |
|---|---|---|
| A | The creator at the spirit start, the world held, Rise, the wake after it (this branch) | **today, shipped off**; the owner turns it on with `spirit_creator.txt` |
| A2 | Headset test on a throwaway new game (and `test` on any save); then ship on | next build |
| B1 | Read-only probe at the spirit start's black: the hero's palette and model buffers (2.1 b), the corpse props near the shore (BATTLEFIELD-DEAD.md's probe), logged | next week, day 1 |
| B2 | The katana and tanto laid Dropped at a world place (the CameraProbe.cpp entry), the Kit not owned until picked up, the per-slot mark | next week, day 1-2 |
| B3 | The body: (b) the frozen copy, or (a) a corpse prop when (b) is not ready | next week, day 2-3 |
| B4 | The beat: the camera's first look at the body after Rise, the finder's highlight on the blades | next week |

## Sources

All in this repo: SpiritStart.h, StoryStampGame.cpp, SpiritGame.cpp, Spirit.h, InGameMenu.h,
InGameMenuGame.cpp/.h, SamuraiCreatorGame.cpp, SamuraiCreator.h, JinArms.h; docs/SPIRIT-RESPAWN.md,
STORY-STAMP.md, SAMURAI-CREATOR-RESEARCH.md, FEMALE-SAMURAI.md, BATTLEFIELD-DEAD.md,
SPAWN-NEVER-APPEARS.md, NO-KATANA.md, INGAME-LOBBY.md, ITEM-IDS-AND-SPAWNING.md. No outside source.
