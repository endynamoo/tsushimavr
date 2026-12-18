# The samurai creator: looks, bodies, voices, preview, save (research, 2026-12-14)

**The owner (2026-12-14):** "I also wanted to make a samurai character creator, and the same thing
in the VR menu, where we would render the model there, and we'd have to research different memory
addresses for the heads and the bodies, so we can have like a lot of different options, and even
maybe choosing the Legends attack sounds. We should research that as well." A woman option is
planned; player text stays gender-neutral ("the onryō", "you").

Branch `research/samurai-creator` from `test/beta` (96fc1ae3). Research only, no feature code.
Static work on a read-only copy of the pinned exe (v1053.9.1110.1020, the same bytes as
`build/gamebuilds/steam-26564530/GhostOfTsushima.exe`, MD5 9cdf2ca5...) with pefile and capstone,
and the package copies already unpacked in `C:\Apps\_tools` (read only; only names are written
here). Builds on [JIN-APPEARANCE.md](JIN-APPEARANCE.md), [ARMOUR.md](ARMOUR.md),
[LEGENDS-LOOKS.md](LEGENDS-LOOKS.md), [HEADWEAR.md](HEADWEAR.md), [GAME-SOUND.md](GAME-SOUND.md),
[EQUIPMENT-PERSISTENCE.md](EQUIPMENT-PERSISTENCE.md), [WAR-TABLE.md](WAR-TABLE.md). Clean room: no
other mod's code or data; no web source was needed. Tags: **[static]** read in the exe,
**[data]** read in the unpacked packages, **[live]** seen in a game log, **[guess]** not checked.
Nothing was run in the game.

## Short answer

- **The look is the hero's model plus groups.** One model package per hero (`hero`, `heroine`,
  `young_hero`), picked at `+0x79C140`; everything else (hair, beard, headband, mask, helmet,
  armour pieces) is a **group** of that model switched by `AddGroup +0x587700` /
  `RemoveGroup +0x58F150`, driven by the gear manager's display path [static, JIN-APPEARANCE 1].
  There is no "head id" or "body id" field to poke; the ids are group-name hashes.
