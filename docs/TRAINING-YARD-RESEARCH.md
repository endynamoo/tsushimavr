# Training yard: research and design (beta gate, 2026-12-14)

> **Status (2026-12-14, `feat/training-yard`):** tasks 1 to 7 built, not yet seen in the headset.
> Differences from the plan below: the page has 4 rows (Start/Leave, Reset dummies, Sparring
> partner, Next lesson) and 4 lines (status, lesson and count, prompt, the ticks), since a page
> holds at most 4 rows under 4 lines; the swing lesson counts real hits on any enemy (all of them
> are held in the yard), and the bow's hit is the far dummy's health going down. The strip is two
> rows of 48 letters (it was one row of 27; the owner, 2026-12-14), low in the middle under the
> HUD: 7 of 12 lessons fit on one card; a longer prompt is shown as cards, one every 2.6 s.

The owner (2026-12-14): "We need the training yard in the beta I forgot to mention that.
Research and add to beta gate."

Why: the PSVR2 tester's video (build/housekeeping/captures/PSVR2-TESTER-ISSUES-2026-12-12.md):
"I have no idea how to do anything" (13:55), and they never found force pull, the two-handed
grip, the bow draw or the crouch. A place to learn every mechanic, with prompts and enemies
that reset, is the answer.

Tags: **[static]** read from the player's own exe (build v1053.9.1110.1020, a read-only copy in
scratch) or from our own source; **[live]** seen in tsushimavr.log; **[web]** public pages,
cited; **[guess]** inferred. Nothing here comes from another mod.

## Short answer

- **We already have half of it.** `src/game/PracticeYard.h` + `PracticeYardGame.cpp`
  (2026-12-09, shipped in 0.2 behind `main_menu.txt` `yard on`, **off by default, never run**:
  every log since then says "Practice yard greyed" [live]) makes three dummies through the
  spawn system, 5 m in front of you, keeps them passive with a hook on the waves'
  `SetInstruction` (+0xA84280), and brings back any that fall after 4 s. The training yard is
  that plus: an in-game way in, safety (no final death), lessons with prompts, a sparring
  partner, and a first-run hint.
- **Where: the yard comes to you.** It starts where you stand, from the in-game VR menu, with
  no load. It ends when you leave it (100 m) or pick Leave. The VR main menu's existing row
  (renamed "Training yard") loads your newest save and starts it there. For a new game, the
  natural spot is the spirit start's shore (`StoryStamp.h kShore`), where every fresh mod save
  begins, so the first-run hint sends new players into it from there. A fixed yard spot that
  you teleport to and back from waits until after Friday (see "Where", option C).
- **The game's own training things can't be used.** The straw dummy is a camp prop, the
  archery and bamboo challenges are story-tied minigames, and the mod can't spawn a static
  prop. The dummies are real enemies held passive, so the mod's real hits, blocks, sparks,
  dismemberment and Kage-Kubi all work on them as in a real fight.
- **Friday-sized:** 7 tasks of 1 to 5 hours. Tasks 1 to 4 (about 14 h) are the minimal
  shippable yard; 5 to 7 finish it.

## 1. Where

### What the game has [static]

Strings in the exe (scratch copy, `strings` by a small script):

