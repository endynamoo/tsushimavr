# "Create your samurai" at the spirit start, and the dead samurai's weapons (research and stage A, 2026-12-18)

> **Status (2026-12-18):** stage A built behind `spirit_creator.txt`, shipped off (no file), **untested
> in the headset**. Stage B built the same day behind the same file's words `body` and `weapons` (both
> left out unless the file says so), **untested in the headset**: section 5. Stage C (Jin's own
> model, textured, posed dead; the beat after Rise) the same evening, untested: section 6.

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
   A Man / Woman choice closes the page for a dark load and opens it again; the moment stays open over
   it (2026-12-22, untested; FEMALE-SAMURAI.md 8).
2. **The dead samurai** (the old Jin in his own armour, lying near): there is **no known way today to
   make a second body of the hero's model**. Every candidate is listed below with its cost; the
   cheapest real ones are (a) the game's own samurai corpse props (`corpse_samurai_a/b_*`, resident,
   but placing a prefab is not solved: BATTLEFIELD-DEAD.md 6) and (b) a frozen copy of the player's
   own body drawn by the mod's renderer from the game's model at runtime (the inventory v2 work's
   "draw the game's model" path). **Built the same day: the corpse meshes drawn by the mod (section 5).**
3. **The weapons beside it:** the beta starts armed (the stamp keeps the gear rows: katana from
   `t_inside_armory_collect_katana`, the tanto the new game's own; STORY-STAMP.md "What it does").
   The way that never edits the save: JinArms' `Kit` (NO-KATANA.md) says katana and tanto are not
   owned until picked up; the game's objects stay in his things, hidden, and the mod's hard-mode
   machinery (a katana Dropped at a world place, the finder, force pull, the pick-up) puts them on
   the ground beside the body. A new "lay it Dropped at (x, y, z)" entry in CameraProbe.cpp's katana
   update and the tanto's is the missing piece. **Built the same day (section 5.3).**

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

## 2. The dead samurai and the weapons (stage B: the research; built: section 5)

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
| A | The creator at the spirit start, the world held, Rise, the wake after it | built, shipped off; the owner turns it on with `spirit_creator.txt` |
| A2 | Headset test on a throwaway new game (and `test` on any save); then ship on | next build |
| B | The dead samurai (the game's own lying samurai body, drawn by the mod) and the katana and tanto laid Dropped beside it (section 5) | built 2026-12-18 behind `body` and `weapons`, untested |
| C (B2) | Jin's own model in his look, textured, posed dead with his skeleton and weights from the install (section 6) | built 2026-12-18, untested |
| C (B3) | The beat after Rise: the spirit rising from the body, the spawn-in sound there, the finder's marks on the blades (section 6.5) | built 2026-12-18, untested |

## 5. Stage B as built (2026-12-18; untested in the headset)

Branch `feat/spirit-creator-b` from `test/beta` 293c751a2. Tags as above, plus **[install]**: read
from the player's own install by `dead_samurai_selftest --install` (names, counts and sizes only).

### 5.1 The body: which way, and why

The cheapest safe way of 2.1 turned out to be a mix of (a) and (b): **the game's own lying samurai
bodies drawn by the mod**. The corpse props (`corpse_samurai_<a|b>_face_<down|up>_a_geom`) are plain
static meshes in `gapack_meshes.psarc`, already posed lying on the ground (no skeleton, no pose to
read) [install]. The mod reads one from the install at runtime the way the inventory v2 reads an item
(`ItemModelLoad.h`; the four bodies added to `tools/item_models/item_models_index.py`'s list and the
generated `ItemModelIndex.h`: 34 meshes, 260 records, every one found; the 30 items' records
unchanged) and draws it itself; the game's prefab and placement (the open problem of 2.1 a) are not
used at all.

| Word | Mesh | Detail drawn | Box |
|---|---|---|---|
| `down` (the default) | `corpse_samurai_a_face_down_a_geom` | class 6, 4 parts, 9 589 triangles, 1.3 MB | 200 x 108 x 38 cm |
| `up` | `corpse_samurai_b_face_up_a_geom` | class 9, 3 parts, 10 543 triangles, 1.4 MB | 186 x 91 x 49 cm |
| `down2` | `corpse_samurai_b_face_down_a_geom` | class 6, 3 parts, 10 543 triangles, 1.4 MB | 200 x 108 x 44 cm |
| `up2` | `corpse_samurai_a_face_up_a_geom` | class 9, 4 parts, 10 097 triangles, 1.4 MB | 187 x 91 x 40 cm |

Not the hero's own armour: the hero's armour meshes (`hero_samurai_armor_*`, among them
`hero_samurai_armor_broken`) are skinned and stored standing in their rest pose [install]; lying them
down needs his skeleton and weights (stage B2). The corpses are samurai in samurai armour: "a samurai
who fell here" [guess that it reads as the old Jin from a few metres].

How it is drawn [code]: the gadget painter (`render/GadgetMesh.cpp`) has a new shape `kDeadBody`
whose vertices come at runtime (`SetRuntimeShape`; each painter, the headset's and the recording
window's, copies a new set to an upload buffer of its own at its next draw, the old one kept until
`Stop`). One `Placed` in the world (`DeadSamuraiGame.cpp Placed`), projected by
`CameraProbe.cpp ProjectOverlays` with each image's own camera, so both eyes of native stereo see it
from their own eye; lit as the gadgets are (the game's sun or moon and the image's light at its
place, `GadgetShade.h`); hidden behind the game's depth; never in the game's collision (nothing of
it exists in the game). Not drawn farther than 150 m from the eye. Cost: about 10 000 triangles once
per eye, one draw call; 1.4 MB of upload memory once.

No texture is read (as the inventory): each part has a flat colour of its own [guess]. The bodies are
cut by region (torso, legs, arms, head; `--install` prints each part's box), in a different order per
mesh: a small compact part (under 15 % of the triangles, no side over 45 cm: the head) is skin and
hair, the others take dark lacquered armour, faded indigo cloth and worn leather in turn
(`DeadSamurai.h PartColour`).

### 5.2 Where it lies

At the moment's first ask for the Samurai page (the play view is up), the place is wanted: Jin's feet
(`+0x180`, read on the game's thread while wanted) and the gaze heading (the feature row's `OnBody`
after the gaze). On the camera's thread (`CameraProbe.cpp`, after the dropped items' rays) 8 headings
are tried, the gaze's first, then 45 degrees either side at a time; each is three rays straight down
(`groundray::CastSolid`, the ground flags) at the body's middle `distance` cm ahead (260 by default)
and its two ends across the way the samurai looks. A heading is used when all three meet ground, none
water or a puddle, within 80 cm of the feet's height and within 30 cm of each other. The body lies
across the way the samurai looks (seen whole), 3 cm into the ground. No usable heading: the gaze's
way at the feet's height (logged). No ray answered in 3 s (the thread could not cast): the same.

### 5.3 The weapons

At the moment's end (Rise, the menu closed another way, or given up) the katana and the tanto are
asked to lie between the samurai and the body: the katana 75 cm nearer than the body's middle and
25 cm to the right, along the body; the tanto 65 cm nearer and 45 cm to the left, pointing at it;
each dropped from 35 cm above the ground there with no speed, so the drop's own rays and physics land
it (the sword's three-ray landing, its surface, sticking or lying).

- The katana (`CameraProbe.cpp DriveDraw`, before the draw machine's step): only while it is on the
  belt (Stored or Sheathed), no hand on it, its scabbard on the belt, nothing of it on the ground and
  not `no_katana.txt`; its `Fallen` dropped at the place and the machine put straight to Dropped
  (`NativeDraw.h SwordDraw::PlaceDropped`). From there it is any dropped sword: the machine asks the
  game to draw it (as after the game puts a dropped sword away), shows it where it lies, the pick-up,
  the force pull and the finder work.
- The tanto (`DriveTanto`, beside equipment.txt's put-back): only from its sheath; dropped at the
  place and put straight to Dropped (`Tanto.h PlaceDropped`, the put-back's own).
- An ask not taken in 30 s (a blade in a hand, on the ground, `no_katana.txt`) is given up, loudly.
- JinArms' `Kit` is **not** changed (unlike 2.2's plan): an unowned katana cannot be pulled
  (`arms::MayPull`), so the blades stay owned and simply lie on the ground; until picked up the
  samurai has none to draw (the scabbard and the sheath on the belt are empty). The game's save is not
  touched; a load or a fast travel gives them back as for any dropped blade.

### 5.4 Memory safety

Nothing new is written into the game's memory: the body is the mod's own draw; the feet and the
ground check's `ignore` are read fresh (the ignore on the camera's thread each image a place is
wanted); the blades go through the draw machines' Dropped state, whose joint writes are the existing
ones (made each image from Jin's joints read that image).

### 5.5 Words and logs

`spirit_creator.txt`: `body on|off|down|up|down2|up2` (a pose turns it on), `weapons on|off`,
`distance <cm>` (150..600, 260). The headset test's file: `on`, `test`, `body on`, `weapons on`.

```
spirit creator: spirit_creator.txt read: on: ...; the dead samurai lies down (corpse_samurai_a_face_down_a_geom, 260 cm away); the katana and tanto beside it laid on the ground at Rise (Dropped: pick up or pull); TEST: ...
dead samurai: reading corpse_samurai_a_face_down_a_geom from the install (a worker at the lowest priority)
dead samurai: corpse_samurai_a_face_down_a_geom read from the install in N ms: detail class 6, 4 part(s), 9589 triangles (1.3 MB on the GPU once shown), box 200 x 108 x 38 cm; drawn by the mod, both eyes, lit by the scene, no collision
dead samurai: the place is wanted (the moment asks for the Samurai page): 2.6 m from the samurai, the way the samurai looks first, found by the game's rays
dead samurai: lies 2.6 m from the samurai, +0 deg from the gaze (try 1 of 8), on Sand -2 cm from the feet, at (x, y, z)
dead samurai: drawn in N image(s) in the last 10 s (on the GPU: 28767 vertices), the nearest eye 2.4 m away
dead samurai: the katana and the tanto are asked to lie beside the body (dropped from 35 cm above the ground there; ...)
dead samurai: the katana laid beside the body: Dropped, falling from 35 cm (pick it up or pull it; ...)
drop: the sword LANDED on the ground (rays), sloping ...
dead samurai: the tanto laid beside the body: Dropped, ...
drop: the sword is back (PICKED UP, ...)
```
Failures (`dead samurai: FAILED: ...`): the mesh not read (`NOT read from the install (why)`), a blade
`NOT laid` (why) or not laid in 30 s, the feet not read for 20 s. Guesses logged as such: `NO usable
ground`, `NO ray on the camera's thread`.

### 5.6 Tests

`dead_samurai_selftest` (pure): the words, the headings, the ground's checks, the layout (the blades'
frames rigid and right-handed, between the samurai and the body), the body's vertices (recentred, the
length along X, the normals turned with it, the head's skin); `--install <game>` reads the four poses
from a real install (4 of 4). Untested: everything in the game (the draw, the light, the place, the
katana's Dropped from the belt and the game's draw it asks for, the pick-up).

## 6. Stage C as built (2026-12-18, the same evening; untested in the headset)

**The fallen samurai's look (2026-12-18, the owner after the first headset run):** `body jin` (the default)
now always wears Jin's default body in the prologue's broken samurai armour (`hero_samurai_armor_broken`,
its `_rank_1_shirt`, the hanging `_broken_shoulder_anim`, the footwear; his head, beard and first hair),
not a copy of what the samurai wears. `body own` keeps that copy (and falls back to the fallen look when the
look cannot be read). The broken armour's arrows are left out: they go through him, so lying on his back
they reach 85 cm under him and lift the body off the ground (`hero_body_selftest --install` prints each
mesh's height).

The owner: "it should be correctly textured we already have Jins addresses". The body is now **Jin's
own model**, in **the look he has at the moment**, **posed dead and laid on his back**, **textured with
the game's own colour textures**. `body on` (and the new word `jin`) is this; the lying samurai
corpses of stage B stay as the words `down`, `up`, `down2`, `up2`. Tags: [install] read from the
player's install by `hero_body_selftest --install` (counts only), [code], [guess].

### 6.1 What is read, and from where [install]

| What | Where | How the mod finds it |
|---|---|---|
| His skeleton (655 joints: rest rotation, place, scale under the parent), every mesh's record (streams, position scale and offset) and its material (textures by name hash) | `/hero.xpps` in `gapack_misc_h.psarc` (23.8 MB, raw) | `HeroBody.h ParsePackage`: the package's asset from its " DIC" chunk |
| The meshes (indices, positions, normals, UVs, four joints and weights a vertex) | `/meshes/hero_*.xmesh` in `gapack_meshes.psarc` | by the MD5 of the name (311 in `HeroBodyIndex.h`) |
| The colour textures | `/bitmaps/<name>.sps` in `gapack_bitmaps_*.psarc` ("XTBS": BC1/BC3/BC7 with the whole mip chain) | a material's texture hash is the game's name hash of the texture's own name, which the file name writes with a bar for the kind's dot: `hero_body_torso_mtl.msac.d.0.sps` is `hero_body_torso_mtl.msac|d`, `x.msac.d.<hex>.sps` is `x.msac|d.<hex>` (330 colour textures in `HeroBodyIndex.h`, all found) |

`tools/hero_body/hero_body_index.py <game>` writes `src/game/HeroBodyIndex.h` (names, MD5s, sizes, hashes
only; nothing of the game's). The layouts were read in the player's files and cross-checked against the
public description in the MIT "Ghost of Tsushima Toolkit for Blender" (Dave349234: `importer/core.py`,
`importer/skeleton.py`, `tex_db.py`, `texture_manager.py`): facts only, no code of it is used.

### 6.2 His look [code]

When the moment asks for the Samurai page (before the creator can change anything), the game's thread
reads Jin's model once (reads only, fresh: `ReadLook`, AppearanceGame.cpp's layout): his model data
`[pawn+0x28]`, the rig count (655: the grown Jin), the group index `[def+0x90]`/`[def+0x98]` and the
removed bits `[pawn+0x4F0]`. Every shown group that is one of his meshes (`<mesh>_grp`, or without
`hero_`) is drawn. If that cannot be read (another model on him, the heroine, the flashback's young Jin)
or not within 3 s: **the default look** (the samurai clan armour `hero_samurai_armor_base_rank_1_2_3`,
its footwear and rank 1 ropes, his head, the Sakai rank 1 hair, the beard, his bare arms and hands).
The textures are the materials' own (the dye a gear look swaps in is not read [guess: a dyed armour
shows its undyed colours]).

### 6.3 The pose [code, install]

His rest pose (arms straight out) with turns (`HeroBody.h kDeadTurns`, Jin's own joint numbers from
Appearance.h): the arms down to his sides (72 degrees at each upper arm), the neck and head fallen to
his right, the legs a little apart. Each vertex is skinned once on the CPU by its four joints (pose
times the rest's inverse), then the body is laid on its back (his up along the ground away from the
samurai, his face to the sky), its box centred and its lowest point on the ground. Checked offline: the
hips at 100.7 cm in the rest pose, the left hand lowered below the hips, lying 182 x 78 x 46 cm.
**A guess:** a body lying straight with the arms at its sides is a laid-out body, not a sprawled fall.
That is now only the fallback: by default the body **falls** there (6.9, the owner: "You should ragdoll
it so it lays down correctly").

**Two fixes found in the ragdoll's mock-up (they show in the laid-out pose too):**
- *His forearms were missing.* The broken shirt's sleeves end at the elbow and `hero_body_hands` starts at
  the wrist, so a hand lay apart from its arm. The fallen look now has `hero_body_l_lower_arm` and
  `hero_body_r_lower_arm` (his bare forearms; [guess] the pair the game shows under this armour, the
  `_fore_arm` pair is shorter).
- *The cloth's own joints.* A vertex's joint id under -1 is one of the game's cloth joints (the hair's
  strands, the armour's hanging plates and cords, the boots' straps: 1041 in the Sakai hair, 204 in the
  broken armour); `SkinMesh` sent them all to the root, so they stayed where the rest pose had them while
  the body moved. Now (`SkinMesh` given the rest pose) each follows the skeleton joint nearest its vertices,
  of the joints its own submesh uses (a strap its own leg, a strand the head); a submesh of cloth only (a
  plate) follows one joint rigidly, the nearest of all (no stretching between joints).

### 6.4 Drawn [code]

The painter's runtime shape (`render/GadgetMesh.cpp`) now takes parts and textures
(`SetRuntimeModel`): the textures are uploaded block-compressed as stored (no decoding), with their mip
chains, on a copy queue of their own (not waited for: until it is done the parts are grey), into the
heap's last 64 views. Hair and beard parts are cut by their texture's alpha (`Part::cutout`: the shader's
`paint.x` 2, a `step` on the alpha, no branch or discard: the NVIDIA rule of the shader kept).
Budget: each mesh's finest detail class within 25 000 triangles; the default look is 31 parts, about
50 000 triangles, 15 textures (22 MB as stored), read in about 0.2 s on the worker.

### 6.5 The beat after Rise (B3) [code]

- **The wake at the body:** for 6 s after the moment ends, pale spirit fire (the onryō's "spirit" ramp,
  as Tsukumo's wisps) rises from along the body: five tongues growing from 30 to 150 cm, fading in over
  1 s and out over 2.5 s (`DeadSamurai.h WakeTongues`, added to the spirit fire's scene in
  `ProjectOverlays`). The game's own Legends smoke cannot be started there: it is started on an entity
  and the body is not one; the game's smoke on Jin (stage A's wake) still plays.
- **The cue to look:** the game's Legends spawn-in sound (`fx_legends_player_spawn_in`) played at the
  body (chihomura's audio spawn, the spirit wake's own call): heard from where the body lies.
- **The blades:** laid Dropped (5.3), so the weapon finder marks them and keeps their orange highlight
  (weapon_finder.txt, on by default).
- The view is never turned for the player (VR).

### 6.6 Memory safety [code]

No write into the game's memory is added. The look is read on the game's thread from the pawn the hub
hands that image (`BodyCtx::jin`), under SEH, once; the sound goes through chihomura's existing call.

### 6.7 Logs

```
dead samurai: Jin's look is wanted (the moment asks): his shown groups read at the next image
dead samurai: Jin's look read from his model: N shown mesh group(s): hero_head hero_hair_beard ...
dead samurai: Jin's own model read from the install in N ms (his own look): M of N mesh(es), P part(s), T triangles (X MB), K of K colour texture(s) (Y MB, block-compressed as stored), 655 joints, posed dead (arms down, head fallen) and laid on his back, box 182 x 78 x 46 cm
dead samurai: drawn in N image(s) in the last 10 s (on the GPU: V vertices), the nearest eye D m away
dead samurai: the beat after Rise: the samurai's spirit rises from the body for 6 s, the spawn-in sound at it
dead samurai: the beat's sound (fx_legends_player_spawn_in) played at the body (x, y, z)
```
Failures: `Jin's look NOT read (why): the default look`, `FAILED: Jin's model (/hero.xpps) NOT read
from the install (why)`, `meshes NOT drawn: ...`, `textures NOT read (their parts in flat grey): ...`.

### 6.8 Tests

`hero_body_selftest` (the matrices, the rest pose and the turns, the laying, a texture's header and
chain, the index); `--install <game>` reads the default look from a real install: 655 joints, 5366
records, 13 of 13 meshes skinned, 15 of 15 textures, and (6.9) the ragdoll settled on the game's grid of
flat ground and two 15-degree slopes, skinned and set on it (`--dump <prefix>` writes each body for a
mock-up, `--seed` another fall). `fallen_ragdoll_selftest`: flat ground, a 15-degree slope and a 12 cm
step (every bone on or over the ground, resting on it, lying low, the bones' lengths within 1%), the same
seed the same body, 40 seeds all settled, the grid made whole, every joint's skin rigid and on its point.
`dead_samurai_selftest` adds the wake's tongues and the blades clear of a fallen body;
`spirit_creator_selftest` the `ragdoll` word. Not tested: anything in the game.

### 6.9 The fall: a ragdoll (2026-12-18; untested in the headset) [code, install]

`spirit_creator.txt` word `ragdoll on|off` (on by default; `off`: the laid-out pose of 6.3). The body is not
a game entity (the mod draws it), so the game's own ragdoll cannot act on it: the mod settles its own,
once, on the CPU (`game/FallenRagdoll.h`, pure; no game memory written).

- **The ground:** once the place is chosen (5.2), the camera's thread casts a grid of 7 x 5 rays straight
  down (2.64 m along the body, 1.6 m across, more of it toward the samurai where the blades lie), 12 an
  update, with the place's own ray (`groundray::CastSolid`, the ground flags, water and puddles not
  ground). A ray more than 80 cm above or below the place's ground, or 45 cm over all its neighbours (a
  bush or a branch), is dropped; a missing one takes its neighbours' mean; fewer than 70% answered: the
  laid-out pose. The heights in the body's frame make a height field (bilinear); its plane's slope is logged.
- **The bones:** 27 points on Jin's own joints (the hips, the spine, the chest, the neck, the head, the
  shoulders, elbows, wrists and hands, the hips' sockets, knees, ankles and toes) and beside them (the
  belly's and the chest's fronts, the crown, the face, the ears), each with a radius from the default
  look's mesh (the torso 18-20 cm: its armour). The pelvis, the chest and the head are rigid sets; the spine
  and the neck are ball joints between them; the limbs are sticks.
- **The limits:** cones at the waist (40 deg), the neck, the shoulders (110 deg about out-down-forward), the
  hips (55 deg), the wrists and the ankles; the knees bend back only (up to 125 deg, with 75 deg of play
  for the hip's twist); the elbows up to 145 deg, not backwards. Limbs are kept out of the torso, the head
  and the thighs, and each leg out of the other. A limit never pushes a point into the ground.
- **The fall:** Verlet with position-based constraints, 120 steps a second, 20 passes a step. Standing at
  the place, arms down (6.3's pose), facing along the body's line either way, tipped back 25-45 deg (up to
  40 deg to a side) and pushed, the arms flung, the knees giving way a little, the body turning: all
  seeded by the place (each place its own fall, the same one every time there). From the 2nd second a
  knee left standing up falls outward and every point is stirred a little (nothing stays propped on a limb
  like a strut); the damping then grows until it rests (at most 4 s). Then it is moved so its middle is the
  place and let rest there for up to 1 s. A fall that does not come to rest is run again with the next
  seed (up to 3).
- **Back to the skeleton:** each rigid set's turn from its points, each limb's the least turn from its
  parent's, with the upper arm and the thigh twisted so the elbow and the knee bend their own way. All
  655 joints follow their bone (fingers, armour, cloth), the spine's, the neck's and the shoulders'
  helpers blended between the two bones they join; each skin is that turn after the dead pose's.
  Skinned once (`SkinMesh`), then the whole mesh is moved so the lowest 4% of its vertices (the back or
  side that lies on the ground) sit 2 cm into the field: a strap or plate that pokes deeper stays under
  the ground (the game's depth hides it) and the body does not float on it.
- **The blades:** if the body reaches past their usual places toward the samurai, they move clear of it,
  each dropped over its own ground (`DeadSamurai.h LayBlades`).
- **Cost:** 30-50 ms on the worker (lowest priority) plus up to 3 camera updates of 12 rays.

Checked offline (`hero_body_selftest --install`, the default look on the game's grid): on flat ground and
on 15-degree slopes, on its back (sometimes its side or front), the hips' joint 18-22 cm over the ground,
the mesh moved under 3 cm onto it with 2-3% of its vertices (straps, plates) more than 3 cm under. The
mock-up renders (`--dump`) were looked at. **Guesses:** the radii and limits are tuned by eye in a mock-up;
the knees are often bent (a crumpled fall more than a toppled one); on rough ground smaller than the grid
(44 x 40 cm) the body follows the grid, not each root.

Logs:
```
dead samurai: the ground under the body: 35 of 35 rays met it (2.6 x 1.6 m), slope 4 deg
dead samurai: ragdoll settled in N steps (X ms): on its back, hips at H cm over the ground, ground from R rays (slope D deg); the mesh moved +S cm onto it, U% of it more than 3 cm under (straps and plates)
dead samurai: ragdoll NOT settled (why): the laid-out pose
dead samurai: the blades will lie clear of the fallen body (its edge E cm toward the samurai)
```
`why`: `ragdoll off in spirit_creator.txt`, `no ray answered on the camera's thread`, `too few of the
ground's rays met ground`, `the ground's rays did not come in 10 s`, `the skeleton is not the grown Jin's
(655 joints)`, `still moving after 3.5 s`. `the place changed while the body fell: it is read again at the
next moment` after a reset during the fall.

## 7. The body's rendering, and when it lies there (bout 407, 2026-12-18 evening; untested in the headset)

Branch `feat/fallen-render` from `test/beta` f92d868e9. The owner after bout 407: "The body has rendering
issues ... it should only spawn during the spirit start and not every time you respawn but this is a good
way to test it first then make it only happen one. It looks unshaded and does not cull in relation to the
correct geometry."

### 7.1 Why it looked unshaded [code, log]

The normals are right: `hero_body_selftest --install` now checks them against each triangle's own face
(99.4% agree in the laid-out pose, 97.8-98.4% after each fall). The painter lit the body as it lights a
kunai: the image's light around one spot (its origin) plus the game's sun by N.L (the log: `60% of the
light from it (50 deg up)`). A body on its back faces the sky almost everywhere, so N.L and the image's
light were nearly the same all over it: flat. The game's own shading (shadow map, ambient occlusion,
contact with the ground) never reaches a mesh the mod draws over its image.

Fix (`render/MeshOcclusion.h`, the shader's use in `gadget_mesh.hlsl`): he never moves once fallen, so his
occlusion is baked once on the worker: a 2 cm grid of his triangles and the ground under him (the
ragdoll's field), 32 cosine-weighted rays of 40 cm from each vertex (each place once) on each of its two
sides, into `Vertex::o` (the share of the sky its outside sees and the bent normal) and `Vertex::m` (its
inside's share; a baked shape has no bare metal). The shader multiplies the light from the sides (and the
reflections) by 30% + 70% of that share (the game's shadows are not black), and lets the sun in only within
the cone the vertex is open to around the bent normal (a bent-cone test): the crook of the arm, the folds and the side on the ground stay dark whatever
the sun's way, and the lit side follows the sun. His shade on the game's ground: a sheet of 8 cm cells on
the field around him (45 cm past him), baked against him alone, drawn black over the image by the light he
takes from the ground there (`Vertex::m` `kGroundShade`), nothing at its rim. The gadgets keep `o` (0, 0, 0,
1) and are drawn exactly as before. Branch-light: `step`, `lerp`, `select` only; no discard.

### 7.2 Why it did not hide behind the right things [code, log]

- **Its game-depth bias was the gadgets' 12 cm** (`game_depth.txt`, made for the gadgets on his own arms):
  anything less than 12 cm in front of the body (grass, a stone, the ground's edge, the blades beside it)
  did not hide it. Now each shape may carry its own (`Placed::depthBias`): the body 2 cm plus 0.4 cm a
  metre off (the game's depth is read stretched from the upscaler's size, coarser far off).
- **One-sided by the smooth normal:** a pixel whose interpolated normal turned from the eye was drawn with
  alpha 0, yet still wrote the meshes' own depth. The broken armour and shirt are open shells and its
  plates thin, so the inside of a sleeve or collar or the back of a hanging plate was a hole to the ground
  (the offline render shows them), and where such a pixel was drawn first it hid the body behind it.
  Baked shapes are now two-sided by the triangle's own facing (`SV_IsFrontFace`; the pipeline's front is
  counter-clockwise, as the meshes are wound), each side lit by its own baked sky.
- **Cut-out hair drawn first:** a hair texel cut away (alpha 0) also wrote depth, hiding the scalp and face
  drawn after it. The parts are now drawn shade first, solid parts next, cut-out parts last.
- **The meshes' own depth is reverse-Z now** (z / w = 3 cm / distance, cleared to 0, GREATER): the old
  1 - 3 / distance was a third of a centimetre coarse at 40 m, so the layers of armour and cloth fought.
- **Drawn every image to 150 m:** bout 407 drew it in 626 images in 10 s with the nearest eye 43.9 m away.
  Now within 60 m only, and only in an image whose view its ball (its farthest vertex, its shade included)
  reaches (`DeadSamurai.h BodySight`; `gm::SphereInView`).

### 7.3 When it lies there [code, log]

The moment (and so the body) comes only from the spirit start's summary in a new game
(`storystamp::SpiritStartDone()` rising), which a reload of that save never replays: once a save by
construction, no record of our own needed. What the owner saw: with `test` the body is laid once per mod
start on any save, the respawn puts the samurai back on the same shore, and nothing ever cleared it, so it
lay beside him again after each death. Now (`DeadSamurai.h OnRespawn`, at `spirit::DeathEvent::Back`):

- shipped (no `test`): the first respawn after the spirit start clears it (it is the spirit start's alone);
- `test`: it is laid again beside the samurai at every respawn (a new place, a new fall; the blades stay
  with him), so it can be tested over and over.

Logs to look for:
```
dead samurai: laid by the spirit start of a new game
dead samurai: laid by TEST (spirit_creator.txt test: once per mod start on any save, and again at each respawn)
dead samurai: its light baked in N ms (render/MeshOcclusion.h): U vertices each 32 rays of 40 cm through a X x Y x Z grid of 2 cm, the sky's share S% on average, D% of them in deep shade; its shade on the ground G vertices (darkest K%); lit by the sun only within each point's open cone, two-sided
dead samurai: the respawn: laid again beside the samurai (TEST: spirit_creator.txt test); the blades stay with the samurai
dead samurai: the respawn: cleared (the body is the spirit start's alone): not drawn again in this world
dead samurai: drawn in N image(s) in the last 10 s (on the GPU: V vertices), left out of O out of view and F beyond 60 m; the nearest eye M m away (laid by ...)
```

Measured offline on the real body (`hero_body_selftest --install`, flat ground): baked in 235 ms on the
test machine (57 044 vertices, a 150 x 166 x 49 grid); the side on the ground sees 6% of the sky, his top
80%; his shade 2 448 vertices. The offline render (below) shows the lit side following the sun, the
crooks and the ground under him dark, and the unbaked body flat and with holes, as in the headset.

Checked offline: `gadget_mesh_selftest` (the bake on a cube on the ground; on the device, both shader
kinds: the lit side follows the sun, a shut sky with the sun outside its cone is darker, the shade darkens
the ground and an open one changes nothing, baked faces are two-sided), `game_depth_selftest` (a shape's
own 1 cm bias hides it 3 cm behind a wall that the file's 12 cm let it show through),
`dead_samurai_selftest` (the sight, the bias, the respawn rule), `hero_body_selftest --install` (the
normals, the real body's bake: its time, the side on the ground dark, the side up open, its shade). An
offline render of the real body: `hero_body_selftest --install <dir> --dump <prefix>`, then
`gadget_mesh_selftest --render-body <prefix>_baked.vtx <out.png>` (keep both out of the repository).

## Sources

All in this repo: SpiritStart.h, StoryStampGame.cpp, SpiritGame.cpp, Spirit.h, InGameMenu.h,
InGameMenuGame.cpp/.h, SamuraiCreatorGame.cpp, SamuraiCreator.h, JinArms.h; docs/SPIRIT-RESPAWN.md,
STORY-STAMP.md, SAMURAI-CREATOR-RESEARCH.md, FEMALE-SAMURAI.md, BATTLEFIELD-DEAD.md,
SPAWN-NEVER-APPEARS.md, NO-KATANA.md, INGAME-LOBBY.md, ITEM-IDS-AND-SPAWNING.md. No outside source.