- **Options that are cheap and safe (story model, Jin's own groups):** 20 hair meshes and the
  beard [data], every story and Legends-class armour that exists as a `hero_*` mesh (the four
  Legends classes' male looks are all in Jin's package: Samurai `legends_ash/blood/ink/volcanic`,
  Hunter `archer_armor_rank1..3` + hats, Ronin `ronin_armor_rank_1..3` + straw hats, the
  Ghost/raid sets) [data], masks and helmets (ARMOUR.md: 106 head pieces, 55 masks, 220 dyes).
  That alone is "a lot of options" for a male samurai.
- **A woman:** the Legends heroine (`heroine` package) has Jin's body skeleton with identical rest
  lengths (590 shared joints) [data, JIN-APPEARANCE 2.3]; the game already swaps the whole hero
  model to her in Legends [static]. The open question is still loading her package in story; the
  read-only `appearance.txt probe` that answers it **has never been run** (every log since says
  `appearance: off (no appearance.txt)`) [live]. Not a Friday item unless the probe says she is
  resident.
- **Other heads (villagers, named characters):** 10 male (`jpm_01..10_head`) and 10 female
  (`jpf_01..10_head`) villager faces, ~14 named faces, 12 Mongol faces [data]. Each belongs to
  another model and is skinned to that model's face joints; none can be shown on Jin's model.
  Needs the "puppet" way (another pawn posed from Jin's skeleton). Not for Friday.
- **The Legends heads (2026-12-18, section 10):** Legends has no faces of its own for a male
  samurai (its men are the hero's model); its heads are the heroine's (one face, 6 eyebrow sets,
  10 hairs, her own model, **resident in story** [live]) and its head gear. The five Legends Oni
  masks are on the hero's model under other group names (`oni_mask_01..05`) and are now in the
  Mask row; the heroine's head needs the whole-model swap, blocked on the VR body's role map.
- **Voices and attack sounds (2026-12-18, section 7):** the switch below is the armour foley and
  changes nothing heard; the class efforts are in the Legends sound package, not loaded in story.
  Built instead: the hero's voice lines go to the chosen class's voice or to silence (7.3).
- **Legends attack sounds (2026-12-14, superseded by 7): found the switch.** The hero's sound object gets a Wwise switch
  **`hero_outfit`** whose value is the worn chest armour in story (`naked`, `traveler`, `sakai`,
  `kamakura`, `ronin`, `straw`, `adachi`, `ishikawa`, `ryuzo`, `mongol`, `monkey`, ...) and the
  **Legends class** in a Legends session (`samurai`, `archer`, `ronin`, `ninja`), plus the RTPCs
  `hero_outfit_level` and `hero_legends_archetype` (0..3) and the switch `item_rarity`
  [static, section 3]. The mod already calls the game's Wwise (`GameSound.cpp`), so "Legends class
  sounds" is a `SetSwitch` on the hero's game object, re-applied after the game's own refresh.
  Whether that switch changes the **vocal** efforts or only the armour/foley and swing layers is
  the first live question. No gender switch exists in code [static].
- **Preview:** the cheapest real preview is the real body: an **out-of-body camera** in front of
  the player while the creator page is open (the camera injection already owns the view; the
  head-hide must be lifted while it is on). A true mirror (a third camera into a panel texture) is
  render work on the native-stereo path: later.
- **Saving:** a mod file `tsushimavr_look.json` beside `tsushimavr_gear.json`, keyed like
  `equipment.txt` per save slot (the NxSave Write/Read hooks already exist), applied after each
  gear refresh. Never written into the game's save.

## Feasibility table

| Option | How | Confidence | Effort |
|---|---|---|---|
| Hairstyle (20 meshes) and beard on/off | Jin's own groups: `AddGroup`/`RemoveGroup` on the game thread, re-applied after the gear refresh (`+0x8DC9D0`); `Appearance.h` already names them | High [static+data] | S (1 day) |
| Legends class look on Jin (Samurai Ash/Blood/Ink, Hunter, Ronin, Assassin/Ghost raid sets) | Display path `SetDisplayedGearInSlot +0x8DD9F0` with the class's gear/dye, or the groups directly; the war table's class loadouts pick it | Medium-high [data; which call shows each set: `armour_probe`] | S-M |
| Any story armour + dye, masks, helmets, headbands | Display path only (never the inventory setters in a player save, ARMOUR.md) | High | S (mostly a menu over ARMOUR's catalogue) |
| Hide helmet / mask / hair toggles | Same groups; head already hidden in the view by `head_view.txt` | High | S |
| **Legends class sounds** (`hero_outfit` = samurai/archer/ronin/ninja) | `AK::SoundEngine::SetSwitch` (export `+0xF262C0`, the mod's GameSound) on the hero's sound object, re-applied after the hero-sound refresh (virtual `+0x9075F0`, vtable slot at `+0x1215088`) or by hooking that function's chosen value | Medium that the switch exists and is honoured [static]; **unknown** what it changes (vocals vs foley) and whether the Legends sound bank is loaded in story | S to try, M to ship |
| Woman (Legends heroine body + face + 7 hairs + 6 brows) | Load `heroine` in story, return it at `+0x79C140`; the IK through `Appearance.h` `MapRoles`; head-hide keys for `heroine_*`; outfits limited to her 72 gear meshes | Low-medium until the probe [static/data] | L (1-2 weeks) |
| Female voice | No gender switch in code [static]; her efforts very likely come with her model's or animations' own sound data [guess] | Low | Comes with the heroine work |
| Another face on Jin (villager / named) | Second pawn posed from Jin's skeleton by joint name, Jin's head groups removed | Low | L+ |
| Villager/NPC body as the player | As above, whole body; rig proportions differ from Jin's | Low | XL |
| Preview: out-of-body camera | Camera injection puts the eye ~2 m in front, facing the body; lift the head-hide while open | High (all parts exist) | S |
| Preview: mirror panel | A third view rendered into a texture on a VR panel; shares the native-stereo multi-camera work | Medium | L, after native stereo settles |
| Preview: a clone pawn | Spawn a second hero-like pawn and `MIRROR_DISPLAYED_GEAR` (`+0xCEF5A0` -> `+0x8D9990`) onto it | Low (no hero clone spawn found) | L |
| Save the choice | `tsushimavr_look.json` next to `tsushimavr_gear.json`, per slot like `equipment.txt`, applied after load and each gear refresh | High | S |

## 1. How the look is built [static, data]

Summarised from JIN-APPEARANCE.md and ARMOUR.md, re-checked where noted:

- **Model:** `+0x79C140` returns the hero's model package: in a Legends session (`+0x59A960`,
  byte `+0x1D865F8`) `+0x8EF910(gender)` = `heroine` (`0x656200C58322`) or `hero`
  (`0x672E5CE`); otherwise the world's choice or `hero`. Callers: hero spawn `+0x7072BD`, hero
  refresh `+0x91A8C0`, and `+0xA6C46F` [static, re-checked: 3 callers]. The Legends gender is
  `[+0x1CF52B0 + 0x2814]`, read by `+0x522CF0` (6 callers) [static].
- **Groups:** each mesh is a group `GameHash("<mesh>_grp")` (`h = h*101 + c`, lower case);
  `FindGroup +0x58D4E0`, removed bits at `[pawn+0x4F0]`.
- **Gear:** the gear manager (`+0x34D9050`) holds instances (kind, slot, tier, dye); the display
  path `SetDisplayedGearInSlot +0x8DD9F0` changes only what is drawn; the per-instance setters
  also write the inventory (the story save) and must not be used in a player's save. Hair follows
  the armour's look, so a chosen hair must be re-applied after each refresh.
- **Pawn group sets by state (new, meaning unknown):** `+0x68C400(pawn, i)` (i = 0..2) adds the
  groups of the hash list at `[pawn + 0x3F48 + i*0x30]` and removes those at
  `[pawn + 0x3F60 + i*0x30]`; its only caller `+0xB4A749` runs it for each bit set in a 3-bit mask.
  The lists are filled by `+0x6A10A0`, called from the script native at `+0xCFE770` [static].
  The descriptor that points at `+0xCFE770` also carries the name string `VOICE_GRID_VOICE`
  (initialiser `+0x18B2B0`); since the code clearly swaps model groups, either the
  name pairing is off by one or the name means something else [guess]. Worth a live log
  because it is a **game-owned "look preset" mechanism with three slots** on every pawn.
- **Flavor values `[pawn+0x3F20]` / `[pawn+0x3F24]`** (set by `ApplyFlavors`, LEGENDS-LOOKS 1.2)
  are the Wwise switches **`ped_clothing`** and **`ped_gear`** of that pawn's sound object
  (`+0x6A32A0`, below) [static]: clothing foley, not voice.

## 2. What else exists to put on the player [data]

From `C:\Apps\_tools\got_meshes` (2372 mesh names) and the two hero packages:

| Set | Count | On Jin's model? |
|---|---|---|
| Jin's hairs (`hero_hair_*`, mask/helmet hairs) | 20 | yes |
| Jin's beard | 1 | yes |
| Legends class armour on Jin: Samurai `hero_samurai_armor_legends_ash/blood/ink/volcanic`, `hero_offbattle_legends_*`, `hero_wandering_armor_legends_*`; Hunter `hero_archer_armor_rank1..3` (+ horizon set, 4 hats, 3 hairs); Ronin `hero_ronin_armor_rank_1..3` (+ overgrowth, bloodborne, raid parts, 6 straw hats with variants); Ghost/Assassin `hero_ghost_armor_legend_raid/volcanic`; Strategist hats `ash/blood/ink`; Legends helmets and crests | ~95 meshes | yes |
| Story armours, masks, helmets, headbands, dyes | ARMOUR.md: 281 gear meshes, 220 dye sets | yes |
| Heroine: 1 face (`jpf_01_head`), 6 eyebrow sets, 7 hairs (incl. Tomoe, Ikeda, hunter), Hunter/Aloy outfit, Samurai Ash/Blood/Ink, guardian costume (Kaede hair), Ronin rank 2, her versions of 20 masks | 87 meshes | no: her own package, her own rig (658 joints, body identical to Jin's) |
| Villager faces `jpm_01..10_head`, `jpf_01..10_head` (+ `jpf_disciple`, `jpm_ichiro`, `riku_jpm_02`, `storyteller_jpm_gyozen`, `ped_male_01`) | 25 | no |
| Named faces: adachi, ishikawa, iyo, kazumasa, khan, norio, ryuzo, shimura, taka, tenzo, yuriko, fune, young_hero | 13 | no (each its own package, e.g. `adachi.xpps`) |
| Mongol faces `mongols_01..06_head`, `mongols_heavy_01..06_head` | 12 | no |

**Skeletons:** only the heroine's rig is known to match Jin's body (JIN-APPEARANCE 2.3). The
villager and named rigs were not compared; their proportions differ (named packages such as
`adachi.xpps` are unpacked in `_tools\got_gapack_misc_a` for a later `scan_rig_parents.py` run)
[guess]. **Realistic option count for v1 (male, Jin's model):** 20 hairs x beard x 4 Legends
classes (x 3-4 variants each) + the story armours/masks/helmets: well over 100 combinations
with no new technology.

## 3. Voices and attack sounds [static]

### 3.1 How the game names its Wwise switches

The game references Wwise names by its own 64-bit name hash. `+0x840600` is a large compiled
binary search that maps a game hash (`h*101 + c`) to the Wwise id (FNV-1 32 of the same name):
350 keys, 145 named by dictionary here. Its 15 callers are the audio manager's by-name helpers:
`+0x5AFA10` (push a **state**, through `+0x5B8DB0`), `+0x5B8440` (set a **switch**, through
`+0x5B83A0` -> the SetSwitch wrapper `+0xAC8E10`), `+0x5B7C40` (set an **RTPC**, `+0xAC8DC0`).
`+0x5B83A0(soundObj, group, state, deferred)` either calls SetSwitch now or caches
`{group, state}` (12-byte rows at `[obj+0x20]`, count `[obj+0x28]`).

Names in that map relevant here: `hero_outfit`, `hero_outfit_level`, `hero_legends_archetype`,
`hero_player`, `is_hero`, `character_exertion`, `hero_death`, `item_rarity`, `enemy_type`,
`enemy_tribe`, `ped_clothing`, `ped_gear`, and values `samurai`, `archer`, `ronin`, `ninja`,
`naked`, `traveler`, `sakai`, `kamakura`, `straw`, `adachi`, `ishikawa`, `ryuzo`, `mongol`,
`monkey`, `legends`, `legends_mode`, `tribe_01..06`, `hakama`, `leather`, `fabric`,
`solidmetal` (Wwise ids: `hero_outfit` 0x0A5E1FF5, `hero_outfit_level` 0x8F651CD2,
`hero_legends_archetype` 0xC06D339E, `item_rarity` 0xEF05D0CE, `ped_clothing` 0x2A42494B,
`ped_gear` 0x2669E1EE, `enemy_tribe` 0x68A3B122, `is_hero` 0x055D7AEC, `character_exertion`
0x1CD3F8F9; values `samurai` 0x12664DD9, `archer` 0x89194218, `ronin` 0x710291EF, `ninja`
0x3834C20F, `naked` 0xD033E4F2, `traveler` 0x73CBBB70).

### 3.2 The hero's sound object: `+0x9075F0`

A virtual (vtable entry at `+0x1215088`) of the hero's audio component, `(hero, soundObj)`
with the sound object at `this+0x48`:

1. `hero_outfit` starts as `naked`. The gear manager's chest slot (`+0x8DAA80(mgr, 3, hero)`):
   the gear kind `[[inst+0x28]+0x60]` indexes the u32 table **`+0x1214F88`** (outfit value per
   gear kind; two specific gear ids remap to kind 0x112), the tier `[inst+0x130]` becomes
   `hero_outfit_level`. The table near `+0x12153C0` lists the values used (samurai, adachi,
   archer, kamakura, sakai, ronin, mongol, traveler, ryuzo, ishikawa, monkey, ...).
2. In a Legends session (`+0x59A960`): the archetype `+0x8EED60(hero)` (0..3, -1 none) picks
   `hero_outfit` from the table **`+0x1215418` = {samurai, archer, ronin, ninja}**
   (Samurai, Hunter, Ronin, Assassin), and is also sent as the RTPC `hero_legends_archetype`.
3. `item_rarity` = a Legends augment's rarity (`+0x523280` looks it up in the inventory's
   augment list `[+0x1CF52B0 + 0x2D50]`, 0x50-byte rows).
4. Then `hero_outfit` (switch), `hero_outfit_level` (RTPC), `hero_legends_archetype` (RTPC),
   `item_rarity` (switch) are set on the hero's sound object.

The pawn-side init `+0x6A32A0` sets `is_hero` (RTPC 0), `enemy_tribe` from the pawn's flags, or
`ped_clothing`/`ped_gear` from `[pawn+0x3F20/24]`, and an RTPC 0xBC2E7D04 (unnamed).
`character_exertion` is used once in pawn code (`+0x6A5CB4`): very likely the efforts' intensity.

### 3.3 What this means for "Legends attack sounds"

- **The class sound set is one switch value.** Setting `hero_outfit` to `samurai`/`archer`/
  `ronin`/`ninja` (and `hero_legends_archetype` 0..3) on the hero's sound object reproduces what a
  Legends session sets. Its effect is decided inside the Wwise project: the name says "outfit",
  so armour rustle and possibly swing/attack layers certainly; vocal efforts only if the sound
  designers switched them by outfit [guess].
- **Bank residency:** Legends-only sound variations may live in a bank loaded only in Legends
  (audio archives are DSAR containers, names hashed; not read here). If the bank is absent, a
  Legends value falls back to the switch's default [guess, Wwise behaviour].
- **Voices:** no `gender`/`male`/`female`/`heroine` Wwise name exists in the exe as a constant
  [static: FNV ids searched], so the heroine's voice is not a code switch; it is carried by her
  model/animation data [guess]. `VOICE_GRIDS`/`VOICE_LINE_DATABASE` are the dialogue system
  (NPC lines), not efforts.
- **Story re-sets it:** the game re-runs `+0x9075F0` when the chest gear changes [guess: it reads
  the chest slot], so the mod re-applies after the gear refresh, or hooks `+0x9075F0` and
  replaces the value it picked (one byte-checked hook, same as the other GameSound hooks).

## 4. The preview in the VR menu

What exists: the in-game VR menu (`InGameMenu.h`, `AddPage`, pages of up to 6 rows,
`InGameMenuEquipment.h`), the VR main menu realm (`VrMainMenu*`), the war table's class loadouts
(`WAR-TABLE.md`), the camera injection that owns the view (`CAMERA-INJECTION.md`, the game's own
third-person rig), and `head_view.txt` that hides the head in the main view only.

| Way | Notes |
|---|---|
| **Out-of-body view** (recommended) | While the creator page is open, place the eye ~2 m in front of the body facing it (the same injected camera; the game keeps animating idle), lift the head-hide, keep the menu panel beside the body. Every change is seen on the real model, lit by the real scene. Comfort: fade in/out, no motion while open. |
| Mirror panel | A third camera rendered to a texture on the panel. That is a second scene view per frame, the native-stereo team's territory; do it after native stereo is stable. |
| Clone pawn | `MIRROR_DISPLAYED_GEAR` (`+0x1284048`, native `+0xCEF5A0` -> `+0x8D9990`) copies displayed gear between pawns, but no way to spawn a hero-like pawn is known. |

## 5. Saving the choice

- `tsushimavr_look.json` beside `tsushimavr_gear.json` (the mod's files, game folder / mod save
  folder): `{ "hair": "hero_hair_ronin", "beard": true, "class": "samurai", "outfit":
  "hero_samurai_armor_legends_ash", "dye": ..., "mask": ..., "helmet": ..., "sound": "samurai",
  "body": "jin" }`, per save slot with the slot name the `equipment.txt` hooks already see
  (NxSave Write `+0x473F90` / Read `+0x4731E0`, EQUIPMENT-PERSISTENCE 1).
- Applied after load and after every gear refresh (`+0x8DC9D0`), through the display path and
  groups only. Deleting the file gives the game's look back at the next refresh.
- Body (`heroine`) is a load-time choice (the model is picked at spawn); it waits for section 6.

## 6. Recommended first version for Friday 2026-12-18

**"Make your samurai" v1, male body, in the in-game VR menu, saved per slot:**

1. A **Samurai** page in the VR menu (`AddPage`): Hair (20, prev/next), Beard (on/off), Class
   look (Samurai Ash / Blood / Ink, Hunter, Ronin, Assassin, or "your armour"), Mask, Helmet
   (show/hide), **Class sounds** (Game / Samurai / Hunter / Ronin / Assassin). Wording neutral
   ("your samurai", "the onryō").
2. **Out-of-body preview** while the page is open (section 4), head-hide lifted, faded.
3. Apply by groups and the display path, re-applied after each gear refresh; class sounds by
   `SetSwitch hero_outfit` on the hero's sound object, re-applied after `+0x9075F0`.
4. Saved in `tsushimavr_look.json` per slot; never the game's save.
5. In the same build, turn on the existing read-only `appearance.txt probe` and log the
   `+0x68C400` group-set lists, so the next run tells whether the heroine is loadable in story
   (the woman option, next week) and what the three per-pawn group sets are.

Risks: the class sounds may change only foley (then rename the row "Class armour sounds" or drop
it); some hair + helmet pairs clip; the Legends armours may need their own dye ids (the
`armour_probe` answers it).

### 6.1 Built (v1, 2026-12-14, `feat/samurai-creator`; untested in the headset)

- `src/game/SamuraiCreator.h` (pure, `samurai_creator_selftest`) and `SamuraiCreatorGame.cpp`;
  `creator.txt` shipped `on`; `appearance.txt` shipped `probe`.
- **Groups, not the display path:** AddGroup `+0x587700` / RemoveGroup `+0x58F150` take
  `(pawn, name hash)` [static, byte-checked: FindGroup then the worker]. Each image the plan's
  groups are compared with the removed bits and put back when the game's own refresh changed them
  (this covers `+0x8DC9D0` and every other refresh without a hook). A group the plan lets go is
  given back as the game had it. A class look hides every outfit mesh of the hero (by name, from
  the hero package's 311 mesh names) and shows the class's set; which meshes make a whole set is a
  guess (`set look <key> <meshes>` in creator.txt tries others without a build).
- **Sounds:** `gamesound::ForceSwitch` hooks Wwise's SetSwitch export once (shared with the sound
  probe's hook); each game call for `hero_outfit` is noted (the hero's sound object) and its value
  replaced while a class is chosen; a change is also set at once on the object last seen.
  `+0x5B83A0` jumps to the export through `+0xAC8E10` with `[soundObj+0]` as the object
  [static], so the export sees every set.
- **Preview:** the camera hook moves the drawn pose (each eye's or the middle one) as one rigid
  piece, last, so the hands and the body keep the eye's view; Jin's pose hook does no
  first-person edits and no head hide while it is on. It ends the image the page is not shown
  (the in-game menu publishes the page shown, with a 250 ms freshness), or after 150 ms without a
  play image (a cutscene, a load). No fade: an instant cut, no motion.
- **Group sets probe:** the lists are `{u64* hashes, int count}` at `+0x3F48`/`+0x3F60` (+0x30 per
  set), each hash passed to AddGroup/RemoveGroup [static, `+0x68C45A`, `+0x68C485`].

### 6.2 Why v1 never stepped out, and the fix (2026-12-16, `feat/creator-preview`; untested in the headset)

The owner (2026-12-16): "it doesn't push the camera out in flat mode, or when VR mode gets put
into the flat view ... we should also still have a VRIK body if we change the body".

**What the logs said** [live, tsushimavr.4/.9.log of 12-15, and the three runs of 12-16]:

- The page opened twice (`creator: page opened ... the view steps out of the body while it is
  shown`, 11:46:28 and 14:55:05) and its rows worked (`creator: row "next:mask"`, `saved
  tsushimavr_look.json`), but there was **never** a `creator: preview ON`, and never a `creator:
  the look on the hero` or `the game's AddGroup ... found` line: **neither the preview nor the
  look itself ever ran.**
- **The preview:** every opening of the VR menu (`menu_button.txt pause on`) puts the focus slot
  at 0 (`focus: the game's clock slot 3 1.00 -> 0.00 ... the VR menu's pause`), and half a second
  later `floating ui: play -> menu, map or loading (camera not posed for a while)`: at 0 the game
  stops posing its gameplay camera, so the headset shows the game's frozen image on the floating
  screen ("VR put into the flat view"), and the camera hook, where the preview lives, never runs.
  [static] The gameplay camera's update (`+0x673710`, its SetPose call `+0x6740BC`) reads the
  clock's `+0x18` channel (`+0x149EE08` at `+0x6738E9`, `+0x673AC8`, `+0x673D3F`, `+0x673E35`):
  the channel over slots up to 9, which holds the focus slot (3) and the game's pause (9) but not
  the tutorial stops (0x16, whose freezes keep the camera posing). Mushin's 0.1 in that slot kept
  the camera posing in every Mushin of 12-15 (no floating screen).
- **The look:** the hub built the feature table's image context without Jin (`ImageCtx::jin`
  was never filled), so the creator's `OnImage` always saw 0 and returned; `appearance.txt`'s
  probe had the same fault.
- **Flat mode** (`flat_mode.txt`): the mod does nothing at all there (Probe.cpp: no hooks, no VR
  menu), so there is no creator page in flat mode. Bringing the creator to flat mode needs a flat
  way to open the page: not built, a decision for the owner.

**What is built:**

1. `ImageCtx::jin` is the main view's pawn when it is the hero (CameraProbe.cpp OnSetPose, the
   vtable checked as ReadHero does). The look's groups are now put on (with `his rig N joints
   (Jin's own ...)` in its line) and the appearance probe runs.
2. **The near stop.** `ingamemenu::KeepPlayView(page, scale)`: while that page is shown with the
   menu's pause on, the focus slot holds `scale` instead of 0 (`clockslot::WantMenuPauseScale`,
   each XR frame; put from the XR thread when the game's thread has been quiet for 150 ms, as its
   camera already stopped, else by the game's thread at its next image). The creator asks
   `preview_time` (0.01: a second of the game's time in 100 s), so the game keeps posing its
   camera, the floating screen does not come up, the headset shows the play view, and the look's
   changes are put on live. If the camera still does not pose 0.8 s after the page came up at the
   near stop, Mushin's 0.1 is used for the rest of the start (logged once).
3. **The view:** a 3/4 view (`preview_orbit 35`: 35 degrees round from the body's front, toward
   its left), 220 cm out, at the eyes' own height (the ground stays where the player's feet are;
   not lowered to the chest, for comfort), the body 40 degrees left of where the player looks so
   the panel never covers it. World-locked: the player's head still looks round from there; the
   mod adds no motion. A sideways push of either stick walks the view 45 degrees round the body
   (an edge, not a glide). Each step out, round and back has the mod's quick fade (Comfort.h
   SnapFade via `xr::NoteViewSnap`, its pipeline asked when the page opens).
4. **The head:** in the preview the pose hook does no first-person edits (the game's own pose,
   no head collapse) and `headwear::LeaveFirstPerson()` lets his head, hair, mask and helmet be
   drawn in the main view at once; through the eyes again, the head hide is back.

**The VR body with every look** [static + the selftest]: the looks only show or hide groups of
the hero's own model; its rig (655 joints, HeroRig.h) is the same, so the IK, the legs, MapRoles
(Appearance.h, only needed for another rig such as the heroine's) and the head-hide joints are
unchanged. The view-only head hide skips draws by the submesh keys of every `hero_*` hair, mask
and head-piece file (tools/headwear_keys.py); `samurai_creator_selftest` checks with the same
name rule that every hair, beard, mask and head piece the creator can show is one of those parts
(the counts match HeadwearKeys.h: face 1, hair 16, mask 49, helmet 69) and that no outfit piece
is taken for one. The class looks' armour (outfit pieces) is always drawn, as the game's own
armour is today; a high collar may be seen in first person (watch for it). While the preview is
on, the body is the game's own pose (not the IK): it comes back the moment the page closes.

### 6.3 First headset run (2026-12-16 09:27, bout 353) and the fixes (`feat/creator-preview`; untested in the headset)

The owner: "it still needs work. It doesn't show the current armor the player has. And when I change
the sounds, it crashed." and "The mask we add to the player needs to be included in camera culling for
our camera".

What worked [live]: the near stop (`focus: the game's clock slot 3 0.00 -> 0.01 ... the game's thread was
quiet`), `creator: preview ON` 25 ms later and `floating ui: ... -> play`; the look put on live (`the look
on the hero ...: 4 group(s) to show, 201 to hide ...; his rig 655 joints (Jin's own ...)`); the appearance
probe (`83 of 83 VR-body joints found by name ...: Jin's own`).

1. **"It crashed" was a stopped clock, not a crash.** At 09:28:13.026 Back put the slot `0.01 -> 0.00`
   (the main page stopped the time again), the camera stopped, and Resume came 0.92 s later. The menu's
   let-go was put from the XR thread only after a second of the game thread's quiet, and the stopped game
   thread never looked again, so the time stood at 0 and the headset on the frozen floating screen
   (`662 of 662 3D ticks had no pair`) until the game's own menu ran its camera 14 s later. Fixed twice:
   - once a page kept the play view, the rest of that opening keeps the near stop (`InGameMenu.h
     KeepFor`): Back never drops to 0, and the close lets go from the near stop;
   - the let-go is put from the XR thread as soon as the game's thread has been quiet 150 ms, checked
     every XR frame while the slot still holds the menu's stop (`Mushin.h MenuReleaseFromHere`,
     `clockslot::WantMenuPauseScale`), the same rule as the near stop's.
   The sound clicks did not stop anything (the camera posed through both).
2. **Class sounds: SetSwitch was never called.** `gamesound::SetSwitchNow` checked the export's first
   bytes before calling, but those bytes are our own hook's jump once `ForceSwitch` hooked it (the bout-163
   PostEvent fault again), so every call returned "did NOT take it" without reaching Wwise. [static] The
   export (`+0xF262C0`) queues the message and always returns 1 (AK_Success). Now the bytes are checked
   once before the hook and the call goes through the hook (which leaves our own calls alone). Whether the
   switch is *audible* (the Legends bank may not be loaded in story, research 3.3) is the next headset
   question; the game's own sets of `hero_outfit` are forced too (an armour change, a load).
3. **The current armour.** Option 0 of the Look row (the default) is the armour worn now, now named
   "Current armour"; with it the plan hides no outfit or body group whatever else is chosen (selftest). The
   run started on `look samurai_ash` from the earlier test's save, then Ink: a class look hides every
   outfit piece (201) by design. One click on Look (or "Game's own look") brings the worn armour back.
4. **The mask in the first-person view.** The view-only head hide skips his draws by their part keys,
   built from the `hero_*.xmesh` files. The creator now reads, once per model, the keys his model really
   draws for every hair, beard, mask and head-piece group (each group's parts: `[pawn+0x2E8]` the binding,
   `[+0x70]` its parts, mesh `+0x50` the key), the GPU-simulated hair and ropes included, and gives them to
   the head hide (`headwear::SetWornKeys`); a key its table lacked is hidden through the eyes from then on,
   and shown in the preview and in his shadow. Logged: `creator: head pieces' draw keys given to the head
   hide: ... N of the keys NOT in its built-in table`, and the head view's 10 s line counts the draws only
   those keys found. If N is 0 and the mask still shows, the keys were never the problem: the next suspects
   are the radius (the head is drawn while the eye is over 52 cm from the skull, as some 10 s lines of 12-15
   show) and the draw lists D and E, which the head hide reads but never skips.

### 6.4 Bout 354 (2026-12-16 10:19): verified, and the class sounds greyed "soon"

Verified in the headset: the current armour, live changes, Back then Resume with no frozen screen,
no mask in the first-person view (`head pieces' draw keys given to the head hide: 1454 part(s) of 130
... groups; 0 of the keys NOT in its built-in table`: the table had them all).

**The class sounds: broken, greyed.** With SetSwitch now reaching Wwise, `class sounds: hero_outfit
0x89194218 on the hero's sound object 1735 (forced on every set of the game's)` held Hunter's `archer`
from 10:20:56 to the reset at 10:23:05 (the game set the switch again on object 1775 meanwhile, forced
by the hook), and the owner heard "no change" swinging, hitting and walking. The reset's line shows the
game's own value for the worn armour: `0x12664DD9`, `samurai`, so the Samurai choice can never differ.
Why it cannot be made audible here:
- `hero_outfit` is the story's armour-foley switch: its values are armours (naked, traveler, sakai,
  kamakura, straw, ...; research 3.2), set by the gear manager's chest slot. A Legends class sets the
  same switch; what it changes is in the Wwise project, and a whole class's worth of minutes changed
  nothing the owner could hear.
- The Legends class attack and effort sounds are not a code switch (research 3.3): no bank name is in
  the exe (banks are hashed inside the audio archives, `cache_pc/psarc/*audio*.psarc`), and no path of
  the Legends mode that loads its banks has been found. Finding and calling it is a research task of
  its own (the Legends session's bank load, then which events its classes post).
So the row stays, greyed, "Sounds: soon" (`sounds on`, the default), and nothing is forced.
`creator.txt` `sounds test` makes it live for a headset try, with the next lever added: the
`hero_legends_archetype` RTPC (0..3, as a Legends session sends it with the class) on the same object,
reset to its default with the game's own switch; both follow the game when it moves the switch to
another of the hero's sound objects.

Also from this bout: the five Oni masks are not groups of the hero's model (`shown ones missing:
hero_oni_mask_01` ... `05`): a click showed nothing five times. The rows now skip every option none of
whose meshes is on the model (`creator: N option(s) not on the hero's model, skipped by their rows`).

### 6.5 "The armours that disappear": the game's own simulation is already on the AddGroup path

The owner (2026-12-16 ~11:00): "We need that same GPU simulation on the armors that disappear." The
question: do pieces the creator shows (class looks, masks, hair) miss their GPU simulation (the skin
records `docs/DECAPITATION.md` "Masked heads" found: particle buffers and palette rows past the
skeleton's), as if only an equip built them?

[static, v1053.9.1110.1020, read 2026-12-16] No: showing a group IS the game's own path to it.
- AddGroup's worker `+0x5875A0(pawn, group record)` reads the group's part range (the record's first
  two u16, the same the creator reads), takes the binding `[pawn+0x2E8]`, shows the parts
  (`+0x9D6FA0(binding, first, end)`), then refreshes the binding (`+0x9D8C40`).
- `+0x9D8C40`, for a binding with simulated parts (`[binding+0x3A]` bit 0x10), calls `+0x9D7070`, the
  only maker of the particle buffers (`+0x57A570`, `[rec+0x18]`/`[rec+0x20]`) for every skin record a
  shown part uses. Its other callers are `+0x58CC8A` and `+0x5900A3` (the game's own group code).
- The palette is sized every frame by the CPU workers (`+0x5793B0` from `+0x59F936` and `+0x59FAA5`),
  which give each such record its rows (`[rec+0x9C]`), and `+0x57D2A0` builds each record's GPU job
  every frame. Nothing waits for an equip.
So there is no separate refresh to call, and building any of it by hand would only race the game.
The creator reads, without writing anything (motion vectors and the previous palette rows untouched),
whether it all happened: a second after each look change one line names every shown piece: `creator:
pieces of the look (a simulating model): N shown group(s), D drawn as far as read, X NOT: <mesh>
shown|REMOVED again, P part(s) (some with no mesh), S simulated (NO palette rows for some) (records with
no particle buffers), with attached things; the body's groups removed under it: ...`. If a piece still
vanishes, that line says which and why. Two other causes it will show and that are not simulation: a
class look is a guessed set of meshes (research 6.1), and the body's own groups (torso, chest, legs)
stay removed under it as the worn armour had them, so a set that does not cover them leaves a gap.

## 7. The sound portion, inspected (2026-12-18): why the row was greyed, and the onryō's voice

The owner (2026-12-18): "Samurai creator needs to be inspected and corrected for the sound portion
so we can start creating our own Onryo's and remove the `Jin` persona we currently have."
Tags: **[static]** the exe (v1053.9.1110.1020, read-only copy), **[data]** the archives' file lists
and the sound packages (names, ids and counts only; nothing copied), **[log]** bout logs,
**[guess]**.

### 7.1 Why the Sounds row was greyed and class sounds were never sent

- **By design since 12-16** [code, log]: `sounds on` (the default) drew the row greyed "Sounds: soon",
  `SoundValue` returned 0 unless `sounds test`, and the SetSwitch hook was only made under `sounds
  test`. Every bout since says so at start, e.g. bout 378 `[13:24:50.274] creator: class sounds: the
  row greyed, "Sounds: soon" (...)`; no `class sounds (sounds test)` line after 354.
- **Why it was greyed** (bout 354, 6.4) [log]: `hero_outfit` held Hunter's `archer` on the hero's
  sound object for 2 min 9 s and the owner heard no change. `hero_outfit` is the **armour-foley**
  switch (its values are armours; the game's own value for the worn armour was `samurai` already).
- **Where the class sounds really are** [data, docs/LEGENDS-CLASS-SOUNDS.md on
  `research/legends-sounds` c7cc6098b]: the Legends class effort is **one event, `0x0F446139`**, in
  `legends_mode_sound.sprig` (53 MB), through the switches `hero_player` = local and
  **`hero_legends_archetype`** (warrior / hunter / strategist / assassin). Story loads
  `single_player_sound.sprig` in its place at every warp (`+0x5B7480`), so the event, its sounds and
  the switch group are **not in memory in story**: no switch or RTPC the mod sets can be heard.
  Sure: high (the bank's HIRC read; the mode choice read in code).

### 7.2 What the "Jin persona" is in play, and what replaces each piece

| Piece | What it is [how sure] | Now (built 2026-12-18) |
|---|---|---|
| **His voice lines** | Speaker `hero`: **7557** of the voice archive's 29380 files `<line>~<speaker>[+<take>].wem` (98 barks `b_*`: standoff call, last enemy, heal, horse calls, place remarks, ...; the rest mission, tale, training, haiku lines) [data, high] | **Taken**: the class voice or silence (7.3) |
| His efforts (grunts on swings and hits) | Round 1 guessed `common_sound`'s layer `0x02141B55`: **wrong, that is the horse** (section 9.1). His in-bank vocals are the bank `hero` inside core_common (section 9.2) | **Dropped** by creator.txt `grunts` (section 9.4) |
| The class's attack efforts | `0x0F446139` in the Legends package (7.1) | **Not built**: needs that package loaded in story through our own pack request (LEGENDS-CLASS-SOUNDS 6: the Legends bridge's request with category 0x23, about +53 MB; the bridge's loader has never run in a bout) |
| His name in the mod's text | The launcher's feature lines ("Room scale: Jin follows ...", 21 lines) [code] | Reworded: "you", "the samurai" (`LauncherCore.h`); log lines and developer-only probe texts keep the name |
| His name in the game's own text | Subtitles and menus are the game's localisation [guess: no text hook in the mod] | Not changed |
| His default look | The model's own hair, beard, mask, armour | The creator's rows already replace each piece the player picks (6.1-6.5) |

### 7.3 The onryō's voice (built; untested in the headset)

- **The game's line resolver** `+0xAC8290(out, line, speaker, a4, pawn)` [static, high]: looks a line
  up by its line and speaker name hashes (the game's `h*101+c`, checked: `hero` = `0x672E5CE`,
  `b_combat_standoff_initiate` = `0xBDE0FBE381468FD1` is in `core_common`), writes the found file's
  name at `[out+8]` and its entry at `[out+0x10]` (-1 and the reason "line %s~%s not found" when
  there is none). A pawn of kind 0xE..0x11 with `[pawn+0x3EA0]` set overrides the speaker (`+0xAC8430`):
  that is how a Legends session gives each class its voice. Callers: `+0x5B4E9B`, `+0x5B504C`,
  `+0x988F32`, `+0xB63685` (the line player `+0xB63450`), `+0xB6B5FF`; four test the found name
  before they play (`+0x5B4EA5`, `+0x5B5055`, `+0xB63697`, `+0xB6B608`), so a failed lookup is
  silence; `+0x988F32` only returns the float at `[out+0x18]` (0 when not found: a line's length
  [guess]) [static]. Two other loaders (`+0x724C40`, `+0xABD8D9`) open
  voice files by a name they already hold (scripted and cinematic lines [guess]): not covered.
- **The class voices** [static, data]: the table `+0x1208500` = `shimura`, `yuna`, `ishikawa`,
  `ryuzo` (Samurai, Hunter, Ronin, Assassin). Each has 31 to 45 barks: `b_combat_taunt` (15-20 takes),
  `b_exert_breathe/_injured/_tired`, the Legends buddy barks (`kill_last_enemy`, `help`, `revive`,
  ...). The hero's barks are named differently, so a plain speaker swap finds almost none.
- **Built** (`HeroVoice.h`, `HeroVoiceGame.cpp`; creator.txt `voice on|barks|off`, **on** by default;
  the creator's Sounds row, kept per save slot with the rest of the look): an inline hook on the
  resolver (its first 44 bytes checked, never in safe mode). A line whose speaker is `hero`:
  - Sounds on a class: asked again in the class's voice, with 15 hero barks renamed to the class's
    line for the same moment (standoff call -> `b_combat_taunt`, last enemy ->
    `b_buddy_legends_kill_last_enemy`, heal -> `b_exert_breathe_tired`, hurt -> `_injured`, horse
    coax/pet -> the class's); every other line keeps its name and is found only if the class has
    it, else silence. **Never the hero's own file**.
  - Sounds "none" (the default look): asked with a speaker no file has: silence.
  - `voice barks`: only the 98 barks; his dialogue in tales stays. `voice off`: the game's own.
  Nothing to re-apply after loads, gear changes or cutscenes: every line is decided when asked.
- **Not known yet** [guess]: whether the Legends lines are in story's line database at all (if not,
  a class gives silence everywhere: the log's `SILENT (no such file)` says so); whether a silent
  line leaves a tale's conversation waiting (`voice barks` is the way back); whether the story
  hero's pawn has `[pawn+0x3EA0]` set (the line log flags it).
- `sounds test` keeps the old `hero_outfit` + `hero_legends_archetype` try, for comparison only.

### 7.4 The log lines

```
creator: creator.txt read: ON; ... the Sounds row live; the game's hero voice: all (every line in the hero's voice); ...
creator: the Sounds row: the class's own voice: ...
voice: the game's line resolver +0xAC8290 hooked: each line in the hero's voice goes to the chosen class voice or to silence
voice: the hero's voice: all (...); the onryō's voice: the class voice `yuna` (the line resolver hooked)
voice: the hero's line b_combat_standoff_initiate (BDE0FBE381468FD1): the class's voice, as b_combat_taunt -> PLAYS b_combat_taunt~yuna+07
voice: the hero's line 1A2B...: silence (no class chosen) -> SILENT (no such file)
voice: in 60 s 4 line(s) in the hero's voice asked for: 1 in the class's voice, 2 silent (the class has no such line), 1 silent (no class chosen), 0 left to the hero (...), 0 of the hero's own that played anyway
```
The first 300 lines a session are logged one by one, then the minute's tally only. "of the hero's
own that played anyway" must stay 0; a `~hero` name after `PLAYS` on a taken line would be a bug.

### 7.5 The hero's exerts that played anyway: the resolver's one-speaker fallback (fixed, untested)

Live 2026-12-18 10:02-13:02 (bouts 38x): the tally's "of the hero's own that played anyway" was 1 to 6 a
minute; the lines: `b_exert_combat_dying~hero`, `_kill`, `_dash`, `_swing_double`, `_kick_injured`,
`b_exert_bite_damage`, `b_exert_land_hard_injured`, `_land_soft_injured`,
`b_exert_assassination_struggle_quiet`, all `~hero` both with a class voice and with silence.
[static, high] Before its speaker-by-speaker search the resolver looks the LINE up alone (`+0xAC83E0` ->
`+0xAC8160`, table `+0x181CA80`); for a line found there it searches that record's speakers
(`+0xAC8210`: 0x38-byte entries sorted by speaker at `+0x10`, count `+0x18`), and when the asked speaker is
not there **and the record has one speaker** (`+0xAC87C8`), it uses that one entry whatever the speaker.
Lines only the hero has therefore come back in his voice. **Fix** (`HeroVoiceGame.cpp`, `HeroVoice.h`
`IsHeroFile`/`MustSilence`): a line the mod took that comes back as a `~hero` file is asked again with
`genko_no_line` and the silent speaker; the resolver releases the found name and writes its own "not
found", so the caller plays nothing. The line's log says `...; the resolver's one-speaker fallback gave
the hero's own b_exert_...~hero+NN`, and the tally adds `N of the hero's own caught and silenced`; "played
anyway" must read 0.

## 8. The looks audited, the missing ones wired, the beard made honest (2026-12-18)

The owner (2026-12-18): "Beards in samurai maker don't do anything from what I can see." Then, after
the answer that the hero's model has one beard mesh: "A and B now also look at the looks and wire
the missing looks there's a lot missing and some looks are broken but a lot work." Branch
`feat/creator-looks` from `test/beta`. Tags as in section 7: **[log]** the live log of 12-18
(`tsushimavr.log`, 08:50-09:31) and bouts 380-383, **[code]**, **[guess]**.

### 8.1 The evidence

- **What is on the model** [log, 08:51:17]: `creator: head pieces' draw keys given to the head hide:
  1454 part(s) of 130 hair, beard, mask and head-piece group(s) of his model (5 not on it)` and
  `creator: 5 option(s) not on the hero's model, skipped by their rows: mask oni_1, mask oni_2,
  mask oni_3, mask oni_4, mask oni_5`. So every hair, beard, mask and head piece of the hero's 311
  mesh names is a group of his model except the five Oni masks. `appearance: probe: his model has
  958 groups`.
- **The outfit pieces** [log, 09:26:19]: `look hunter` with `hair kitsune` (153 outfit + 19 hair
  groups in the plan, every hair on the model) gave `the look on the hero ...: 4 group(s) to show,
  160 to hide, 8 of the plan not on this model`: **8 outfit names are not groups of his model**. Which 8 is not logged by name by the old build;
  the new census line names them (8.5).
- **Each piece shown** [log, 09:25-09:30, `creator: pieces of the look`]; a "part" is one sub-mesh
  at one level of detail (five levels: the counts go by five):

| Piece | Parts | Simulated |
|---|---|---|
| `hero_samurai_armor_legends_ash` / `_blood` / `_ink` | 10 / 5 / 20 | 0 |
| `hero_samurai_armor_footwear_all_ranks` | 10 | 5 |
| `hero_archer_armor_rank3` / `_rank2_3` / `_shared` | 64 / 28 / 75 | 35 / 10 / 40 |
| `hero_ronin_armor_rank_3` / `_rope_rank_2_3` / `_shared` / `_straw_cape` | 47 / 80 / 20 / 299 | 42 / 45 / 0 / 289 |
| `hero_ghost_armor_legend_raid` / `_rank3` / `_shared_all` / `_shared_rank2_3` | 40 / 10 / 41 / 84 | 30 / 5 / 25 / 45 |
| hairs (ronin, sakai, shimura, shimura ponytail, tsurimanako, kiba fudo, kitsune) | 5-10 each | |
| `hero_mask_kitsune` / `hero_tengu_mask` | 10 / 45 | 0 / 35 |

- **The body under a look** [log]: every `pieces of the look` line of 12-18 ends `the body's groups
  removed under it: body_feet, body_l_fore_arm, body_l_upper_arm, body_legs, body_lowerbody,
  body_r_fore_arm, body_r_upper_arm, body_shoulders, body_torso, underwear, underwear_belt`: the worn
  armour's removals stay under a look, so a look that does not cover them leaves holes.

### 8.2 The audit (the options before this branch)

| Row | Option | Pieces asked for | On the model | Seen in the log | Verdict |
|---|---|---|---|---|---|
| Hair | all 20 | one hair mesh each | all 20 | each `1 group(s) to show, 18 to hide, 0 ... not on this model`; 7 drawn per `pieces` | **works** |
| Beard | game's / shown | none / `hero_hair_beard` | yes | the probe: `hero_hair_beard_grp: shown` by the game | **broken (honest UI)**: the same look under two names |
| Beard | hidden | hides `hero_hair_beard` | yes | `beard hidden` applied | works, but the head is hidden in the player's own view: seen only in the preview |
| Look | Current armour | nothing | | `0 group(s) to show, 0 to hide` | **works** |
| Look | Samurai, Ash / Blood / Ink | the Legends piece + the boots | yes | 2 groups, 15-30 parts | **broken**: the Legends pieces are add-ons of 1-4 sub-meshes; shown alone the body is bare with holes where the worn armour removed it |
| Look | Hunter | archer rank 3 set | yes | 3 groups, 167 parts | works [guess: a whole set] |
| Look | Ronin | ronin rank 3 set + straw cape | yes | 4 groups, 446 parts | works [guess] |
| Look | Assassin | ghost legend raid + ghost rank 3 set | yes | 4 groups, 175 parts | works [guess] |
| Mask | game's / none | | | | works |
| Mask | Kitsune, Tengu | one mesh | yes | drawn (10, 45 parts) | **works** |
| Mask | Hashihime, Kiba Fudo, Menpo, Wolf, Skull, Fox, Cat, Kappa, Many-faced | one mesh | yes (the head keys line) | not cycled in the logs | works [guess] |
| Mask | Oni 1-5 | `hero_oni_mask_01..05` | **no** | `shown ones missing` (bout 354), skipped since | **broken: removed** |
| Helmet | game's / hidden | | | | works, but **no helmet to choose** |

**Missing** (on the hero's model, not offered): the story armours and their ranks (Ghost 1-3, Sakai
1-3, Samurai 1-3, Hunter 1-2, Ronin 1-2, the traveller's clothes 1-3 (`wandering_armor`), Kamakura
1-3, Sarugami 1-3 (`monkey_armor`), Broken, Mongol, Adachi, Ishikawa, Ryuzo, Pirate, the kimono,
Injured, the prisoner's clothes (`cangue`), Fundoshi), their themes (Ghost moss and Colossus; Sakai
Sparta, moss and raid; Hunter Seeker; Ronin crow, moss and raid; Samurai fire; Assassin fire; the
traveller's and the kimono's Ash, Blood and Ink), 27 more masks, and every helmet, hat and headband
(56 sets).

### 8.3 The beard: (a) honest now, (b) what a real beard swap would take

**(a)** The Beard row is now **On** (the game's own: the beard as the game shows it; key `game`),
**Off** (hidden; key `hidden`, the save's old key) and the beard-like pieces below. A save's old
`shown` is read as On (it was the same look). When the head is left out of the player's own view
(`head_view.txt`, the draw skips hooked), the page says `Beard: see it in the preview or a mirror.`

**(b)** Beard-like groups on the hero's model [the mesh names; on the model per the head keys line]:

| Group | What | Offered as |
|---|---|---|
| `hero_hair_beard` | the beard (one mesh, no styles) | On / Off |
| `hero_mask_half_menpo_beard` | a half mask (menpo) with a beard on it | Beard: Menpo |
| `hero_mask_half_menpo_mustache` | a menpo with a moustache | Beard: Moustache |
| `hero_mask_half_big_mustache` | a half mask with a big moustache | Beard: Handlebar |

The three are masks: chosen in the Beard row they hide the beard under them and every other mask
(as a Mask row choice does); with a mask chosen in the Mask row, that mask wins (two masks on one
face would clip). No other beard exists in `hero.xpps` (no `beard`, `mustache`, `stubble` or
`facial_hair` in its 311 names) [data, section 2].

**A real beard from another model** (research only):
- The candidates: the Mongols' `mongols_facial_hair_v1..v5` and `mongols_heavy_facial_hair_v6`
  (flavour options of the Mongol prefabs in `core_common`, LEGENDS-LOOKS 1.3), and the villagers'
  and named characters' beards (in their own packages, section 2). Each is a mesh **of another
  model**, skinned to that model's face joints.
- A group can only show what the model already has: `AddGroup` turns on a range of the model's own
  parts (`[def+0x90]`, fixed when the package is built). There is no call that adds another
  package's mesh to the hero's model [static, LEGENDS-LOOKS 1.1].
- Ways, from cheapest: (1) **a second pawn** ("puppet", section 2) of the Mongol or villager model
  with only its beard group shown, posed every frame from the hero's head joint (the face joints
  differ: the beard would follow the head, not the jaw); no spawn of a hero-like pawn is known.
  (2) **A child object** on the hero's head: a group's range can carry child objects
  (`[object+0x450]`, LEGENDS-LOOKS 1.1); attaching another model's mesh as a child needs the
  game's attach call and that model resident. (3) **The mod's own draw** of the beard mesh read from
  the game's memory at run time (no shipped asset), as the gadget renderer draws kunai: no game
  light or depth, so it would look pasted on (LEGENDS-LOOKS way 5).
- Verdict: not for the beta. The three half masks are the beard choices the model has.

### 8.4 What is built (`feat/creator-looks`; untested in the headset)

- **Look: 57 options** (the worn armour + 56 sets). Each set is named by its meshes' family; the
  ranks follow the names (`_rank1_2` belongs to ranks 1 and 2, `_shared_all` to all, `_rank3` to
  rank 3) [guess for each set until seen]. A look hides every outfit piece and shows its set, so
  nothing of the worn armour stays under it (no double sleeves).
  - **The Samurai, Ash / Blood / Ink / Fire** now sit on the Samurai armour's rank 3 set (base,
    boots, ropes, shirt, shoulders, thighs, the elite rank 3 piece) with the Legends piece on top:
    the Legends Samurai class is the Samurai armour with a theme [guess, from the part counts].
  - **Fundoshi** shows the body's own groups and the underwear (the only look that does; the worn
    armour had them removed). The other bare-skinned looks (Injured, the kimono, Prisoner) may
    show holes where the worn armour removed the body: creator.txt `set look <key> <meshes>` takes
    body meshes too, to try.
  - Not offered: `hero_ghost_cloak_rank2` and `_rank3` (the `_withsword` ones are, as the onryō
    always wears the sword [guess]) and `hero_samurai_armor_broken_shoulder_anim` (an animated
    piece, very likely the prologue's scene).
- **Mask: 38 options** (game's, none, 36 masks: every mask on the model but the three beard masks;
  the Oni masks dropped).
- **Helmet: 58 options** (game's, hidden, 56: every helmet, hat and headband on the model, a
  helmet with its crest or ropes where the names pair them). A helmet hides every other head
  piece. Not offered: `hero_samurai_rank2_helmet_rope` and `_rank3_` (ropes of a helmet not named
  with them).
- **Beard: 5 options** (8.3).
- **No "Sakai" in what the player reads** (the owner removes the Jin persona): the Sakai clan's
  armour, helmets, masks and hair are labelled **Clan** (Clan 1-3, Clan, Sparta / Moss / Raid, Clan
  crest); the save keys (`sakai_1`, ...) and the mesh names stay, so saves stay valid.
- creator.txt `set <row> <key> <meshes>` now for every row that shows meshes (hair, beard, look,
  mask, helmet), for an option that shows meshes of its own.
- Options none of whose pieces are on the model are skipped by their rows (as before), and now
  those **partly** on it are logged with the missing pieces.

### 8.5 The log lines (new)

```
creator: the hero's meshes on his model: 303 of 311 (the model has 958 group(s); the others are groups the mod has no name for)
creator:   the hero's meshes NOT on his model: oni_mask_01, ..., <the 8 outfit pieces>
creator: 5 option(s) not on the hero's model, skipped by their rows; 2 shown in part (pieces not on it)
creator:   options skipped (none of their pieces on the model): ...
creator:   options shown in part (the pieces not on the model): look ghost_2 (ghost_cloak_rank2_withsword), ...
creator: the look's groups: 9 shown, 14 hidden that were shown, 150 hidden already removed, 8 not on this model (lists follow)
creator:   shown by the look: samurai_armor_base_rank_1_2_3, ...
creator:   hidden by the look (they were shown): sakai_armor_rank3, ...
creator:   NOT on this model: ...
creator: the game's own pieces now (no row of the look decides them): 7 outfit group(s) shown, 3 hair, beard, mask and head piece(s) shown, 11 body group(s) removed
creator:   the outfit the game shows: ...
creator:   the hair, beard, mask and head pieces the game shows: ...
creator:   the body's groups the game removed: ...
```
(The numbers above are examples.) A list longer than a log line goes on in `(2 of 3)` lines. The
last block is logged when the game's own pieces change, at most every 2 s: with the Look row on
"Current armour", changing armour in the game's own gear menu logs **the game's true set for that
armour and rank**, which is how the guessed sets get checked (and fixed with `set look`).

## 9. The hero's grunts and breaths, and the class's efforts (2026-12-18, `feat/creator-sounds-2`)

Round 2 of the owner's ask (section 7). Tags as in section 7; **[data]** here = the sound packages
`common_sound`, `single_player_sound`, `init_sound` and the banks inside `core_common`, read with a
throwaway reader (HIRC objects, their parent and output-bus fields, the init bank's bus tree and
event-name table); names and ids only, no audio decoded or copied. Bus and bank names were found by
matching their Wwise ids (FNV-1 of the lower-case name) against words: a match on a natural word
is near-certain; event names were not needed.

### 9.1 Correction: round 1's "grunt layer" is the horse

- The layer `0x02141B55` (the only `character_exertion` user in `common_sound`) sits in the actor-mixer
  `0x09FEC670`, routed to the bus **`horse_vox`**; its parent `0x26753E59` is routed to **`horse`**,
  and its two siblings to **`horse_footsteps`** (828 sounds) and **`horse_movement`** (143). The bus
  tree: `master_audio_bus < 1270D8D8 < hdr < 5CDC4B35 < horse < horse_vox | horse_footsteps |
  horse_movement` [data, high]. The 51 events are the horse's (neighs, breaths, hooves, tack); the
  three 14-slot tables in core_common at `+0x430B880..` that point at them are horse sound sets
  (one per horse model [guess]). **Nothing of it is dropped**; its layer event `0xD8314EB4` is watched
  to prove it in the log (`grunts: event 0xD8314EB4 (horse: ...)`, on the horse's object).

### 9.2 Where the hero's vocal sounds are

- The voice bus tree [data]: `voice < BBDD7241 < AF0B31BA <` one bus per kind of character: the
  hero's `5329468C` (`bark_hero`, `exert_hero`), the NPCs' `8921C4B9` (`exert_npc`, `bark_npc`), the
  enemies' `AA664798` (`exert_enemy` with `exert_mongol`, `exert_oni`; `bark_enemy` ...), the
  townsfolk's `71E9F3CF` (`exert_ped`, `bark_ped`), and **`breathing`** (`0E398E4D`, shared).
- The bus `exert_hero` holds only **voice-file players**: 4 sounds whose codec (id 8) is Wwise's external
  source (the game hands the `.wem` at post time): that is how the hero's exert lines
  (`b_exert_breathe_cold~hero`) play, and the line resolver hook (section 7) already decides those.
- **The hero's in-bank vocals are a bank of their own inside core_common, named `hero`** (Wwise id
  `0xBE8866A9` = FNV("hero"); 15 events, 129 sounds, 76 media; always loaded, story and Legends):

| Event | Plays | Bus | Kind |
|---|---|---|---|
| `0x8000A271` | switch `hero_player` (local/remote) -> 7 takes each (8-11 KB Vorbis: short) | the hero's voice bus `5329468C` | **effort: dropped** |
| `0x6D0BA721` | layer, 30 sounds, `character_exertion` | `breathing` | **breath: dropped** |
| `0x53FBFBA5` | 18 sounds | `breathing` | **breath: dropped** |
| `0xACBA3B79`, `0x4D89B393` | 19 sounds (the same media as the two above), +1 | `BBDD7241` (voice) | **breath: dropped** |
| `0xA5FF3043`, `0x87EA284F`, `0x1625045B`, `0xC1119E5E`, `0x3BDED431` | Break / Stop of the above | - | stop: kept |
| `0x4EB49153` | 18 sounds | `4F89FAA7` (not in the init bank's mix tree) | other: kept |
| `0x2E150CAF`, `0x659941B8`, `0x749F3D12`, `0xB1F83F41` | 10, 9, 5, 6 sounds | `2D6A1D7C`, `A54C2016` (non-voice tree `743FAFF0`) | foley: kept |

- Who posts them [static, data]: the effort `0x8000A271`'s game name hash is in core_common 4 times
  inside script bytecode; the foley events sit in animation sound tracks (beside other events).
  **Not known**: whether the game posts `0x8000A271` on every swing, hit taken, jump and roll, or only
  in scripted moments; the hero may simply have few in-bank efforts. The log answers it (9.4).

### 9.3 The class's attack efforts: can story load `legends_mode_sound`? Not today

(Later the same day: steps (b)-(e) read and built behind creator.txt `classsounds on`, shipped off,
with the runtime limit check the reading showed is needed: section 11.)

- The class effort is `0x0F446139` in `legends_mode_sound.sprig` (53.1 MB: media 51.6 MB resident,
  722 events, two music banks), loaded only by the audio manager's request in a Legends session
  (docs: the research branch `research/legends-sounds`, LEGENDS-CLASS-SOUNDS.md). Its game name hash
  also sits in a core_common animation sound track (`+0x6810CD8`, `+0x6810D98`): so an animation the
  story may play could post it, and it would find no event. The watch logs it if it is ever posted.
- **Why not built today:** (1) the only loader the mod has (oni.txt `bridge_load`, LEGENDS-BRIDGE.md 6)
  has **never sent a request in any bout** (bouts 369-386: only `bridge_load's guard: PASSED` at start);
  its first run is a flat throwaway-save test still waiting. (2) It takes `m_lm_*` mission packages
  (category 29) only; a sound package is category 0x23, the same category as the audio manager's own
  `single_player_sound`, and how the resolver (`+0x91CE00`) treats two category-0x23 packages from two
  requests is not read. (3) 720 HIRC objects and 26 media are in both the story and Legends banks:
  Wwise's handling of an object id loaded twice by two banks is not confirmed. (4) The bank's
  containers test the state `legends_mode` (off in story) and the switch `hero_player`. (5) +53 MB
  resident for 5-6 takes per class. On beta day that is too much unknown for a sound.
- **What it would take** (in order, each its own test): (a) run `bridge_load m_lm_soul_link` once
  flat in a throwaway save (the loader's first run); (b) a read-only probe at the bank load handler
  `+0x5B3A60`'s return logging each bank id loaded; (c) allow `legends_mode_sound` (hash
  `0x394B4DE1C683CEA9`) as a bridge package with category 0x23, no save change (a sound package
  writes nothing), held while a class is picked, dropped at quit; check `0xA3A71033`, `0x6629D485`
  in the probe; (d) on the hero's object, `SetSwitch(hero_player 0xED107B4B, local 0xF44F784A)` and
  `SetSwitch(hero_legends_archetype 0xC06D339E, warrior 0x24BAA909 | hunter 0x2809035F | strategist
  0xCFCB35A7 | assassin 0x58936136)` (`gamesound::SetSwitchNow`); (e) in `herogrunts::DropPosted`,
  where the hero's effort `0x8000A271` is dropped with a class chosen, post `0x0F446139` on the same
  object (`gamesound::PostEvent`, the mod's own: not re-dropped). About a day with the tests.

### 9.4 What is built (untested in the headset)

- `src/game/HeroGrunts.h` (pure; samurai_creator_selftest): the 24 watched events with their kind;
  creator.txt **`grunts off`** (the default, also with no word: the hero's effort and breath events
  dropped), **`grunts breaths`** (only the effort dropped, his breathing kept), **`grunts on`** (the
  game's own). Stops, breaks, foley, voice files, the horse and the class effort are never dropped.
- `HeroVoiceGame.cpp` (`herogrunts::`): the drop, in the PostEvent hook GameSound.cpp always installs
  (beside the shield's clash drop). `SamuraiCreatorGame.cpp` hands it creator.txt's word.
- The log:

```
creator: creator.txt read: ON; ...; the game's hero voice: all (...); the game hero's grunts: off (the game hero's efforts and breaths dropped); ...
grunts: the game hero's efforts and breaths: off (...); 24 event(s) watched at PostEvent (each logged the first time it is posted, a 60 s tally); the onryō's own efforts: silence (no class chosen)
grunts: event 0x8000A271 (effort: the hero's effort (...)) posted on object 123456: DROPPED (the first time this session)
grunts: event 0x659941B8 (foley: the hero's foley (...)) posted on object 123456: kept (the first time this session)
grunts: the hero's effort dropped with a class chosen: the class's own effort (0x0F446139, legends_mode_sound) is not loaded in story, so silence (...)
grunts: in 60 s the watched events: 12 dropped (8000A271 effort x9, 6D0BA721 breath x3), 41 kept (659941B8 foley x30, D8314EB4 horse x11)
```

- **If grunts are still heard**: they are not these events. Add `sound_probe.txt` (any text) for one
  bout: every event's first post is logged (`soundprobe: first time: ... event 0x........ object N`);
  the hero's object is the one the `grunts:` lines name; the new ids go into sound_block.txt live,
  then into `kWatched`.

## 10. The Legends heads (2026-12-18)

The owner (2026-12-18): "Sounds work, we need to pull legends heads and add that to the samurai
creator". Branch `feat/legends-heads` from `test/beta`. Sources: the player's own packages, read
only: `gapack_misc_h.psarc` (it holds exactly `hero.xpps` and `heroine.xpps`) and
`gapack_meshes.psarc` (2370 mesh names) unpacked with the MIT-licensed UnPSARC already in
`C:\Apps\_tools` into a scratch folder (the old unpacked copies in `C:\Apps\_tools` are gone);
the pinned exe (capstone); the game folder's logs of 2026-12-17 (`tsushimavr.8.log`,
`tsushimavr.9.log`: the appearance probe's only runs). Only names, hashes, counts and offsets are
written here. Tags: **[data]** the packages, **[static]** the exe, **[live]** a log, **[guess]**.
Clean room: no outside source was needed.

### 10.1 Where the Legends heads are

- **Legends has two player models, no more.** `+0x79C140` picks the hero's model package; in a
  Legends session `+0x8EF910(gender)` gives only `heroine` (gender 1) or `hero` [static,
  re-read: `79C156..79C181`]. The four classes are those two models wearing class gear
  (JIN-APPEARANCE 2). So **a male Legends samurai has the hero's own face** (`hero_head`, the only
  head of `hero.xpps`): there is no male Legends face to pull [data: no other head mesh is a group
  of his model, 9.2].
- **The heroine's head** (`heroine.xpps`, her model only): one face `jpf_01_head`, **six eyebrow
  sets** `jpf_eyebrow_chenlynn / _chungcharlet / _kawamurachihiro / _linchristine / _misawayoko /
  _takahashialpha`, and **ten hairs** `jpf_01_hair`, `jpf_01_hair_02 .. _05`, `jpf_02_hair`,
  `jpf_hair_tomoe`, `jpf_ikeda_hair`, `jpf_hunter_hair`, `samurai_guardian_kaede_hair` (each
  `<name>_grp` is in her group index, 9.2) [data]. That is the "Legends head" a player would pick.
- **The Legends head gear on the hero's model:** the Legends helmets, crests and straw hat
  were already offered (Helmet row: "Legends", "Elite legend", "Straw legend",
  the Kamakura and Clan crests) [code]; **the five Legends Oni masks were not** (9.3).
- **Her model is resident in story.** Both probe runs of 2026-12-17 in a plain story session (no
  `bridge_load`, Legends byte 0): `appearance: probe: 3 hero model(s) registered; the heroine's IS
  loaded in this session` (`hero`, `young_hero`, `heroine`) at 13:25:04, 13:26:27, 13:29:48 and
  13:42:46 [live]. JIN-APPEARANCE's main unknown for the woman option ("her model is not loaded in
  story") is answered: it is.

### 10.2 The group index in a package, and the census

Each model package carries its group index as 16-byte rows `{u64 GameHash("<name>_grp"), u64
offset of the group's record}`, the same index `FindGroup +0x58D4E0` searches in memory
(LEGENDS-LOOKS 1.1). Found from a known hash (`hero_head_grp` at file `+0x13E40`) and bounded by
the rows' offsets: **`hero.xpps` `+0x13AD0`: 958 rows**, the same count as the live line `appearance:
probe: his model has 958 groups` [data = live]; **`heroine.xpps` `+0x146470`: 190 rows** [data].

Against the 2370 mesh names (each tried as `<name>`, and without `hero_` / `heroine_` /
`heroine_hero_`):

| | Result |
|---|---|
| Groups of his model with a known name | 309 of 958 (the rest are unnamed: no mesh file of that name) |
| The creator's 311 names (`kHeroMeshes`) on his model | 297: **not** the 5 `hero_oni_mask_0N`, the 8 `hero_adachi_costume*`, `hero_ghost_mask_prop` |
| Under another name | `oni_mask_01 .. _05` and `adachi_costume_boots / _bottle / _chest / _hands / _pants / _skirtarmor / _thightcovers` (the mesh's `hero_` dropped in the group's name) |
| Every other named group of his model | already in `kHeroMeshes` |
| The heroine's face, brows, hairs (`jpf_*_grp`) on his model | **none** (and the live probe, which looks for `jpf_01_head_grp`, `jpf_01_hair_grp` and `jpf_hair_tomoe_grp` and logs only those found, logged none of them) [data + live] |
| Her masks | keep his group names (`hero_mask_half_fox_grp` and the other half masks, `oni_mask_01..05_grp`) [data] |

This matches the live lines exactly: `5 option(s) not on the hero's model ... mask oni_1 ..
oni_5` and the Adachi look's `8 of the plan not on this model` (section 8.1).

### 10.3 Built: the Legends Oni masks (`feat/legends-heads`; untested in the headset)

- The Mask row has five more options at its end, **Oni 1 .. Oni 5** (keys `oni_1..oni_5`), each
  the group `oni_mask_0N` (the Legends gear `HeadOniMask01..05`, slot `ArmorMaskFull`,
  `docs/armour-catalogue.csv`). The same path as every mask: `AddGroup` / `RemoveGroup` by name
  hash, kept per save slot in `tsushimavr_look.json`, re-applied after the gear refresh.
- `kHeroMeshes` names the five by their groups (`oni_mask_0N`, not `hero_oni_mask_0N`), so the
  mask choice hides them, the census counts them, and **the head hide gets their draw keys**
  (`PublishHeadKeys` reads every mask group's parts by these names): an Oni mask is left out of
  the player's own view like any mask [code; the keys are read live].
- Appended: the saves' keys and every other option's place stay. Nothing else of the creator
  changed (the Sounds and voice code are untouched).
- **The Adachi look (not built, a creator.txt line to try):** its 8 pieces were asked for by their
  meshes' names. Without a build:
  `set look adachi adachi_costume_boots adachi_costume_bottle adachi_costume_chest adachi_costume_hands adachi_costume_pants adachi_costume_skirtarmor adachi_costume_thightcovers`
  (the base `hero_adachi_costume` has no group under either name: very likely the base is the
  other seven together [guess]).

### 10.4 The heroine's head on the creator: the ways

| | Way | Verdict | Why |
|---|---|---|---|
| (b) | Her head as groups of the hero's model | **Not possible** | Her face, brows and hairs are not in his 958-row index [data] nor found live [live]; a group can only turn on the model's own parts (8.3) |
| (a) | **Swap the whole hero model** to `heroine` at `+0x79C140` (as Legends does), her head rows on her model | **Possible, not safe today** | Resident in story [live]; the game's own decision point [static]. But see below |
| (c) | A second pawn of her model posed from the hero's | Not today | No spawn of a hero-like pawn known (section 1, "a clone pawn") |

**Why (a) is not built for the beta** (each from the code, not a guess):

1. **The VR body ignores her rig.** `HeroRig.h` `RigFilter::Note` takes a pose job as the hero's
   only at 655 joints (or the young rig's 634 while the flashback is ahead); her 658-joint job
   is `Use::Ignore`, so the eye, arms, legs, fingers and weapons all stop and **the headset falls
   back to the game's chase camera**. The "another rig" view (`Check`) takes joint 18 as the head;
   on her rig joint 18 is a face joint (her skull is 15, her head 16; `Appearance.h kRoles`).
2. **Every joint number of the mod is the hero's.** 32 lines naming `655` or `kGrownJoints` in 16 files, and the joint
   constants of the IK, fingers, legs, head hide, near cull and weapons in about 44 files. The fix
   is known (JIN-APPEARANCE 3: one role map, `appearance::MapRoles`, read under every solver; 79
   of 83 roles on her rig by name, the 4 missing are optional foot helpers), and is a day-plus of
   mechanical change across code that other agents are editing today (sign hand poses, Iai, the down).
3. **The creator's looks are his groups.** Her index has 190 rows against his 958; the story
   armours, his hairs, helmets and Legends class sets (`hero_*`) are not hers. Her masks keep his
   names, so the Mask row would work on her; the Look, Hair, Helmet and Beard rows would not.
4. **When it applies:** `+0x79C140` is read at the hero's spawn (`+0x7072BD`) and by one case of
   the state machine `+0x91A3A0` (it swaps `[this+0x200]` when the pick differs) [static]; what
   starts that case is not read. So a swap shows at the next load or respawn at the earliest, not
   live in the preview.
5. Unknowns: story code that expects the hero's model (cutscenes film the hero; her 66 face joints
   get no facial animation from his scenes [guess]); whether anything saves the model (nothing
   found; the Legends gender word `[+0x1CF52B0+0x2814]` is never written by this plan).

### 10.5 The plan for "a Legends head" (the woman option), in order

1. **The role map under the VR body** (JIN-APPEARANCE 3), on the hero first with no visible
   change: `RigFilter` accepts a rig whose `Classify` is `Remapped`; every joint constant read
   through the map. Selftests per subsystem with both rigs' tables. Large; after the beta.
2. **The swap**, behind a creator.txt word (`body heroine`), off by default: hook `+0x79C140` to
   return `heroine` (`0x656200C58322`) while chosen and `+0x79C280("heroine")` is non-zero; else
   the game's own. The save's `body` field (always `hero` today) carries the choice. First in the
   VR menu's yard save, never a player's save until seen working.
3. **Her Head rows:** Face (one; the brows: 6), Hair (10), from 9.1; her head hide keys by her
   group names (`PublishHeadKeys` with her list); the rows that are his groups hidden or swapped
   for her own (her Legends outfits: Hunter, Samurai Ash/Blood/Ink, Ronin 2, the guardian).
4. The probe (`appearance.txt probe`) already logs which models are registered; add her rig's
   `MapRoles` verdict live once the swap runs.

### 10.6 The log lines (no new line; the existing ones now read)

```
creator: the hero's meshes on his model: 302 of 311 (...)        # 297 before: the Oni masks found
creator:   the hero's meshes NOT on his model: adachi_costume, adachi_costume_boots, ..., ghost_mask_prop
creator: 1 option(s) not on the hero's model, skipped by their rows; 0 shown in part (...)
creator:   options skipped (none of their pieces on the model): look adachi   # was: mask oni_1 .. oni_5
creator: head pieces' draw keys given to the head hide: N part(s) of 135 ... group(s) of his model (0 not on it)
creator: pieces of the look ... oni_mask_01 ...                   # when Oni 1 is picked
```
(Expected values from the data, untested. Live on 12-17: `1454 part(s) of 130 ... (5 not on it)` and
`5 option(s) not on the hero's model ...: mask oni_1, ... oni_5`.)

## 11. The class's own efforts: a second sound package beside the story's (2026-12-18, `feat/class-sounds`)

Step 9.3 (b)-(e), read in the exe (read-only copy, md5 `9cdf2ca5...`, pefile + capstone). Tags as in
section 7. The question 9.3 left open: **can a second category-0x23 package sit beside the story's, and
how does the resolver treat two?** Answer: it depends on a per-category limit that is set at runtime,
and the order of the requests decides who loses. So it is built behind a runtime check that refuses
whenever the limit would make anyone lose.

### 11.1 How the resolver counts packages [static, high]

- `+0x91CE00` (the resolver behind `+0x91E6C0`) walks the registered requests in their list order
  (`[requests+8]`, next at `+0x28`). For each entry `{hash, category, state}` not already wanted, it
  counts it in a per-category counter (`u16[36]` on its stack, `[rbp+0x70]`) and compares that counter
  with a **per-category limit** `u16[36]` at **`+0x1CF3E82`** (`+0x91D3F4`: `lea rdx,[limits]; cmp
  r10w,[rdx+rcx*2]`). At the limit, or with the category's bit in `requests+0x78` (busy), the entry
  fails.
- **All or nothing:** a failed entry rolls back the whole request's entries (`+0x91D667`..`+0x91D7F4`)
  unless the request's byte `+0x5E` is set; `NewPackReq` (`+0x91DFD3`) zeroes it. So a request that
  loses one entry loses all of them.
- **The order:** `RegisterReq +0x91C5D0` keeps the list sorted by priority `+0x58`, lowest first (then
  the float `+0x50`, then the sequence `+0x54`). The audio manager's request (`[+0x20B6AD0 + 0x160]`,
  made at `+0x5B94D3` with **priority 3**) holds `init_sound` (0xF), `common_sound` (0xA) and the mode's
  package (0x23). ENSURE's request and `bridge_load`'s use **priority 1**.
- **What that means:** a request of ours with priority 1 holding `legends_mode_sound` (0x23) would be
  counted FIRST. With a limit of 1 for category 0x23, the audio manager's request would then fail
  whole: `init_sound`, `common_sound` and `single_player_sound` all unwanted, and the resolver would
  unload them. With priority 8 (after 3), ours is the one that fails, harmlessly.
- **The limits are runtime data:** the static init `+0x2CB9D..` zeroes them (the pool config
  `+0x1CF3E80`, 0x4A bytes: a byte, a byte, then the 36 limits), and no rip-relative writer exists; they
  are filled through a pointer from data [guess: the packman file]. The pack loader's step
  (`+0x9A09BC`) checks the same limits (`[pool+2+cat*2]` against a per-category count at `+0x10C`).
  **Not known statically: the value for category 0x23.** The game only ever wants one 0x23 package at a
  time, so 1 is likely [guess].
- After the per-request pass, the resolver subtracts the kept packages from a copy of the limits
  (`+0x91D87C`..) to know how many to unload first; in story an unwanted category-0x22 package is kept
  (in Legends 0x20) (`+0x91D9E9`): nothing special for 0x23.
- Only the audio manager's three variants (`+0x5B7480`, `+0x5B77A0`, `+0x5B7910`) add category-0x23
  packages (all AddPackToReq callers read). No code waits on bit 35 by a constant (`bt rax, 0x23` at
  `+0x6264EC` and `0x800000000` at `+0xBA891E` are other flags); a mask built from `1 << category` was
  not ruled out.

### 11.2 The other unknowns [guess]

- **Wwise and the 720 shared objects:** whether `LoadBankMemoryView` keeps the copy already loaded
  (reference-counted) when the Legends bank holds ids the story bank holds is not confirmed (the
  Audiokinetic SDK pages refused the fetch; community answers do not settle it). The expected Wwise
  behaviour is to keep the first copy; the risk is in the unload (the drop) if it is not so: those 10
  shared events silent until the next warp. Not a crash [guess].
- **Memory:** about 53 MB resident; which heap a package comes from was not read. A failed allocation's
  path was not read.
- **Who posts `0x0F446139`:** still open (its name hash sits in a core_common sound track). The build
  posts it itself in place of the hero's effort, and skips its own post when the game just posted it.

### 11.3 What is built (`feat/class-sounds`; untested, shipped off)

creator.txt **`classsounds on`** (development; absent = off; needs the creator on, `sounds` on, and
`grunts off` or `grunts breaths`, the default `off` included):

1. **The check** (each try, game thread): the bridge's guard (every pack-request callee by its bytes);
   the limits found twice by their bytes (the resolver's `lea` and the pack loader's pool config, which
   must agree); the audio manager and its request found through the warp's call to `+0x5B7480`, whose
   bytes hold `+0x160`; the pack table lists `legends_mode_sound.sprig`; the mode byte 0; ENSURE's flow
   test; the audio manager's request registered, in the list, holding `single_player_sound` with
   category 0x23 and a priority below ours; **the runtime limit of category 0x23 at least the other
   requests' distinct 0x23 packages + 1** (`SlotFree`). Any failure: REFUSED, nothing sent, one line
   with the limit and the other packages.
2. **The request:** `NewPackReq(requests, 8, 0.0)`, our reference, `RegisterReq`, the deduplicating
   `AddPackToReq(hash 0x394B4DE1C683CEA9, category 0x23)`. No save backup (a sound package writes
   nothing; the mode byte is never touched). Held while a class is chosen; dropped (our reference given
   back, the game's destructor checked by its bytes) when the class or the word goes, or for good when
   the mode byte changes. Status every second for 30 s, then every 10 s: our entry, bit 35, our node in
   the resolver's kept list beside the story package's node (pack byte `+0xB9`, loader state `+0x64`:
   raw values, compared), the limit.
3. **The effort:** when the game hero's effort `0x8000A271` is dropped (`grunts`), the object is noted;
   the next image (game thread) sets `hero_player`=local and `hero_legends_archetype`=warrior | hunter |
   strategist | assassin on it and posts `0x0F446139`. Wwise's playing id says whether it played (0:
   the event not loaded). The first 20 posts are logged one by one, then a 60 s tally.

### 11.4 The log lines

```
classsounds: the pack resolver's category limits +0x1CF3E82 (at its place), the pack loader's pool config +0x1CF3E80 (at its place): they agree; the audio manager +0x20B6AD0 and its sound package chooser +0x5B7480 (at its place; its bytes match (its request at +0x160)): the class sounds' pieces FOUND
creator: creator.txt read: ON; ...; the class efforts (classsounds): ON (development: ...); ...
grunts: the class efforts (creator.txt `classsounds`): ON, the class hunter (the Hunter)
classsounds: the Legends sound package WANTED: asked for on the game's thread once every check passes ...
classsounds: legends_mode_sound REFUSED, nothing asked for: no free category-0x23 slot (the game allows no second category-0x23 package (its limit is taken); the limit of category 0x23 1, ...)
classsounds: legends_mode_sound: REQUEST SENT (...): request ... (priority 8, after the audio manager's 3; ...), entry 0 (hash 394B4DE1C683CEA9, category 0x23); the limit of category 0x23 2, ...
classsounds: legends_mode_sound held +1.0 s: our entry in the request (state 6; ...); category 0x23 bits PENDING|clear (...); the resolver keeps ours: YES|no (...), the story's single_player_sound: kept (...): the same state|not the same state; ...
classsounds: legends_mode_sound looks LOADED 4.0 s after the request (...)
grunts: the class effort 0x0F446139 (hunter (the Hunter), value 0x2809035F) on object N: PLAYED|NOT played (...) (playing id ...; switches hero_player=local set, hero_legends_archetype set)
grunts: in 60 s the class efforts: 9 asked (...), 9 PLAYED, 0 not played (...), ...
```

**The first run tells the limit.** If REFUSED with the limit 1, the class efforts cannot sit beside the
story's sound package through category 0x23 without starving it: the next idea would be another
category with room (the bank handler only special-cases 0xF), which needs its own reading first.

## 12. The Head view, the role map, the heroine body (2026-12-18, `feat/head-row`)

The owner (2026-12-18): "I just looked at samurai and expected a head menu" and "Build outstanding
items". All of this is untested in the headset; the logic is under selftests.

### 12.1 The Head view [code]

- The Samurai page's first view: **Head** (a link), Look, Mask, Helmet, Sounds, Reset. **Head** opens
  the Head view: **Hair** (20), **Beard** (On, Off, three beard masks), **Band** (game's, none and the
  10 headbands), **Back**. Every opening starts at the first view.
- What the hero's model has for a head (the census, 10.2): one face (`hero_head`), the hairs, the one
  beard, the headbands, the masks and the hats. **No scar, tattoo or second face is a group of his
  model**, so the Head view says "one face on this body". The bands were Helmet row options; they
  are the Band row's now, so a band goes with any hair and with a hat. An old save's band in the
  Helmet row comes back as the Band row's, with the helmet hidden (as it was).
- On the heroine's model (11.3) the Head view shows her **Hair** (10 styles) and **Brow** (6 sets,
  numbered: their meshes are named after people) and Band; her one face is never touched.
- The head hide gets her face, brows and hairs' draw keys too (`PublishHeadKeys` reads both lists).
- The save: rows `band`, `brow`, `her_hair` added to each look in `tsushimavr_look.json`; version 1
  stays (an older build ignores the new keys).
- **Superseded the same day by the heroine wiring** (docs/FEMALE-SAMURAI.md 7.5): on her body the
  Hair and Beard rows read her own lists (Hair 1..10, Brows 1..6), so her Head view is Hair, Brows,
  Back; the `brow` and `her_hair` rows are no longer shown (kept so a save with them reads; a pick of
  them moves to her Hair/Brows at the body change).

### 12.2 The role map (`RigMap.h`, `RigMapGame.cpp`, the pose hook) [code]

- Instead of changing every fixed joint number (~44 files), the pose hook runs the whole VR body on
  a **copy of the worn rig in the hero's order**: `Gather` puts each joint at his number by its
  name's hash (590 of her 658 are his names), `PoseHero` (the old body of `OnModelPoseDone`) edits
  the copy, `Scatter` writes each shared joint back at her number; her own 68 joints (her face, her
  forearm twist chains, her shoulder helpers, her last joint 657) move as the role joint of the
  innermost subtree block holding them moved (`kHeroineBlocks`, from docs/FEMALE-SAMURAI.md 1.4: her
  face her head, 657 her chest, the twist chains her upper arm or forearm); his 65 own joints are
  stood in by the nearest shared joint and never written. The mod's own ranges ("10..590") stay
  his: they run on the copy, in his order, so her blocks never have to be one range.
- `RigFilter` takes a job of the mapped rig's count as the body's (`Use::Mapped`), only while a map
  is armed. A map is armed only with `body heroine` set, the hero's own rig names read earlier in
  the run, and every needed role found at his number (`Usable`); else REFUSED with the reason.
- **Not covered** (they read the hero's palette by his numbers outside the pose hook, so on her rig
  they read her joints at his numbers): `GrassTouchGame.cpp` (his feet), and the readers of the
  hero's `[pawn+0x278]` in `BloodGame.cpp`, `GashGame.cpp`, `MoveSolveGame.cpp`, `RescueGame.cpp`,
  `KanashibariGame.cpp`, `DeathProbeGame.cpp` (to check one by one: most read enemies). Fixed 655
  checks outside the hook: `CameraProbe.cpp` (airborne, riding, rope, the right-eye hold: fine, the
  copy is 655), `DecapGame.cpp`, `Dismember*.cpp/.h`, `HitReact*.cpp/.h`, `DeathProbe*`,
  `RagdollRig.h`, `ReinAttachProbe.h`, `SpiritStart.h`, `StoryStampGame.cpp`, `ForearmTwist.h`
  (comments), `Appearance.h`.
- What it does not give the female body: her own proportions (the solvers use his lengths; both
  rigs share the body's rest places, JIN-APPEARANCE 2.3), any motion of her face joints but the
  head's, his arm and leg helper joints' motion on her (she has none of those names).

### 12.3 The heroine body (`body heroine` in creator.txt, not by default) [code + static]

- `+0x79C140()` (no argument) returns the hero model's package hash; its only callers are the
  hero's spawn `+0x7072BD`, the respawn path `+0xA6C46F` and the hero refresh state `+0x91A8C0`
  [static]. The hook returns `heroine` (`0x656200C58322`) when the game picks `hero`, `body heroine`
  is set, her model is registered (`appearance::ModelRegistered`, the +0x79C280 list read, nothing
  called) and `rigmap::SwapReady` (his rig read, no refusal of hers in this run). So she shows at
  the next load or respawn, never on the first spawn of a run; young_hero is never changed.
- If her rig does not map at her first pose, the refusal is logged, her jobs are ignored (the
  headset falls back to the game's camera for that life) and the next spawn is the hero's again.
- Unknowns (the female-samurai research owns them): her outfits (his armours are not her groups),
  her voice, cutscenes, any story check on the hero's model.

(Round 2, the owner: "make a bridge like we did before so it doesn't matter what mode we are in". The
pack request above is kept as `classsounds pack`, for comparison only; `classsounds on` is now 11.5-11.9.)

### 11.5 How a bank gets into Wwise [static, high]

- The game never calls a by-name `LoadBank`. Its bank resource handler `+0x5B3A60` (a no-op profiler
  call `+0x3A3F40` first) calls **`AK::SoundEngine::LoadBankMemoryView(data = [res+0x20], size =
  [res+0x28], &id)`** at `+0x5B3A7E` and keeps the id at `[res+0x30]`; the unload handler `+0x5B3C30`
  calls **`UnloadBank([res+0x30], [res+0x20])`** at `+0x5B3CBE`. The bank bytes are the package's own
  memory (a view: they must stay until the unload). `[res]` is the owning package, `[pack+0xB8]` its
  category; `[res+0x18]` the resource's name hash.
- Both are **exports of the exe** (it exports Wwise's API by its C++ names), so the mod resolves them
  with `GetProcAddress`, no pattern needed: `?LoadBankMemoryView@SoundEngine@AK@@YA?AW4AKRESULT@@PEBXKAEAK@Z`
  = `+0xF1FFB0`, `?UnloadBank@SoundEngine@AK@@YA?AW4AKRESULT@@KPEBX@Z` = `+0xF26FA0` (Wwise 2019.2's
  signatures: `(const void*, AkUInt32, AkBankID&)` and `(AkBankID, const void*)`; `LoadBankMemoryCopy`,
  the callback overloads and the by-name ones are exported too). `LoadBankMemoryView` reads the bank id
  from BKHD (`+0xF414F0`), queues the load to the bank manager's thread and waits: a synchronous call,
  fine from any thread but the sound engine's own.
- **The engine and an id it already has** (`+0xF43AF0`, the HIRC loader: one case per object type
  through a jump table at `+0xF43BD8`; the sound case `+0xF43D07`): it reads the object (`+0xF3F510`), looks
  its id up in the object index with a reference taken (`+0xF3CCD0`); if found, it either keeps it as it
  is or re-initialises it from the new bank's data (`+0xF96790` with a "reload" flag 1; which of the two
  depends on bits of the node's flags `[node+0xE4]` & 0x7C / bit 7, not named here); a new id is created
  (`+0xF960A0`) and initialised (flag 0). Either way the object goes into this bank's list (`[slot+0x50]`,
  count `+0x58`), which is what the unload releases: an object two banks hold stays until both are gone.
  **Our bank never takes that path:** none of its 58 object ids and none of its 22 media ids is in any
  story bank (single_player_sound, common_sound, core_common's banks, init_sound: checked).

### 11.6 Where the bytes are: the archive, the package, the banks [data, high]

| Layer | Layout (traced) |
|---|---|
| `cache_pc/psarc/gapack_misc_l.psarc` (1.43 GB) | **DSAR**: `"DSAR"`, u32 version `0x00010003`, u32 chunk count (8382), u32 header size (`0x20 + 0x20 x count`), u64 total; chunks `{u64 out offset, u64 file offset, u32 out size, u32 file size, u8 kind}` (3 = a raw LZ4 block, 0 = stored, 254 = padding); 256 KB out each |
| inside it | **PSARC** (big-endian): `"PSAR"`, version, `"zlib"`, TOC size, entry size 30, 495 entries, block size 64 KB, flags 14; entries `{MD5 of the name, u32 first block, u40 size, u40 offset}`; then u16 block sizes (0 = a whole raw block) |
| entry #470 | `/legends_mode_sound.sprig.xpps` (MD5 `f5cd26b2ca454b03fb109e2302d0c33f`): 53 092 236 bytes at 1 286 209 536, **every block stored raw**; 203 LZ4 chunks of the DSAR cover it |
| the package | **KCAP**: `"KCAP"`, ..., u32 `+0x28` data start (`0x18C`), u32 `+0x2C` data size; at `+0x2A4` the package's own name hash (`0x394B4DE1C683CEA9`, legends_mode_sound.sprig); 0x40-byte resource records from `+0x4A4`: `{u64 resource name hash, u32 offset from the data start, u32 0, u32 size, ...}` (the bank resource's `[res+0x18]`, `[res+0x20]`, `[res+0x28]`) |
| its 4 banks | media `0xA3A71033` (record `0x0E0B08301C964F87`, at `+0x58C`, 51 636 535 bytes: BKHD 28, DIDX 1277 x 12, DATA), structure `0x6629D485` (record `0x1D32595D6EC522F1`, at `+0x313EF8C`, 383 086: BKHD 24, HIRC 6495 objects), music `0x1E543FE5`, `0x1E543FE4` |
| a v135 bank | chunks `{tag, u32 size, payload}`; BKHD `{u32 135, u32 bank id, u32 language 0x17705D3E, u32 alignment 16, u32 project 0x51F, padding}`; DIDX `{u32 media id, u32 offset in DATA, u32 size}` sorted by id; HIRC `{u32 count, {u8 type, u32 size, body: u32 id first}}`; a sound's body: id, u32 plugin (`0x00040001` Vorbis), u8 stream type (0 = in a bank), u32 media id, u32 size, ...; its parent at body `+0x19`, a container's at `+0x0B` |

### 11.7 The class effort's own objects [data, high]

Event `0x0F446139` -> action `0x06F35AE9` (Play) -> switch `0x17AC7311` (`hero_player`; bus override
`0x1C5F5F29` = `exert_npc` in the Init bank's voice tree, no parent; effect `0x22405F10`) -> switches
`0x16084C21` (local) and `0x30AEDE5D` (remote) on `hero_legends_archetype` -> 8 random containers (4 per
side, `character_exertion`) -> 44 sounds playing **22 media (284 701 bytes, Vorbis, in-bank)**, local and
remote sharing them. Their attenuations `0x245E8F80` and `0x024334EC` are common_sound's (always loaded).
Nothing in it tests the state `legends_mode`. **The whole: 58 objects, 4 810 bytes of HIRC.**

### 11.8 What is built (`classsounds on`; untested in the game)

`src/game/ClassBank.h` (pure; samurai_creator_selftest builds a DSAR > PSARC > KCAP > banks archive in
memory and reads it back) and `src/game/ClassBankGame.cpp`:

1. A worker thread of its own, once the class is chosen, `classsounds on`, the samurai played once and
   the mode byte reads story (read, never written): opens the player's `gapack_misc_l.psarc` read-only,
   decodes only the DSAR chunks it needs (28 of 8382: the package head, the structure bank, the 22 media),
   finds the entry by its MD5, refuses a compressed entry, finds the two banks by their record hashes and
   checks their BKHD (v135, the ids) and that their chunks fill them, finds each of the 58 objects (once,
   of its type) and each sound's media (Vorbis, in-bank, 22 of them), and builds **our bank `0x2BF53ACE`**
   (FNV of `genko_class_efforts`): the media bank's BKHD with our id, padded so DATA is 16-aligned; DIDX;
   DATA (16-aligned media); HIRC (the 58 records verbatim, in the Legends bank's order). 289 989 bytes;
   about 16 ms (measured offline with the same code on this install).
2. The bank is checked again (`Verify`), copied to 16-aligned memory and handed to
   `LoadBankMemoryView` (exception-guarded); the result and the id must be `AK_Success` (1) and ours.
3. Unloaded (`UnloadBank(id, ptr)`; the bytes freed only on success) when the class or the word goes, or
   the mode byte stops reading story. Any failure: REFUSED, one line, nothing handed to Wwise.
4. The post of 11.3 (3) is unchanged: it now runs when our bank is loaded (or, under `pack`, the request
   is held).

**Not known [guess]:** that Wwise accepts a bank whose sounds' media sit in the same bank as built here
(the generator's own layout for "in-bank" media: expected); that the effect `0x22405F10`'s plugin is
registered (it is a Wwise built-in id `0x007D0003` used by other banks [guess]); whether
`exert_npc` is the bus the owner wants (it is the Legends bank's own choice).

### 11.9 The log lines (new)

```
classsounds: the class efforts' source: on (the class efforts' own bank, built from the install, handed to Wwise) (...)
classbank: our bank WANTED: the worker builds and loads it
classbank: Wwise's exports: LoadBankMemoryView +0xF1FFB0 (the game's bank handler's), UnloadBank +0xF26FA0 (the game's unload handler's)
classbank: built from cache_pc\psarc\gapack_misc_l.psarc: the package entry #470 (53092236 bytes at 1286209536); the media bank 0xA3A71033 (51636535 bytes at +1420, 1277 media listed) and the structure bank 0x6629D485 (383086 bytes at +51638156, 6495 objects); 28 archive chunks decoded; our bank 0x2BF53ACE: 289989 bytes, 58 objects, 22 media (284701 bytes), in N ms
classbank: LOADED: Wwise took our bank 0x2BF53ACE (289989 bytes; result 1) in N ms: the class effort 0x0F446139 can play ...
grunts: the class effort 0x0F446139 (hunter (the Hunter), value 0x2809035F) on object N: PLAYED (playing id ...; switches hero_player=local set, hero_legends_archetype set)
classbank: UNLOADED our bank 0x2BF53ACE (no longer wanted: ...): its 289989 bytes freed
classbank: REFUSED, nothing handed to Wwise: <the step that failed> (...)
classbank: Wwise REFUSED our bank: LoadBankMemoryView gave N (...)
```

## 13. The body bridge: Man and Woman swapped in play (2026-12-18, `feat/body-bridge`)

The owner (2026-12-18): "We need to code a bridge between the vrik bodies so we can swap man and woman
samurai whenever". Until now the Body row's choice came at the next model pick: a load or a death.
Tags as above; **[live]** = the game logs of bouts 393 to 398 and the session of 15:43 today.

### 13.1 What the game can do [static, live]

| Option | Evidence | Verdict |
|---|---|---|
| **(a) Another model on the living hero** (an outfit refresh, a disguise, photo mode, Legends' gender) | The model pick `+0x79C140` has exactly three callers (a scan of every call in the exe): the hero's creation `+0x707280` (from the warp's queued spawn `+0x9151B5` and Legends' `RemoteSpawnRequest` handler `+0x7041E0` via `+0x914060`), the warp's `SpawnHero` state (25) entry `+0x91A8B4` (it only swaps the warp's package reference `[warp+0x200]`) and a placement test `+0xA6C46F`. `+0x707280` builds a spawn description (`+0x919400`), creates the entity (`+0x92D1F0`) and adds it to the player's list (`+0x934AF0`, `[player+0xC0]`): a model is given only to a NEW hero. Armour, hair and Legends skins are groups of the one model (`AddGroup`/`RemoveGroup`, research 1). `[pawn+0x580]` ("another model") only redirects the group table (`+0x58A1A0`, `+0xA11670` a map lookup); the rig, the render parts and the physics stay the pawn's | **Not available**: no code gives a living pawn another model |
| **(b) The game's own respawn** | [live] A death already swaps the body: bout 395, 14:51:19.29 "Jin DIED", 19.35 the fail screen, 19.95 "the game loaded auto.sav", 20.86 the model pick answered (her), 22.84 a NEW Jin object (`56E14FD3000` -> `56E1C64E000`) on the 658-joint rig, mapped, "Jin is alive again"; bouts 397 and 398 the same; bout 394 (no swap) a new Jin object too. So the respawn is the game's load of auto.sav: its warp runs `UnloadHero` (4) .. `SpawnHero` (25) (every warp steps through all 44 states, `+0x919269`: state + 1), and the hero is made again with the pick. The game autosaves every few seconds in play (`equipment: the game wrote auto.sav`, 0.2 to 7 s apart), and its autosave request is one call: AutoSaveGameState's body `+0x987250` (`lea rcx, [flow]; jmp +0x525AA0`: flag 1, reason 0, `+0x525AB0`), refused by the game itself when the flow does not allow a save (`[flow+0x91318]`, `+0x51B4D0`). The load is the one the mod already queues for Continue (`mainmenu::MenuQueueLoad`, `QueueLoadSlot +0x525BB0`) | **Chosen**: the death's own path without the death; every system of the mod already handles that load (Ki, the look per slot, the rig map, the memory gate's generation, the head hide, the voice) |
| (b') A warp of our own to the hero's spot | Fast travel (`+0x8EF350`, `TRY_FAST_TRAVEL`) builds a request (`+0x9239B0`, the world `+0x1EF0918`, the destination's matrix at +0x10..+0x80, flags 0x11 / 0x10) for a map marker (`[dest+0x600]` -> `[+0x150]`), after its own checks (`+0x8EF270`: combat, story locks). A request of our own would need a fake marker or a hand-built 0x1B8-byte request whose other fields are not known | Not built: more unknowns than (b) for the same load screen |
| (c) A mod-drawn body (the hero hidden, her mesh drawn posed by the IK) | The mod's painter draws static, unskinned meshes (the dead samurai: `ItemModel` read from the install, one pose baked); a skinned 658-joint body with her materials, cloth and hair simulation is a renderer of its own | Not for the beta: a large build; hits, shadows and the game's own animation would stay the hero's |

### 13.2 What is built (`body_live` in creator.txt; untested in the game, not by default)

`src/game/BodyBridge.h` (pure, samurai_creator_selftest `Bridges`) and its game side in
`SamuraiCreatorGame.cpp` (`BridgeTick`, each image on the game's thread):

1. The Body row clicked (or creator.txt's `body` while another body is worn): the bridge **waits**
   until the samurai is in play with the VR menu closed, no game menu, not riding (`[hero+0xAE8]`),
   not down or dead (`realhit`), no aware foe within 35 m (`debugtools::AllFoesNear`), nothing placing
   the samurai (PlaceJin), and for the Woman: the pick hooked, her model loaded, her rig mappable
   (`rigmap::SwapReady`). Each new reason is logged, and every 10 s while it waits.
2. Calm for 2 s: the samurai's place and facing are kept and **the game's autosave is asked**
   (`+0x987250`, byte-checked with `+0x525AA0`). No auto.sav written within 6 s: **REFUSED**,
   nothing loaded (an older auto.sav would take play back).
3. **The look kept**: the creator's record of auto.sav must be the look now (with the body chosen),
   so the load brings the same look back (`SlotRead`; within 4 s, else REFUSED).
4. **The game's own load of auto.sav** (`MenuQueueLoad(0)`): the screen goes dark for a moment.
5. **A new hero in the body chosen** (its model read, `g_wornPawn`) within 30 s: SWAPPED. If the save's
   place is more than 2 m from where the samurai stood, PlaceJin puts it back there, facing the same
   way. The same hero's body again (the pick refused): REFUSED, one try per click.

The page's Head view says "Woman: when the menu closes (a quick load)." with the word on.
Everything that follows the worn model already follows it after this load (it is the death's
load): the VR body's rig map (`rigmap: the 658-joint rig MAPPED`), the eye offset (`EyeOffsetNow`),
the head hide's keys (`PublishHeadKeys` per model), the rows' lists and the Sounds row
(`BODY CHANGE (the model worn)`), the memory gate's generation. The weapons' joints on her rig are
the heroine-weapons branch's.

### 13.3 The first spawn

The first spawn of a run is the hero's when his rig names were not read before it (12.3). With
`body_live` that no longer leaves her out: once his model is read at the first pose, the bridge sees
the Woman chosen and the Man worn and swaps at the first calm moment (a second short load).

### 13.4 The early read, tried again [static, guess]

`NoteHisRigEarly` read the registered node of `+0x79C280` as a model's data and found no rig (bout 398,
today 15:44:04: "-1 joints"). `+0x919400` uses that node as an **entity** (its vtable `+0x20` class,
its world matrix `+0x150`), and the list reads its package from `[node+0x28]` (`+0xB8`), the place where
a pawn keeps its model data. So the early read now tries `[node+0x28]` first, then the node; the joint
count (655) and `NamesLookValid` decide, and the log names which one read. If it reads, the first spawn
can already be hers (no second load); `rigmap: the hero's own rig worn now: its names ARE the early
read's` confirms it at his first wear.

### 13.5 Guesses and risks (the headset settles them)

- That auto.sav keeps the samurai's place in the open world [guess]: the death's respawn showed a
  `DestinationReentry` notice (bout 395, 14:51:22.8), which may be a safe spot near a camp; the
  bridge puts the samurai back where it stood (PlaceJin) when the new hero is more than 2 m away.
- That the game's autosave is allowed wherever the bridge asks [guess]: it refuses itself in some
  states; the bridge then logs REFUSED and loads nothing.
- `MenuQueueLoad` marks the load as the menu's ("the mod's auto-continue" in mainmenu's line) and
  sets its boot flags (`g_autoLoadTaken`), which only the boot reads [code read].
- A load stops what runs in the world: a mission in progress restarts from its own checkpoint, as at
  a death [guess].

### 13.6 The log lines

```
creator: body bridge: the Woman chosen, the Man worn: the swap waits for a calm moment (the game's own respawn: an autosave, then its load of auto.sav)
creator: body bridge: waits 0 s: the VR menu is open (the swap comes when it closes)
creator: body bridge: SWAP to the Woman: calm 2.0 s; the game's autosave asked (the samurai at X Y Z, facing N deg)
creator: body bridge: the game's autosave request (+0x987250 -> +0x525AA0) found
creator: body bridge: auto.sav written after the ask: waiting for the look to be kept beside it
creator: body bridge: the look is kept with auto.sav: the game's own load of auto.sav queued (the screen goes dark for a moment)
creator: body bridge: the game's own load of slot 0 (auto.sav)
creator: body bridge: SWAPPED: the Woman worn after N s (a new hero, the game's respawn); 0.4 m from where the samurai stood (kept)
creator: body bridge: REFUSED: <why>: nothing loaded; ...
rigmap: the hero's own rig read EARLY from his registered model, its data [node+0x28] (655 joint names, ...)
```

## Addresses (all RVAs, build v1053.9.1110.1020)

| What | Address |
|---|---|
| Hero model package pick / Legends gender | `+0x79C140`, `+0x8EF910`, `+0x522CF0` |
| The model pick's callers (spawn, respawn, refresh state) | `+0x7072BD`, `+0xA6C46F`, `+0x91A8C0` |
| AddGroup / RemoveGroup / FindGroup | `+0x587700`, `+0x58F150`, `+0x58D4E0` |
| Display gear in slot / gear refresh | `+0x8DD9F0`, `+0x8DC9D0` |
| Pawn group sets by state (apply / fill / native) | `+0x68C400`, `+0x6A10A0`, `+0xCFE770` |
| Game hash -> Wwise id map | `+0x840600` |
| Audio by-name helpers: state / switch / RTPC; SetSwitch-or-cache | `+0x5AFA10`, `+0x5B8440`, `+0x5B7C40`; `+0x5B83A0` |
| Hero sound refresh (virtual), its vtable entry | `+0x9075F0`, `+0x1215088` |
| Outfit value per gear kind; Legends class outfit values | `+0x1214F88`; `+0x1215418` |
| Legends archetype of the hero | `+0x8EED60` |
| Pawn sound init (is_hero, enemy_tribe, ped_clothing, ped_gear) | `+0x6A32A0` |
| MIRROR_DISPLAYED_GEAR | `+0xCEF5A0` -> `+0x8D9990` |
| Line resolver (line, speaker -> voice file); the pawn's voice override | `+0xAC8290`; `[pawn+0x3EA0]` at `+0xAC8430` |
| Bank load / unload handlers (the bank resources of any package) | `+0x5B3A60` / `+0x5B3C30` |
| Legends class voices (shimura, yuna, ishikawa, ryuzo) | `+0x1208500` |
| Voice-file loader; its callers | `+0x5B60D0`; `+0xB636C6`, `+0x724C6C`/`+0x724C85`, `+0xABD8D9`/`+0xABD946` |
| Pack resolver; its per-category limit test; the limits (u16[36]); the pool config | `+0x91CE00`; `+0x91D3E2`; `+0x1CF3E82`; `+0x1CF3E80` (read at `+0x9A0B30`) |
| NewPackReq (priority `+0x58`, all-or-nothing byte `+0x5E`); RegisterReq (sorted, lowest first) | `+0x91DF40`; `+0x91C5D0` |
| The audio manager's request (priority 3), made at; the mode's sound package chooser; the warp's call | `[+0x20B6AD0 + 0x160]`, `+0x5B94D3`; `+0x5B7480`; `+0x91AC1B` |
| Wwise exports (by name): LoadBankMemoryView, UnloadBank; the bank id from BKHD | `+0xF1FFB0`, `+0xF26FA0`; `+0xF414F0` |
| Wwise bank chunk parser; its HIRC loader (jump table); the sound case; index lookup with a reference; node create; node init | `+0xF419D3`; `+0xF43AF0` (`+0xF43BD8`); `+0xF43D07`; `+0xF3CCD0`; `+0xF960A0`; `+0xF96790` |
| The hero's creation; its spawn description; entity create; the player's entity list add | `+0x707280`; `+0x919400`; `+0x92D1F0`; `+0x934AF0` (`[player+0xC0]`) |
| The warp's queued hero spawns (drain); Legends' RemoteSpawnRequest handler; its spawn request | `+0x9151B5`; `+0x7041E0` (message 2, registered at `+0x700CB9`); `+0x914060` |
| The warp's states: entry table (state - 1); update table; SpawnHero (25) entry; UnloadHero (4) entry | `+0x91B2B8`; `+0x919344`; `+0x91A8B4`; `+0x91AC97` |
| Fast travel (hero, destination, test only); its checks | `+0x8EF350` (from `+0xCF9180`); `+0x8EF270` |
| AutoSaveGameState's body (no argument); the flagged request; the request | `+0x987250`; `+0x525AA0`; `+0x525AB0` |