| Thing | Found | Usable? |
|---|---|---|
| Training dummy actor | None. Only the set-dressing prop `custom_ma_mongol_melee_dummy_001` in the Mongol camps' world cells (VR-MAIN-MENU.md 4.2). `CAmbientSpecProbeDummy` is a lighting probe. | No. It's not an actor, it has no hit reaction, and the mod can't spawn a static prop. |
| Archery | `ArcheryGame`, `ArcheryChallenge`, `ArcheryChallengeCompleted`, `CompleteArcheryGame`, `ArcheryGameTracking`, `SharpshooterTarget`, `photo_archery` | No. The archery challenges are on Iki Island and need Sensei Ishikawa's tale and Tadayori's armour [web: Push Square, Fextralife, Gamer Guides, below]. That's story progress, and the story is stamped out. |
| Bamboo strike | `BambooGame`, `BambooStrike1..5`, `BambooStrikeExit`, `CompleteBambooGame`, `BambooTracking` | No. It's a button-timing minigame at fixed world spots, and our hits don't reach it. |
| Training components | `CTrainingComponent` / `TRAINING_COMPONENT(_DATA)`, `CompEventTrainingComplete`, `ON_TRAINING_COMPLETE`, `training_tags`, `IS_TRAINING_TAG_SET`, `ACTIVE/INACTIVE_HERO/ROSTER_TRAINING_TAGS`, `TRAINING_WEAPON_KIND`, `UsesShimuraTrainingReactions`, `ShimuraOmiTraining`, `OmiTraining`, `MissionTrainingYuna`, `m_lm_training.sprig` | Not for Friday. These are mission components: the prologue/flashback sparring with Lord Shimura, Yuna's lessons, and the Legends tutorial package. `UsesShimuraTrainingReactions` and `TRAINING_WEAPON_KIND` suggest the game has a non-lethal sparring mode for a roster (wooden swords, training reactions) [guess]. That's worth one probe after the beta: it could give real non-lethal sparring partners. Strings only. No xrefs were followed. |
| Ishikawa's dojo | The tale starts there [web: Samurai Gamers] | No. It's a story location, and story NPCs are stamped. |

