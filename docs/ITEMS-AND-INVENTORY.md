# Items and inventory in VR: the new-item hang, the game's item model, our own system (research, 2026-12-09)

Branch `research/items-ui`. Bouts 249 and 250 (2026-12-09, a new game in the headset). The
owner: "it's giving Jin items ... we need to handle that in VR, because that's going to happen
more when we start picking up loot", and later: "Rework it so the UI doesn't pause the screen
when you get a new item, and we incorporate it into our VR HUD."

Confidence tags as in the other notes: **[live]** seen in a log, **[static]** read in the pinned
exe (v1053.9.1110.1020, pefile + capstone on a copy), **[data]** read from the player's own
unpacked packages (ids and names only; nothing of the game's is in the repo), **[guess]**.

Files: `src/game/PromptStop.h` (pure, `prompt_stop_selftest`), `src/game/PromptStopGame.cpp`,
the call in `src/game/CutsceneSkipGame.cpp`, `docs/items-catalogue.csv`.

## Short answer

- **What hung:** on the beach ride, right after the archer shoots the horse, the game granted
  gear (bout 249: the Traveler's Attire upgrade 0 and a batch of trainers at once; then the
  Director's Cut bonus set: `cosmetic_sword_kit_dd`, `t_adachi_armor`, `t_hachiman_charm`,
  `cosmetic_mask_06`, `cosmetic_saddle_horse_07`) and showed **new-item cards that stop the
  game's time** until confirmed [live]. Jin says `c_gearvolume_new_armor_dye-01/-02`.
- **The stop is a script's time dilation at 0**, on the game's list at `+0x34ED968`, which the
  clock multiplies into **slot 22 every frame** [static, high]. The mod's old tutorial unfreeze
  wrote slot 22 back to 1: that lasts one frame, so the time only flickered (the
  `put back to 1` lines every ~1.3 s) and the card stayed.
- **What closes the card: A** [live, bout 250]: both stops ended right after runs of the owner's
  A presses (14:50:59.9 and 14:51:10.3). In bout 249 the owner reached for START (the pause
  menu), B, LB and the swing; the few A presses came in the flicker. The card was not readable in
  VR: in play the HUD is split onto quads and, in a fight, kept out of the eyes
  (`world ui: a FIGHT ... without the UI`), and the floating screen opens only for cutscenes and
  menus.
- **Phase 1, built (`prompt_stop.txt`, on with no file):** a prompt's stop in play is detected on
  the list (the world's entry, factor under 0.01, lasting 1 s or more). The mod presses **A** for
  the card (6 times, 0.4 s apart, from 0.6 s), and if the stop still stands it is **taken off the
  list** with the game's own remove: the game's time runs on in every case. The slot-22 write is
  gone. A **hook for the story stamp**: `promptstop::ClosedSoFar()` (count and tick of prompt stops
  over) is "the prologue's gear grant happened".
- **The item model:** one inventory object (`+0x1CF52B0`, saved whole) with banked craft counts
  (ammo, gadgets, resources), the gear records per gear kind (`GEARK`, 336: armour, helmets,
  masks, charms, swords, kits, bows) with an acquired flag, tier and dye, and the Legends augment
  list. Grants come from task data (`GIVE_GEAR_ON_COMPLETE`, `GRANT_GEAR`, `UNLOCK_ITEM_ON_*`,
  `ITEM_REWARDS`, `COSMETIC_REWARDS`), pickups and shops; the first of a kind runs a trainer
  (`t_train_*`) whose card is the modal.
- **Our system:** phase 1 no pause (built); phase 2 a non-blocking VR toast per granted item in
  our HUD; phase 3 a VR inventory panel on the VR main menu's panel and laser, plus physical
  pickups and wear-by-gesture (the gear slice already has them for mod-owned loot).

## 1. The hang

### 1.1 What the logs show [live]

Bout 249 (`tsushimavr.log`, `story_probe_3.log`; the probe's clock is 0 at 14:31:44.95):

| Time | What |
|---|---|
| 14:34:44.9 | the held-A skip ends (50x, 20 s); the ride; `IntroSkirmisher`s |
| 14:34:53.55 | voice `c_gearvolume_new_armor_dye-01~hero` loaded |
| 14:34:53.9 | the story probe: **5557 tasks changed at once** (snapshot `story_tasks_26.csv`): among them `guptask_traveler_upgrade_00` complete (the Traveler's Attire), `t_train_traveller_armor`, `t_train_charm_acquired`, `t_train_items_page_unlocked`, `t_train_loadouts`, `t_train_first_item_*`, `t_train_saddlebag`, `t_train_quest_log`, `t_train_windicator_selector` active, `t_dye_shop` available |
| 14:34:53.97 | the game's time scale 0 (`slow motion: ... 0.00`), after a ramp (0.90, 0.81) |
| 14:34:54.1 .. 14:34:59.2 | `tutorial: ... slot 22 = 0 ... put back to 1` five times; `freeze:` starts and ends in turn |
| 14:34:59.86 | START: the pause menu (menu camera `+0xA38D31`); LB through its tabs |
| 14:35:09.15 | (in the menu) `t_train_quest_log` complete; the bonus set complete: `cosmetic_sword_kit_dd`, `t_adachi_armor`, `t_hachiman_charm`, `cosmetic_mask_06`, `cosmetic_saddle_horse_07`; `t_train_wind_01`, `t_train_talent_excess` active |
| 14:35:10.85 | voice `c_gearvolume_new_armor_dye-02~hero` |
| 14:35:11.1 | `t_train_windicator_selector` complete (the map tab's wind selector) |
| 14:35:11.6 | back in play; 14:35:12.06 the stop again |
| 14:35:14.18 | START again: the pause menu for 70 s ("nothing moved"), B x3 closes it |
| 14:36:24.7 .. | the stop again; A, Y, B, X, LB pressed together in the flicker; START at 14:36:30 |

Bout 250 (the menu hand-off working): stops from 14:50:50.3 (a ramp 0.81, then 0) to 14:50:59.9,
ending after the owner's A presses at 14:50:58.1 .. 59.9; a second batch 14:51:07.6 to 14:51:10.3,
ending after A at 14:51:09.7 .. 10.7. `story_probe_4.log`: the two dye voice lines, 3 s apart.

The names come from the package's task table (`game.sprig.xpps`, the method of STORY-STAMP.md).
Why 5557 tasks changed at once at the ride is not settled here (the new game's own set-up of the
open world's tasks, or the skip's 50x run through the scripts) [open; for the story agent].

### 1.2 Which UI

- The screens are an enum (`+0x17BB800`, 88 names) [static]. Those that fit: **`RewardCelebration`
  (83)**, **`ToolUnlockFullscreen` (85)**, `ConfirmationPopup` (82), `ItemsPage` (32),
  `GearUpgrades` (33), `SaveNotification` (29). No native code reads the names, so which one the
  cards are is not static [guess: the new-item and new-tool cards are `RewardCelebration` and
  `ToolUnlockFullscreen`, driven by the trainer scripts].
- The cards come with the trainers: the script natives `REQUEST_TRAINER`, `TRY_RUN_TRAINER`,
  `SET_PENDING_TRAINER`, the properties `RUN_TRAINER_ON_AVAILABLE`, `TRAINER_KIND`,
  `TUTORIAL_TEXT`, `UI_PROMPT`, `PAUSE_WITH_DIALOG`, `KEEP_PROMPT_TRIGGERED_AFTER_USED`,
  `ON_TRAINING_COMPLETE` and the event `RunCustomTrainer` [static, names from the registrar;
  the natives' code is at `+0xAE0000..+0xAF5000`].
- **Its button: A** [live, above]. It may take more than one A (a card per item of a batch, or a
  minimum time on screen) [guess]. View/Back (the touchpad) is never sent by the mod
  (CONTROLS.md); no evidence that these cards need it.

### 1.3 The time stop [static, high]

- `SetTimeScaleSlot(clock, slot, scale)` `+0x56F440` has 25 callers; **slot 0x16 (22) is written
  once, at `+0x56EFE7`, in the clock's per-frame update**, with the product of the chain at the
  time-dilation list `+0x34ED968` (`+0x9A9210`).
- The list (MUSHIN.md has the per-character side): `+0` the world's chain (next `+0x20`), `+8`
  all entries (next `+0x28`). An entry: `+0` entity (0: the world), `+8` start (the 1440/s
  clock), `+0xC` id, `+0x10` factor, `+0x14` ramp in, `+0x18` hold, `+0x1C` ramp out (s). The
  value ramps 1 -> factor -> 1 (`+0x9A9160`); `+0x9A9630` drops expired ones each frame.
- The world's entries are added by `+0x9A8FC0` from only three places: the perfect parry
  (`+0x6B00BC`, a tuning row, about 0.1; its climb back `+0x6AFEDF`, 0.25 s), the bow's aim slow
  motion (`+0x677071`, `{0.1, 0, 0, 1}` at `+0x113EA50`) and **a script native** (thunk
  `+0xD12390` -> `+0x98C480`, four floats from the script; named by hash in the table at
  `+0x1997D50`; its neighbours: exists `+0xD126D0`, end `+0xD12690`, remove `+0xD125C0`). So a
  world's entry at 0 that lasts is a script's: the card.
- `+0x9A9580(list, id)` removes an entry (nothing for an unknown id): the script's own later end
  or remove of that id is then nothing too.
- So writing slot 22 cannot work; taking the entry away, or answering the card, does.

### 1.4 Why VR did not let it close

1. The card was not readable: in play the HUD is on quads, in a fight out of the eyes; the
   floating screen is for cutscenes and menus only.
2. The mod's unfreeze flickered the time (one frame every ~0.3 s), and `FreezePrompt` (the
   bout-174 pass-through of X, Y, LB, LT and the swing as X) turned on and off with it.
3. Nothing told the player that A is the confirm; START opened the pause menu, which pauses on
   its own (slot 9) and does not answer the card.

## 2. The game's item model

### 2.1 Where things are [static unless marked]

| What | Where | Notes |
|---|---|---|
| The inventory | `+0x1CF52B0`, ~0x91330 bytes, saved whole | every setter marks the save changed (LEGENDS-GEAR.md 2.1) |
| Craft counts (arrows, darts, bombs, kunai, resources, supplies) | three banks by the mode byte `+0x1D865F8` (`+0xC50`, `+0x2F40`, `+0x4AE0`), count `kind*4 + 8` | getter `+0x8E3B80`, setter `+0x52C970`, adjust `+0x8E26C0` (pickups `+0xAA7D7B`, buys, rewards); GadgetCounts.h |
| Jin's most per craft kind | hero `+0x40D8 + kind*4` | 0: not his yet |
| Gear (armour, helmets, masks, charms, swords, kits, bows, saddle) | the gear manager `+0x34D9050` (336 `GEARK`, an instance has tier `+0x130`, dye `+0x138`), the inventory's cosmetic per kind `+0xE70+0x710+8*kind` | ARMOUR.md 2; display path `+0x590520` (never the inventory) |
| Legends augments | inventory `+0x2D50` / `+0x2D58`, 0x50 each; "new" flag `inv + 0x2CD8 + kind` (`HAS_NEW_AUGMENT`) | LEGENDS-GEAR.md 2.2 |
| Mod-owned loot | `tsushimavr_gear.json` (Gear.h) | Legends gear and armour as loot, built |
| Item state as tasks | `cosmetic_*`, `guptask_<set>_upgrade_NN`, `huptask_*`, `t_train_*`, `t_*_armor`, `t_*_charm` | the task graph (STORY-STAMP.md) |

### 2.2 How items are granted

- **By task data** (properties, no code of their own): `GIVE_GEAR_ON_AVAILABLE/COMPLETE`,
  `GRANT_GEAR`, `UNLOCK_ITEM_ON_AVAILABLE/COMPLETE`, `ITEM_REWARDS`, `ITEM_REWARD_KIND`,
  `COSMETIC_REWARDS`, `GEAR_KIND_REWARDS`, `STANCE_REWARD`, `HERO_ABILITY_REWARDS`,
  `ADJUST_INVENTORY_MAX_ON_COMPLETE`, `ENABLE_GEAR_SLOT_ON_COMPLETE`,
  `HERO_UPGRADE_POINTS_ON_COMPLETE`, `XP_REWARD`, `RUN_TRAINER_ON_AVAILABLE` [static, registrar
  names]. A grant is a task completing: the bonus set is five task completions in one second.
- **By script natives:** `SET_CRAFT_ITEM_COUNT`, `ADJUST_CRAFT_ITEM_COUNT` (`+0xCEB160` ->
  `+0x8F6F70`), `FILL_ITEM_INVENTORY`, `ENSURE_GEAR_EQUIPPED`, `ENSURE_COSMETIC_EQUIPPED`,
  `SET_GEAR_ACQUIRED`, `TRY_UNLOCK_SKIN`, `COLLECT`, `REWARDS`, `TRY_REDEEM_REWARD_BY_TIER`
  [static; the descriptor's function may belong to the name before it, RE-NOTES.md].
- **By pickups and loot:** `CLootTable`, `DROP_LOOT`, `ADD_LOOT_ITEM`, body loot into the adjust
  (LEGENDS-GEAR.md 2.4); world pickups through the game's interact (HandInteract.h).
- **The notice:** the first of a kind runs its trainer (`t_train_*`: 108 rows), whose card stops
  the time (1.3). Later ones (supplies, resources) are the HUD's own non-modal notices
  [guess, as on PS4]. `REGISTER_MESSAGE_NOTIFICATION` / `CUSTOM_MESSAGE_NOTIFICATION_KINDS` and
  the event `OnIsNewChanged` are the "new" badges [static, names].

### 2.3 The game's own UI

The pause menu (START, menu camera `+0xA38D31`) has the tabs Map, Journal, **Gear**,
Techniques, Collections, Rewards (MAIN-MENU.md); `GameMenu` 31, `ItemsPage` 32, `GearUpgrades` 33.
Gadgets and arrows are picked on the D-pad wheels (`ToolSelect`, `ArrowHudSelect`,
`BowHudSelect`, `QuickFire`). In VR the menu is on the floating screen and works with the pad's
buttons; visiting the Journal and Map tabs completes their trainers (`t_train_quest_log`,
`t_train_windicator_selector`) [live].

## 3. Per item: `docs/items-catalogue.csv`

One row per kind of item, grouped by category: the game's ids or names, where it is kept, how it
is granted, the game's UI, what VR does now and the plan (toast, physical pickup, wear by
gesture, panel), and the phase. The gear kinds one by one are `docs/armour-catalogue.csv`.

## 4. Our VR item system

### 4.1 Rules

- **Nothing pauses for an item.** The game's cards are answered (A) or their stop taken away
  (phase 1); later our toast replaces them.
- **The game's inventory and save stay the truth** for the game's items: the mod reads them and
  shows them, and changes them only through the game's own menu actions or setters already proven
  (the display path for looks; never a raw write to the save blob). Mod-owned loot stays in
  `tsushimavr_gear.json` (Gear.h).
- **Off by a word, logged, guarded by byte checks**, as the rest of the mod.

### 4.2 Grant interception (phase 2 input)

What a toast needs is *which item*. Three sources, cheapest first:

1. **The task graph** (the story probe's reader, already in the mod): a `cosmetic_*`,
   `guptask_*_upgrade_00`, `t_*_armor`, `t_*_charm` or `huptask_*` row going to complete is a
   grant. The names are needed: a hash of the task's name (the `+0x4E0870` hash, as LegendsLooks.h)
   matched against a short list of our own (no game file shipped, as STORY-STAMP.md).
2. **Gear records:** the acquired flags and tiers per `GEARK`, diffed once a second (the gear
   manager is read already by `armour_probe`); the kind's exe name gives the toast's text.
3. **Craft counts:** the banks, diffed (supplies, resources, arrows): merged "+N" toasts.

A grant seen by 1 or 2 is queued; its trainer card (if any) is answered by phase 1.

### 4.3 The VR toast (phase 2)

- A small card in the HUD layer (`xr/HudLayer.cpp`, the floating UI's quad drawing), low in the
  view, one at a time, 2.5 s each, a queue of at most 6 (merged "+N" for counts), a soft haptic.
- Text: the kind's name (`ChestTraveler` -> "Traveler's Attire" from a short table of our own, else
  the exe's name), the category icon, "in your inventory".
- Never takes input. A long press on the left menu button within the toast's time opens the
  inventory panel (phase 3) on that item.

### 4.4 The VR inventory panel (phase 3)

- The VR main menu's panel and laser (`src/game/VrMainMenuPanel.h`, `render/VrMenuPanel.cpp`,
  `xr/MenuPanelLayer.cpp`) as a wrist or chest panel in play: tabs Armour, Headgear, Charms, Kits,
  Gadgets, Satchel (mod loot).
- Lists come from the reads in 4.2; equipping a game item asks the game: first by its own menu
  (the floating screen, pad buttons, as today), later by a proven setter (`+0x8DDD00` equip) only
  in the VR menu's own save, as ARMOUR.md advises.
- Physical: armour and masks worn by gesture (Gear.h armour, HEADWEAR.md), gadgets refilled by
  touching pouches, mod loot picked up by hand (built).

### 4.5 Saves

The game's items: nothing of ours written. Mod loot: `tsushimavr_gear.json` (versioned, temp file
and rename). The toast queue and "seen" set: memory only, rebuilt from the game's state on a load
(a load clears the dilation list too, `+0x9A9320`).

### 4.6 Phases

| Phase | What | State |
|---|---|---|
| 1 | No pause on a grant: A for the card, then take the stop off the list; the slot-22 write gone; the story stamp's hook | **built** (`prompt_stop.txt`), shipped on in 0.2 (on with no file); it ran in the spirit-start headset bouts (bout 262: it lifted a tutorial card's pause, see 5) |
| 2 | VR toasts from the task graph and gear records (4.2, 4.3); the card answered underneath | design |
| 3 | VR inventory panel, equip through the game's menu, physical pickups for game loot | design |

## 5. Phase 1 as built

- `PromptStop.h` (pure): `IsPromptStop` (the world's, factor < 0.01, ramp in + hold + ramp out
  >= 1 s, no NaN), `Watch` (per id: settle and taps count in play only; out of play the clocks
  start again; once per id; reports ids gone), `Parse` (`confirm` default, `release`, `probe`,
  `off`; `#` comments).
- `PromptStopGame.cpp`: checks 28 bytes of the clock's read of the list (`+0x56EFD0`) and the
  remove's first 16 (`+0x9A9580`, as Mushin.cpp); walks the world's chain (at most 32, SEH);
  presses A with `input::PressA()` (120 ms, any thread); takes an entry away with the game's
  remove on the game's thread (NoteImage), SEH-guarded.
- `CutsceneSkipGame.cpp` NoteImage: calls it every image (play = the gameplay camera, no menu, no
  scripted camera; not with `keep_tutorial_freeze.txt`); while it answers, the old loop leaves
  slot 22 alone (other slots as before).
- Log: `prompt stop: ... found`, `prompt stop: confirm (prompt_stop.txt...)`,
  `... A pressed for the card's confirm (n of 6 ...)`, `... taken away ...`,
  `... N prompt stop(s) over ...`.
- **The hook:** `promptstop::ClosedSoFar()` `{count, lastTick}`. The story stamp
  (`StoryStampGame.cpp`) can watch `count` rise in a new game's prologue (the beach ride's two
  batches) and then fade to black and move Jin (`placejin::Request` on `feat/place-jin`). A fade
  of the mod's exists for the eyes (`g_cutsceneFadeWanted` and the black quad in
  `xr/HeadTracking.cpp`, the seamless boot's black in `SeamlessBoot.h`); none is exposed as a
  call yet: the stamp's agent should add one there. **Since built:** the spirit start does not
  use this hook (a tutorial card could fire it); its trigger is the dismount, and its fade is
  `src/xr/Fade.h` (`fade::ToBlack` / `FromBlack`; [STORY-STAMP.md](STORY-STAMP.md)).
- **Bout 262 (2026-12-09):** after the spirit start's fade a tutorial card stopped time;
  prompt_stop lifted the pause, but the card's lock on Jin's moves stayed (no sword, no
  movement) because the tutorials pass came 0.7 s later. The fix is on the tutorials' side: the
  spirit start runs the tutorials pass under the black (`tutorials::PassNow`), so the trainers
  are complete before a card can show (`tutorials.txt` `off`, shipped; it acts only once the
  prologue's missions are all Complete).
- Risks: an A in a stop that is not a card (a tutorial that wants an attack) does nothing in a
  stopped world [guess], and after 3 s the stop is taken away anyway (the owner's bout-177 rule:
  the fight goes on). A perfect-parry tuning row at 0 (data, not seen) would be taken away after
  3 s. `prompt_stop.txt release` skips the A; `probe` logs only; `off` is the old behaviour.

### Headset check

New game, held-A skips allowed, to the ride where the horse is shot:

1. Expect `prompt stop: ... A pressed for the card's confirm (1 of 6 ...)` and then `... prompt
   stop(s) over`; the time must not stop for more than about a second per card, twice.
2. No `tutorial: ... slot 22 ... put back to 1` lines any more.
3. If a card stays on the HUD after `taken away`, note what it asked (the log has the dilation).

## 5.1 The progression cards (progression.txt, 2026-12-09, bout 266)

**What happened.** After the spirit start the owner could not move: screen 85
ToolUnlockFullscreen came up "SHOWN, active, menu ACTIVE, options pause, takes input" and held the
game paused (Pause(game, 4), not a time dilation, so prompt_stop.txt never saw it) for two
minutes. The mod did not count it as a menu, so there was no floating screen and the player's
buttons never reached the game. The cards came from the story stamp's 17 gifts (stances,
techniques, tools) and from the play's own unlocks. The owner asked for experience, levelling
and the skill menu to be stamped out, and for everything else from the flat game too.

**What is built (Progression.h, GameMenuGame.cpp).** One rule for every card screen: 83
RewardCelebration, 85 ToolUnlockFullscreen, 86 UpsellNotification, 87 LegendsInvite, and 56
HeroUpgrades when the game puts it up on its own (not as the game menu's Techniques tab). With
`progression.txt` `off` (the default, and the same with no file), a pausing card gets A for its
confirm (5 times, 0.4 s apart). If it is still up, the game's own Hide (+0x6F9220) is called,
then its menu's SetActive(menu, 0) (+0x7D7D10, which unpauses), up to 4 times. A card that does
not pause is only hidden, at 1.5 s. 56 never gets A, because A would buy a technique. While a
pausing card is up it counts as a game menu (GameMenu.h MenuScreenUp), so the floating screen
shows it and the player's buttons go to the game. `on` leaves the game's own cards; `probe`
only logs them. The story stamp's gifts are off by default for 0.2 (`gifts` in story.txt asks
for them).

**The gain itself (found 2026-12-10, untested):** the one experience writer `+0x519030` is hooked and
stopped with `off` or `noxp` (docs/RE-NOTES.md "Experience and technique points"). The earlier plan, before it was
found: the XP and Legend rank were not found in the exe yet. The
way in: the HUD's XP / rank bar is a HUD screen, so watch which task or native fills it when an
enemy dies (story.txt `probe` shows the task rows that complete; a level-up is a `huptask_*` /
legend-rank row). Then either hook the native that adds XP and zero it for Jin, or complete the
level-up's technique-point grant early so its card never shows. Until then the cards are closed
as they come, and the technique points pile up unspent (harmless).

**Still from the flat game, not covered yet (for tomorrow):**
- the HUD toasts that do not pause: the XP / Legend rank bar, "technique point earned", the
  collectible pickups' corner toasts, the mission and tale titles (HUD screens 2..28: they do not
  stop play, so they are left alone);
- the mythic tales' reward cutscenes and the shrine / hot spring / haiku / bamboo-strike
  sequences (scripted cameras and their own screens 55, 73, 76: not cards);
- the stance-switch tutorial trainers and the "new stance" time stops (tutorials.txt and
  prompt_stop.txt handle the ones seen so far);
- the vendors', the smith's and the armourer's menus (59..62, 33) when the player walks up and
  presses the prompt: menus, not pop-ups;
- the game's own stance wheel and tool wheel (25 ToolSelect, StanceSelect: HUD wheels on a held
  button).

## 5.2 New items without a stop (item_banner.txt, 2026-12-10)

**What happened** (tsushimavr.log, 13:18:47): a new item's trainer stopped the world's time
(dilation 1, factor 0, an endless hold); the mod pressed A six times over 2.4 s with the time
stopped, then took the stop away, and the card stayed on its HUD quad for 13 s ("hud: a card held
on its own quad" .. "a card gone (held time over)"). The owner: no freeze, no pause, no
full-screen card; a small banner at the lower left instead.

**What is built** (`ItemBanner.h`, `ItemBannerGame.cpp`; item_banner.txt, shipped `on`, untested
in the headset). The phase-2 toast of 4.3, at its simplest:

- A script's time stop in play is taken away at 100 ms (`kStopReleaseMs`), with no A
  (PromptStopGame.cpp asks `PromptStop.h` Release with that time; `prompt_stop.txt probe` still
  only logs).
- 83 RewardCelebration and 85 ToolUnlockFullscreen get no A and are closed at 150 ms with the
  game's Hide, then SetActive(0) (the unpause), retried every 200 ms (`Progression.h` `quick`;
  only while progression.txt is `off`).
- The HUD's card (`HudLayer.cpp`'s card quad) that comes within 3 s of one of those is left off
  the headset until it goes; the eyes already leave the card's region out while it is held.
- A banner, "Got: new item" / "Got: new tool", for 4 s at 20 deg left and 30 deg down: a strip
  under the debug panel's rows in its swapchain, on a quad of its own (`DebugPanelLayer.h`
  ShowBanner / BannerLayer), so the panel is untouched and it shows with the panel off too.
- A stop with no card (a fight's tutorial prompt) gets no banner; its stop goes all the same.

**The name.** Nothing in the mod reads the card's text or the granted item yet (4.2 and question
1 below), so the banner says a generic name. `itembanner::Show(name)` takes a real one; the
Legends-style equipment system that replaces the default items is meant to call it.

**Headset check:** the beach ride's gear grant (or any new item): no freeze; the log has
`itembanner: a script's time stop (dilation N) taken away at once`, then `itembanner: the HUD's
card kept off the headset` and `itembanner: "Got: new item" shown as a banner`. Look for: the card
not seen at all, the banner at the lower left, and whether the trainer's card ever goes (`the
kept-off HUD card went`) without its A.

## 5.3 The game's grants blocked at the source (items.txt, 2026-12-11)

**What happened.** In today's intro the items still came: the mod only hid them (item_banner.txt
took the time stop away and showed a banner; prompt_stop.txt pressed A). The owner: "maybe we get
rid of all items, like that system that gives you items, maybe we completely block it and let's
make our own."

**The grant path** [static, build v1053.9.1110.1020; pefile and capstone on the player's own exe]:

- A task changing state runs its properties in one pass, `+0x6C8B90(graph, task, old state, new
  state, flag)`: a switch over the property kinds (`GIVE_GEAR_ON_*`, `GRANT_GEAR`, equip, tier,
  trophies ...). The gear case (`+0x6C9E21`) reads the property's `{kind +4, state +8}` and, when
  the task crosses that state upwards, calls **SetGearAcquired `+0x52D5D0(inventory +0x1CF52B0,
  kind, 1, flag)`** (back down: 0).
- `+0x52D5D0` picks the bank (`+0x59A960`: story `+0xE70`, Legends `+0x3160`), **compares the
  acquired byte `bank + 0x64 + kind` with the new value and returns when equal**; otherwise it
  writes the byte, marks the save changed (`or [inv+0x91324], 2`) and posts the game's event
  0x23A `{kind, value, flag}` (`+0x4E5580`, 0x47): the "new gear" notice. Its only caller is
  `+0x6C9E56`. The neighbours on the same pass: `+0x52D770` (the equipped kind per slot) and
  `+0x52D8C0` (a per-kind int at `+0xE70 + 0x16D0`, set to 0 here), `+0x7C8830` the trophies.

**Where it is blocked.** A mid hook at `+0x52D5D0`'s entry (the first 43 bytes checked; another
build is not hooked, and logged). For a grant (value 1) of a kind that neither bank owns yet and
that the mode blocks, r8b is set to 0: the function's own compare finds the byte already 0 and
returns. No byte, no save change, no event. **The task itself completes as before**: the property
pass goes on to the task's other properties and the graph's rules, so no quest script waits on a
grant (scripts wait on task states, not on the inventory). A script that later asks
`IS_GEAR_ACQUIRED` gets false, as for a player who never found it.

- `items.txt` `grants block` (the default, and with no file): helmets and masks (kinds 0..160),
  charms (161..269), armour (270..291), the saddle and horse armour (333, 334). Weapons
  (swords, scabbards, the tanto, bows: 292..312), tools (313..317), abilities (318..332) and the
  saddlebag stay the game's: Jin keeps his katana and bow whatever the story's tasks say.
  `blockall` every kind; `allow` the game's own; `probe` logs only.
- A take-away (value 0) and a kind already owned always pass. The mod's own call passes inside an
  `itemgrants::OwnGrant` scope (thread-local). The mod's loot does not use it today: Legends
  gear, the enemy katanas and the gadget pouches live in `tsushimavr_gear.json` (Gear.h), picked
  up and placed on the body by the mod and shown through the display path (`+0x590520`), never
  the game's inventory, so the block does not touch them.
- **Log:** `items: the game's gear grant hooked (SetGearAcquired +0x52D5D0)`, `items: grants
  block (items.txt ...)`, then one line per grant: `items: the game's grant of ChestTraveler
  (gear kind 281, armour) blocked (a task's gear grant +0x6C9E5B, flag 0): not in the inventory,
  no notice; N blocked so far`, or `... passed (a weapon, tool or ability stays the game's ...)`.

**Not covered (the fallback stays):** the dyes (`cosmetic_*` tasks: another property), the tier
upgrades (`guptask_*_upgrade_NN`), the craft counts (arrows, supplies: the adjust `+0x8E26C0`,
left alone because the bow and the gadgets need them), the script natives' own writes, and the
trainers (`t_train_*`, `RUN_TRAINER_ON_AVAILABLE`): a trainer's card can still stop time. Those go
through item_banner.txt and prompt_stop.txt as before, and the banner's log now says
`itembanner: slipped past the item block (items.txt hooked; N of the game's grants blocked so
far, the last gear kind K)`.

**Headset check:** a new game to the beach ride. Expect `items: ... blocked` lines at the gear
grant (the Traveler's Attire, the Director's Cut set's charm and armour), no "new gear" card for
them, Jin still with his katana; the gear menu (START, Gear) shows none of the blocked pieces.
Any `itembanner: slipped past` line names what still came.

## 5.4 The game's notices stamped out at the source (items.txt `notices`, 2026-12-11)

**What still came.** The live log of 2026-12-11 15:10:27 (a loaded save, the build with 5.3's
block): `itembanner: a script's time stop (dilation 1) taken away at once`, then `"Got: new item"
shown as a banner` and `slipped past the item block (... 0 of the game's grants blocked so far)`.
No `SetGearAcquired` call at all in the session; in the same frame the half bow's arrows went 0 ->
5 and Resolve 3 -> 4. So the card was not a gear grant: it was a HUD message a script queued
(most likely `AmmoUnlocked` or a `Tutorial`), which 5.3's hook never sees.

**The path** [static, build v1053.9.1110.1020; pefile and capstone on the player's own exe]:

- Every HUD message is one of 83 kinds (the exe's names at `+0x17BC2A0`; `HudNotices.h` has them).
  A message is made by `CreateMessage +0x6E6490(kind, layout hash, data, arg)` (or a script's own
  object) and shown by **ENQUEUE `+0x6E5EF0(message, kind)`**: it stores the kind (`+0x30`), finds
  the letterbox with `+0x6EFAC0` (the message's override `+0x54`, else the kind's row in the UI
  manager `+0x348F7E0 + 0x598 + kind*0x18`; past 0x13 is none) and, when there is one, inserts the
  message with `+0x6E6000` at `+0x6E5FEA`, **that function's only caller**.
- A kind with no letterbox is the game's own case: `test rax, rax; je +0x6E5FEF` skips the
  insert, the message lives on and is simply not shown. Kind 42's row (GameMenuGame.cpp) already
  used this.

**Where it is stamped.** A mid hook at `+0x6E5FE4` (just before the insert; the 21 bytes from
`+0x6E5FDA` checked, another build is not hooked and logged). For a stamped kind it resumes at
`+0x6E5FEF`, the game's own "no letterbox" way: no card on the HUD, nothing queued, the script
that made it goes on as for a kind the HUD does not show. There is no letterbox race after a load
(the row approach re-checks once a second; this sees every insert).

- `notices stamp` (the default, and with no file) stamps: items `GearReceived` 1,
  `QuestItemReceived` 4, `GearCosmeticAcquired` 45 (dyes), `GiftNew` 46, `GiftAvailable` 47;
  unlocks `AmmoUnlocked` 2, `CharmSlotUnlocked` 3, `TalentAwarded` 5 (techniques),
  `GhostToolUnlockReminder` 42, `GearUpgradeAvailable` 44; tutorials `OmiTraining` 17,
  `MenuTutorial` 32, `Tutorial` 54, `Reminder` 55, `ContextualTip` 56. The pick-up tickers
  (`Loot*`), objectives, prompts, dialogue and the story's titles stay. `stamp <kind>` / `show
  <kind>` (number or name) change the set (`show 42` with game_menu.txt's `keep_notice`);
  `notices keep` the game's own; `notices probe` logs only.
- A script's time stop that comes within 3 s of a stamped notice is taken away at once with no A
  (PromptStopGame.cpp), item_banner.txt or not.
- The banner (item_banner.txt) is now only for the mod's own loot (`itembanner::Show`); a game
  item's card that still comes is kept off the headset with no "Got: new item" (`game` brings the
  generic banner back).
- **Log:** `hud notice: the HUD's message insert hooked (+0x6E5FE4 ...)`, `hud notice: notices
  stamp (items.txt): ...; 15 kind(s): ...`, then the first 6 of each kind: `hud notice: kind 2
  AmmoUnlocked (unlock) into letterbox 19 Trainer: STAMPED OUT at the source (...; N stamped so
  far); message ..., layout ...; from +0x6DA019 (+0x0) [stack ...]` or `... shown (the game's)`.
  The `from` and `stack` addresses name the script native or the HUD code that queued it. A card
  that still slips past logs `itembanner: slipped past ... the HUD's last message kind K NAME`.

**Still not blocked (the inventory side):** the dyes' and tier upgrades' own writes, the craft
counts (arrows, supplies: the bow and gadgets need them) and abilities stay the game's; only their
notices are stamped. The item's name is not read (the message's data object `+0x40` holds it by
key; not mapped yet).

**Headset check:** load the 15:10 save (or a new game to the shore) and play to the bow. Expect
`hud notice: kind N ... STAMPED OUT` at the moment the card used to come, no card, no time stop,
no banner. Any `hud notice: kind ... shown (the game's)` line for a card still seen names the kind
to add with `stamp <kind>`.

## 6. Open questions

1. Which screen draws the cards (`RewardCelebration` or the trainer's prompt): a UI probe of the
   screen enum's live object would name it, and give the item's name for the toast.
2. Whether one A per card is enough once the time does not flicker (the taps cover up to 6).
3. The 5557-task change at the ride (1.1).
4. The hash names of the dilation natives (`+0x1997D50` table): not needed.

## Sources

Static: the pinned exe (copy in a scratch folder), the registrar replay for native names (as
CUTSCENE-SKIP.md), the hashed native table. Data: the package's task table (as STORY-STAMP.md),
ids and names only. Live: `tsushimavr.log`, `story_probe_3.log`, `story_probe_4.log`,
`story_tasks_25.csv`, `story_tasks_26.csv` (bouts 249 and 250). No other mod's code.