Sources [web]:
[Push Square, Iki archery challenges](https://pushsquare.com/guides/ghost-of-tsushima-all-iki-island-archery-challenge-locations),
[Fextralife, Archery Challenges](https://ghostoftsushima.wiki.fextralife.com/Archery+Challenges),
[Gamer Guides, archery challenges](https://gamerguides.com/ghost-of-tsushima-directors-cut/guide/iki-island-expansion/collectibles/archery-challenges),
[Samurai Gamers, The Sensei and the Student](https://samurai-gamers.com/ghost-of-tsushima/the-sensei-and-the-student-walkthrough/).

### The hard constraint: dummies need a living enemy within 300 m [static]

Every member the mod makes goes through the spawn system (`SpawnSystem.h`), into a roster the
game started. `enemies::MakeCopyNear` copies the roster entry of the nearest living melee
enemy of the game's within `kHostNearCm` (300 m) and adds the copy to that enemy's roster.
`MakeOfKind`, Ghost Host's clones and overrun's garrisons all have the same need. **No spawn
works without a host roster nearby.** So a yard in an empty spot has no dummies.

With overrun on (the default), Mongols are near almost everywhere. After the spirit start on
the shore, the census had nobody for 45 s, then 6 enemies at 23 to 35 m [live, tsushimavr.10.log
10:11:33]. The donors are there within a minute. But they are real enemies, and they come at
you: the yard has to calm them (task 2).

### Options

| | Where | For | Against |
|---|---|---|---|
| **A** | **Where you stand**, from the in-game VR menu (no load) | Works in any save, any act, with no story. No load and no teleport. Reuses the yard's Arm/posts as they are. Done in seconds. | Depends on a host within 300 m (almost always with overrun). The scenery is wherever you are. |
| B | The VR main menu's row: loads the newest save, then A there | Exists (VrMainMenu.h `Item::PracticeYard`, `VrMainMenuGame.cpp:621`) | Needs a save. A new player has none, so it stays greyed for them. |
| C | A fixed yard spot (for example by a Mongol camp near Komoda, or the shore `kShore` {60334, -266742, -453}), teleported to with `placejin::Request` and back to where you were | One known, nicer place, the same for everyone | PlaceJin has only moved Jin about 257 m on the shore (bouts 253 to 262) [live]. Moves of many km mean streaming, and that's untested. It needs a return place, a host there and a spot chosen in the headset. It's too risky for Friday. |
| D | A mod-owned yard save (VR-MAIN-MENU.md 4.4: a save placed at a quiet spot and lit Legends red) | Save-independent: the "dojo" of CYBERPUNK-PARITY-PLAN M5 and ARCHITECTURE.md | A second save, Steam Cloud, slot copying. Days of work. |

**Recommended: A, with B kept (renamed), and the shore as the first-run spot.** A new game's
spirit start puts you on the shore, enemies turn up within a minute, and the first-run hint
(task 6) says to open the menu and pick Training yard. C waits until after Friday. D waits
for the post-beta save work.

## 2. What: the design

### The pieces

1. **The way in:**
   - The in-game VR menu (menu button) gets a **"Training yard"** page through
     `ingamemenu::AddPage`, as the war table and Settings do. Its rows: *Start here* / *Leave
     the yard*, *Reset dummies*, *Sparring: on/off*, then one row per lesson with a tick when
     it's done. Picking a lesson makes it the current one.
   - The VR main menu row "Practice yard" becomes "Training yard", on by default (the
     ship-on rule, `features-on`). Its `main_menu.txt yard off` stays as the off switch.
2. **The place:** the existing posts: three dummies 5 m ahead, 35 degrees apart
   (`practiceyard::Posts`). There's one new **far post** at 15 m straight ahead for the bow,
   used only in the bow lesson. The yard's centre is where you stood. It ends when you're
   100 m away, when you pick Leave, or on a load (already in `Yard::Step`).
3. **The dummies:** real enemies, held passive (`Held`: attack and close-in orders become hold
   back). A fallen one is back in 4 s. *Reset dummies* releases all of them and makes them
   again.
4. **The sparring partner:** with *Sparring on* (the parry and block lessons turn it on by
   themselves), post 2's dummy is **not** held, so it attacks as a normal enemy. The other two
   stay passive. You can't die in the yard (see safety).
5. **Safety, while the yard runs:**
   - **No final death.** A lethal guard keeps your health at 1 or above, and tops it up after
     5 s without a hit. With `spirit.txt` final death on, a death in the yard would otherwise
     end the run.
   - **Calm:** the hold hook holds **every** melee attacker while the yard runs, except the
     sparring partner. Real Mongols that wander in stand and guard rather than attack.
   - The challenge gesture doesn't start a challenge, and `ForceNoticeUntil` isn't used.
   - **Ammo:** arrows, kunai and bombs aren't used up (the `infinite_arrows` "all" rule, for
     the yard only). The tester ran out of arrows.
6. **The coach (lessons and prompts):** one lesson at a time, in a fixed order, shown as a
   strip low in your view (`UpdateBanner`, the same strip as the item banner; an item banner
   wins for its few seconds). Each line has the lesson's name, the gesture (from
   `launcher/ControlsTable.h`'s `label` and `how`, so the wording is the guide's and the
   README's), and a count ("2 of 3"). When the count is reached: a short haptic, "Done", and
   the next lesson. The player-facing text says "you" and never "Jin", "he" or "his".
7. **First-run hint:** the first time a fresh mod save reaches play after the spirit start
   (or after 2 minutes of play in a save with no `yard_seen=1` in `tsushimavr_state.txt`),
   a `ShowAlert` says: "New to the onryō's hands? Press the menu button and pick Training
   yard." It's shown once, and the same state file as the guide's `guide_seen` keeps track.

### The lessons (order, what counts, the dummies needed)

The lessons that need no enemy come first, so the minute the donors take to arrive is spent
learning. The detector for each is an existing log site. Each gets one
`training::Note(Skill)` call next to it (task 3).

| # | Lesson | Prompt (what you see) | Counts when | Existing site [static] | Dummies? |
|---|---|---|---|---|---|
| 1 | Draw and sheathe | "Draw sword: grip the hilt and pull. Sheathe: slide the blade in and let go." | 2 draws + 2 sheathes | the draw and sheathe paths in `CameraProbe.cpp` ("draw:" lines) | no |
| 2 | Two hands | "Two hands: put your left grip on the hilt too." | 2 times | `CameraProbe.cpp:9941` "two-hand: ... at %.1f cm along the haft" | no |
| 3 | Drop and force pull | "Let go to drop the sword. Hold grip with your open hand toward it to pull it back." | 2 pulls | the force pull "PICKED UP" lines (`CameraProbe.cpp:8141`, `8803`, and the katana's) | no |
| 4 | Crouch | "Crouch: crouch for real, or tap the right stick in." | 2 crouches | `sneak::CrouchRead` going 0 to 1 | no |
| 5 | Breath and fists | "Ibuki: fists at your ribs, thumbs up. Raiken: fists at your ribs, thumbs on the rests." | 1 of each | `IbukiGame.cpp`, `RaikenGame.cpp` starts | no |
| 6 | Hand signs | "Jutsu: make the seal, then a sign." | 1 cast | `JutsuGame.cpp:367` "CAST" | no |
| 7 | Swing and hit | "Swing through a dummy. Thrust to stab." | 5 real hits on a dummy | RealHit's landed hit with the target `practiceyard::IsDummy` | yes, held |
| 8 | Tanto and Kage-Kubi | "Crouch, grip at your waist and pull: the tanto. Tanto in hand, tap the stick in." | 1 tanto draw + 1 Kage-Kubi | tanto draw; `KageKubiGame.cpp` over (killed) | yes, held |
| 9 | Bow | "Hold the bow up with your left hand. Pull the string back with your right and let go." | 3 releases + 1 hit on the far dummy | `HeadTracking.cpp:5925` "bow: release"; HitLog's damage hook with an arrow and a dummy | yes, far post |
| 10 | Gadgets | "Take a kunai or a bomb from your chest and throw it." | 2 throws | the gadget throw (`TorsoGadgets` / `GearGame.cpp`) | no (a dummy helps) |
| 11 | Block and parry | "Hold the blade across the attack to block. Swing into it just before it lands: parry." | 3 blocks + 1 perfect parry | `BlockHit.cpp` block and perfect lines | yes, sparring on |
| 12 | Spar | "Fight. The partner comes back when beaten." | 1 sparring partner beaten | the spawn system's Died note for post 2 | yes, sparring on |

A **Done** row is ticked in the menu page. The ticks are kept for the session only, which is
enough for Friday. Later: `yard_done=` in `tsushimavr_state.txt`.

The prompts' wording is a draft. The `how` texts in ControlsTable.h are the source, and their
labels are already short.

## 3. What each piece reuses

| Piece | Reuses |
|---|---|
| Place, dummies, respawn, end rules | `PracticeYard.h` (`Posts`, `Held`, `DummyArchetype`, `Yard` state machine, `practice_yard_selftest`), `PracticeYardGame.cpp` (the SetInstruction hold hook, `Spawn` via `enemies::MakeCopyNear`, `roommove::Lead`, `TakeNotes`, `Release`) |
| Spawning | `SpawnSystem.h` (caller `Yard` already exists; event callers aren't refused by the budget: `SpawnSystem.h:131`) |
| Menu entry | `ingamemenu::AddPage` (as `WarTableGame.cpp:189`), `VrMainMenu.h` `Item::PracticeYard` (rename only) |
| Prompts | `debugpanel::UpdateBanner` / `ShowBanner` (the item banner's strip), `ShowAlert` (the first-run hint), `controls::kControls` (`launcher/ControlsTable.h`: pure data, label and how) |
| Clips | The launcher's control clips (`docs/CONTROL-CLIPS.md`) stay in the launcher for Friday. The coach's line ends "(the launcher's Controls page has a clip)". Showing the GIFs in the headset needs a decoder on the XR layer, so it's later. |
| No final death | `jinbuffs::SetLethalGuard` (today a single slot, held by Genjutsu: it has to become a chain, task 2), `Spirit.h` final death |
| Ammo | `InfiniteArrows.h` (the "all" mode) via the hooks in `CameraProbe.cpp` |
| Calm | The yard's own SetInstruction hook (widened), `challenge` (a yard check at its start), `sneak::ForceNoticeUntil` (not called in the yard) |
| First-run hint | `tsushimavr_state.txt` (the guide's `guide_seen` / `played_s`, VrMenu.h FirstOpen), the spirit start's "gate is open" (`SpiritGame`) |
| Moving Jin (later, option C) | `placejin::Request` (PlaceJin.h), as the spirit start uses it |
| The old tutorials | `Tutorials.h` (the game's trainers completed, `off`) and `PromptStop.h` / `HudNotices.h` stay as they are. The yard never uses the game's own tutorial cards. |

## 4. The build: task list (each a few hours)

**Minimal yard (shippable): tasks 1 to 4, about 14 h.**

1. **The yard from the in-game menu (3 h).**
   - `practiceyard::Arm` from a new in-game page "Training yard" (`AddPage`), with rows
     Start/Leave, Reset dummies and Sparring.
   - `In::menuUp` also reads the in-game menu.
   - Leave ends it with `release`.
   - The main menu row is renamed "Training yard" and `yard` is on by default
     (`ShippedDefaults.h`, `MainMenu.h`).
   - **Install the hold hook at the mod's start**, not at the first yard: `MoreAttackers.cpp`
     checks the same 26 bytes at +0xA84280 (`MoreAttackers.cpp:1017`, `1031`), and a mid hook
     there changes them. Make one hook owner that both read from, or check the bytes before
     either patches.
   - Selftest: the new phase change (start without a load).
2. **Safety (4 h).**
   - Lethal guard chain in `JinBuffsGame` (a list, so Genjutsu and the yard both fit). The
     yard's guard keeps health ≥ 1 and refills after 5 s without a hit.
   - Final death skipped while the yard runs.
   - Hold every melee attacker while running, except the sparring partner's brain.
   - Challenge refused in the yard. Infinite ammo "all" while running.
   - Log every rule as it turns on and off.
3. **Lessons (4 to 5 h).**
   - A pure `TrainingYard.h`: the lessons table above, `Skill` enum, counts, current lesson,
     `Note(Skill, isDummyTarget)`, ticks; `training_yard_selftest`.
   - One-line `training::Note` calls at the 12 sites above (any thread: an atomic queue read
     on the game's tick).
4. **The coach on the HUD (3 h).**
   - The strip via `UpdateBanner` (lesson, gesture from ControlsTable, count), "Done" plus a
     haptic pulse, the next lesson.
   - The page's rows with ticks. Picking a lesson jumps to it.
   - All text in "you" wording. Checked by the selftest: no "Jin", "he", "his", "him".

**Then (to finish the gate): about 7 h.**

5. **Sparring and the far post (3 h).**
   - Post 2 isn't held while Sparring is on (the hook skips its brain).
   - A fourth post at 15 m for the bow lesson.
   - Reset dummies = Release + respawn.
   - The Spar lesson counts post 2's Died note.
6. **First-run hint (1 to 2 h).** `ShowAlert` once, after the spirit start's gate opens (or 2
   minutes of play with no `yard_seen=1`), saved in `tsushimavr_state.txt`.
7. **Headset run + docs (2 h).**
   - One bout through all 12 lessons on a fresh mod save from the shore.
   - `TEST-SHEET.md`, the README's controls line, `ARCHITECTURE-UML.md` (the new class),
     `CONTROLS.md` "Training yard".

**Waits until after Friday:**
- C: a fixed yard spot with a teleport there and back (placejin over km distances).
- D: a mod-owned yard save. The Legends red light and the Samurai look (VR-MAIN-MENU.md 4.1,
  4.4).
- Our own straw dummy and archery target meshes with a mod hit volume (RealHit "mod target").
- The clips shown in the headset beside each lesson.
- A probe of the game's own training mode (`UsesShimuraTrainingReactions`,
  `TRAINING_WEAPON_KIND`, `training_tags`) for real non-lethal sparring partners.
- Prompts that name the PSVR2 Sense controller's buttons (no thumb rest, no d-pad; PSVR2
  stays experimental). Lessons kept across sessions. Stations placed in space rather than in
  a sequence.

## 5. Risks and unknowns

- **The hold has never run** [live: always greyed]. If the waves aren't the only source of
  attacks, held dummies may still attack. That's logged as "ATTACKED anyway" (PracticeYard.h).
  With the lethal guard that's harmless.
- **Archers** are told through the arrow waves (`MoreAttackers` `SetArrowWave`), not through
  SetInstruction. A real archer near the yard may still shoot [guess]. The guard keeps you
  alive. Task 2 can also hold the arrow wave's order if the bout shows it's needed.
- **Donor wait:** no melee enemy within 300 m means no dummies. The log says so every 10 s.
  The coach shows "Sparring partners come when enemies are near", and lessons 1 to 6 don't
  need them.
- **A donor's roster in alarm** brings its real members as well. The calm rule holds them,
  but they still circle.
- **Spawn cap:** the yard's members count toward the one cap on the mod's members. In a big
  battle, a refusal is retried every 2 s (`kRetryMs`).
- **The lethal guard** is one slot today: two owners would overwrite each other. That's why
  task 2 makes it a chain.

## Done when

You can open the menu anywhere with enemies near, pick Training yard, get three dummies, go
through the 12 lessons with a line telling you what to do, spar without dying, and leave with
the world as it was.
