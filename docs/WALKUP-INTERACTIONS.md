# Walk-up interactions: every world interaction like the horse (research, 2026-12-15)

> **Status (2026-12-15):** researched on `research/walkup-interactions`; the first items are built
> on `feat/walkup-build` (section 9), untested in the headset. Bamboo by one real cut (section 10) is
> built on `feat/bamboo-real-cut`, untested. **2026-12-17:** the bamboo strike is cut in normal play,
> without the game's minigame (section 12, `fix/bamboo-playable`), untested in the headset.

The owner, 2026-12-15: "Research bamboo stalks and all other interactions: how we implement the same
walk-up behaviour we have for the horse."

Marks: **[log]** the game folder's `tsushimavr*.log` (11 logs, 2026-12-14 15:08 to 2026-12-15 09:45,
read only), **[static]** the pinned exe (v1053.9.1110.1020, 29,413,840 bytes, a read-only copy; the
mod's own `all.asm` disassembly of it), **[public]** the sources at the end, **[guess]** inferred.
Offsets are from the image base. Clean room: only our logs, the game binary and public pages; no other
mod's code.

Builds on: [INTERACTION.md](INTERACTION.md) (the interaction class, the horse),
[AUTO-INTERACT.md](AUTO-INTERACT.md), [VR-INTERACTIONS-PLAN.md](VR-INTERACTIONS-PLAN.md),
`build/housekeeping/captures/HAND-INTERACT-RESEARCH-2026-12-08.md` (CInteract, its states, SetState),
[BLADE-TREES.md](BLADE-TREES.md) (bamboo props, `prop_hits`), [MESH-SLICING.md](MESH-SLICING.md),
[CHALLENGE.md](CHALLENGE.md) (the standoff's replacement), [OPENXR-ONLY.md](OPENXR-ONLY.md) (M16, M17).

## 1. The answer in short

Almost every interaction in the list is **the same game object**: a `CInteract` prompt (class 0xCE)
that turns CURRENT (state 1) when Jin is near and facing it, and starts when it goes to state 2. The
mod already watches every prompt (the notifier hook, `HandInteractGame.cpp`), already has the
walk-up machine (`Interaction.h`: zone, approach, dwell, cooldown, tries), and already has the
game's own "do it" (`SetState(interact, 2)` at `+0x6B02F0`, with the game's RT as the fallback).
**What is missing is telling the prompts apart.** In today's logs every prompt reads as class
`0xFFFFFFFF`, icon `-1`, hold `0.00`, container `0`, and so its kind is always `none`: only the
plain "prompt" kind matches it, which is right-trigger only. The one field that does read is the
prompt's **text id** (`+0x2E8`), and it differs per prompt (six ids in 29 lines) [log].

So the plan is one generic **activity kind table keyed by the prompt's text id**, filled from one
walk-past bout, with each entry saying walk-up yes/no and which hand gesture (if any) does it. Then
the activities' own inputs (the bamboo sequence, the hot spring's two choices, the haiku's three) are
the game's named input actions, whose pad buttons are now known statically (section 3): a real cut
or a pointing hand presses that button through PadInject, and later through a hook on the game's
button query (no pad at all).

### Ranked: value for the beta against effort

| rank | interaction | VR behaviour | effort | value |
|---|---|---|---|---|
| 1 | **Loot, supplies, collectibles** (bodies, chests, records, artifacts, sashimono banners, crickets) | walk over it = take; or grip at it (built, probe-only) | **S** (text-id table) / M (fix the class read) | very high: dozens a session |
| 2 | **Activity starts**: shrine top, Inari shrine, hot spring, haiku spot, pillar of honour, lighthouse, bamboo stand | walk up = start (as the horse) | **S** after one probe bout | high: removes every "press RT" at the open world's landmarks |
| 3 | **Bamboo strike driven by real cuts** | each cut on a stalk = the next button of the sequence | **M** (L for real mesh slicing on the stalks) | high: the owner's showcase, and the base for slicing |
| 4 | Hand gestures at activities: palms together at shrines (built, probe-only), fingertips on the fox, a hand in the water at hot springs | gesture = start, instead of walking | M | medium-high: "physical world" |
| 5 | Hot spring and haiku choices by pointing | point at a floating choice, close the hand | M | medium |
| 6 | Doors (push, built probe-only), barricades and barred doors (strike) | open hand push; a real hit | S/M | medium |
| 7 | Grapple points | a throw motion at a grapple point | M | medium (already one button, A) |
| 8 | NPC talk, vendors, rescues | right trigger only (no walk-up), or a raised palm | S | low: walk-up would grab every passer-by |
| - | Ladders, ropes, climbing, the fox's chase, the guiding wind | the game's own already (walking), or not a prompt | - | - |
| - | The standoff | retired; the challenge replaces it (CHALLENGE.md, confirmed) | - | - |

**Build first:** (1) the text-id activity table with walk-up (covers ranks 1 and 2 in one change),
(2) the bamboo strike by real cuts, (3) the hand gestures switched live for shrines, the fox and hot
springs (HandInteract already has grab, push and pray behind `hand_interact.txt`, which ships as a
probe). Section 7 has the order of work.

## 2. What exists today, and what the logs say

### The horse (M16) [log]

`Interaction.h` `Kind::Horse`: the zone round the saddle (250 cm beside, 175 ahead, 300 behind),
walking in at 5 cm/s, a jump, or standing facing it 0.2 s; after a dismount the gate is shut 1.0 s
and eases over 1.5 s. The action alternates the game's mount ask (`000000F72E79D0C9` on Jin's type-25
thing, reasons 117 then 123, `mount_direct`) and RT.

The latest run (`tsushimavr.log` .. `.10.log`): **the direct ask was refused both times it was made**
(16:38:51.970, 16:38:53.800: `direct: the horse mount NOT taken (the game said no): RT instead`), and
the RT fallback mounted 86 ms later (`16:38:53.841 ability: JIN asks 000000F72E79D0C9 ... reason 117,
arg5 0` then `16:38:53.886 animal hit: Jin rides`). The game's own ask carries **arg5 0**; ours carry
`arg5 2874113972737`. Whether arg5 is why the game says no is not known [guess]; worth one look
before the activities copy the pattern. The walk-up itself works: the RT that it pressed mounted him.

### The prompts (M17) [log]

- The notifier hook is installed every run: `hand interact: the interact notifier found
  (+0x6AE4A0), its state read as expected (+0x5E0); the hook installed`.
- Prompts now reach the scene (they did not on 2026-12-10): 29 `auto traverse: a prompt:` lines,
  6 text ids: `988D64CD572740B8` (15), `DD753B1A68B7EB62` (4), `1712299B53680FFA` (4),
  `D4661A4955782847` (3), `7C5298E987FDEBEB` (2), `5F40513EECEED428` (1).
- **Every one** reads `class 0xFFFFFFFF < class 0xFFFFFFFF ...`, `navigation 0, icon -1, ... door
  0, container 0, hold 0.00 s` and ends `auto interact kind: none`. So `loot` (walking in ON) never
  matched anything; only `prompt` did, by the right trigger (`the game's prompt target ... in range
  (placed): the right trigger -> Y`).
- `ClassOf` (HandInteractGame.cpp) wants slot 8 of the object's vtable to be `mov eax, id; ret`.
  It fails on every live prompt, so these are probably not plain CInteracts at their own vtable
  (the secondary base at `+0x290`, or a subclass whose slot 8 differs) [guess]. Fixing it gives the
  chain (`CItemContainer` 0x19, `CDoor` 0x16, `CCrawlspaceExit` 0x17) back. The text id does not
  depend on it.
- Places read and look right (e.g. 65 to 593 cm from Jin, own and parent places 10 to 100 cm apart).
- Taking is instant for pickups: `CURRENT -> approach -> ready -> begin -> complete` in one ms
  (09:01:26.671, 16:41:45.287).
- `hand_interact.txt` ships as `probe` (ShippedDefaults.h: "logs only"): grab, push and pray decide
  and log but press nothing.

## 3. New static facts

### 3.1 The game's input actions ("btnk") and their buttons [static]

The query `+0x536970` (`FIsBtnkPressedNoClear`; HAND-INTERACT-RESEARCH) takes a btnk in `edx`,
maps it to a binding through `+0x5375C0(+0x1DDDB30, btnk, mode, ...)`, and tests a pressed bit at
`[input + 0xC8] + 0x79E0`. `+0x5375C0` reads a **static table at `+0x1130200`: 6 ints per btnk**
(`btnk * 6 + mode`), plus a byte per btnk at `+0x1131340` (1 for the remappable ones). The btnk
names are the enum whose name lookup is `+0x826391` (names from `+0x17C8050`, index = btnk).

The values in column 0 match known controls (Jump = X/A, Attack1 = Square/X, Attack2 = Triangle/Y,
Block = L1/LB, Dismount = Circle/B, CallHorse = PadLeft, Heal = PadDown, StandOff = PadUp), so the
column is the pad layout (button enum: 1 PadUp, 2 PadDown, 3 PadLeft, 4 PadRight, 5 Triangle, 6 X,
7 Square, 8 Circle, 9 L1, 10 L2, 11 R1, 12 R2, ...).

| btnk | name | PlayStation | Xbox (our virtual pad) |
|---|---|---|---|
| 0 | `Use` (the interact) | R2 (column 2: Triangle) | RT |
| 89, 90, 91 | `PlayerChoiceUp`, `Down`, `Right` | Triangle, X, Circle | Y, A, B |
| **94** | **`BambooStrike1`** | **X** | **A** |
| **95** | **`BambooStrike2`** | **Square** | **X** |
| **96** | **`BambooStrike3`** | **Triangle** | **Y** |
| **97** | **`BambooStrike4`** | **Circle** | **B** |
| **98** | **`BambooStrike5`** | **L1** | **LB** |
| **99** | **`BambooStrikeExit`** | **R2** | **RT** |
| **104** | **`OnsenChoice1`** (hot spring) | **Square** | **X** |
| **105** | **`OnsenChoice2`** | **Triangle** | **Y** |
| 134, 135, 136 | `GuidingWind`, `BowGesture`, `PlayFlute` | none (touchpad gestures) | none |

The bamboo and hot-spring rows are the same in all six columns: they cannot be remapped (flag 0).
The keyboard column (4) has its own keys. "Use = R2" fits the mod's finding that RT is the game's
interact in this stance (INTERACTION.md section 1).

**What this means:** the bamboo strike's sequence is made of **five fixed buttons (A, X, Y, B, LB)**
and RT leaves it; the hot spring's reflection is X or Y. The mod can press each through PadInject
today (no RE left), or answer the btnk query directly later.

### 3.2 The activities in the exe's names [static]

- **Map/location kinds** (names from index 230 of the array at `+0x17BCBC0`): `Shrine`, `Haiku`,
  `SashimonoMonk`, `WindsockMonk`, `FoxShrine`, `Onsen`, `BambooGame`, `SwordKitShrine` (the pillar
  of honour: it gives sword kits [public]), `Vendor`, `VendorSwordsmith` .. `VendorFerryman`,
  `Storyteller`, `GiftShrine`, `Duel`, `Lighthouse`.
- **Completion stats/trophies** (names from `+0x17B6120`): `HonorShrine`, `HonorShrineMajor`,
  `CompleteHaiku`, `CompleteOnsen`, `CompleteBambooGame`, `CompleteDuel`, `CompleteLighthouse`,
  `CompleteSwordKitShrine`, `CompleteWindCosmeticShrine`, `CharmCats/Deer/Monkeys`.
- **Scene kinds** (enum names from `+0x17BB5C0`, value = index): 0 `Artisan`, 1 `Vendor`, 2
  `Peddler`, 3 `Haiku`, 4 `Shrine`, 5 `FoxShrine`, 6 `Onsen`, 7 `Bamboo`, 8 `Duel`, 9 `Fear`, 10
  `Standoff`, ..., `WalkAndTalk`, `FoxPet`, `FluteCharm`, `PetCharmedAnimal`, `GrapplePullDown`. A
  hook on whatever reads this enum would say which activity is running [guess: likely the
  activity camera's kind].
- **Prompt verbs** (enum names from `+0x17C01C0`): 0 `Break`, 1 `Bribe`, 2 `Burn`, 3 `Carry`, 4
  `Climb`, 5 `Eavesdrop`, 6 `Enter`, 7 `Examine`, 8 `Hide`, 9 `Interrogate`, 10 `Investigate`, 11
  `Kick`, 12 `Kill`, 13 `Light`, 14 `Open`, 15 `OpenContainer`, 16 `Pickpocket`, 17 `Push`, 18
  `Read`, 19 `Take`, 20 `Talk`, 21 `Use`, 22 `Whisper`. Probably the ACTION_ICON values [guess];
  today's icon read is -1, so either the offset `+0x2DC` is off or these prompts have none.
- **Collectible kinds** (near `+0x17C0708`): `Haiku`, `Sashimono`, `Lighthouse`, `Cricket`,
  `FlowerSet01..05`, `Journal`, `Artifact`, `Banner`, `IkiBanner`, `IkiJournal`, `IkiArtifact`.
- **Components**: `CFoxChaseComponent` (+`FoxChaseJob`, `FoxChaseAnchor`, `FoxChaseWait`,
  `FoxShrineApproachTree`, `FoxShrineComplete`), `CUseObjectComponent` (`CompEventUseObjectStart`
  /`End`), `CDoor` (+`BreakDoor`), `CLadder` (`LadderMount`, `LadderDismount`), `CGrappleSite`,
  `CGrappleRope`, `CStandoffComponent`, `CInteractMod` with `TalkInteractMod` and
  `RescueInteractMod`; menus `HaikuMenu`, `MeditationMenu`; tutorials `t_train_bamboo_load_screen`,
  `t_train_onsen_load_screen`, `t_train_haiku_load_screen`, `t_train_fox_shrines`,
  `t_train_collectible_crickets` (Tutorials.h).

## 4. Each interaction

"Start" below always means: the activity's CInteract (identified by its text id) goes CURRENT, the
walk-up machine decides, and the action is `SetState(interact, 2)` on the game's thread (built:
`RequestSetState`, `Via::Call`), with RT (btnk 0 `Use`) as the fallback. Only what differs is
written per row.

| interaction | how the game offers it | the mod today | proposed VR behaviour | the game call | risks | effort |
|---|---|---|---|---|---|---|
| **Bamboo strike** | A prompt at the stand starts it [public, static: `BambooGame`, `t_train_bamboo_load_screen`]; then 3 rounds of 3, 5 and 7 button presses shown then hidden, against a timer [public]; buttons = btnk 94..98 (A, X, Y, B, LB), RT exits (99) [static]; reward: resolve [public] | prompt = RT only; the stalks may take `prop_hits` (surface Bamboo, class unknown: BLADE-TREES.md) | walk up = start; each **real cut on a stalk** = the next button; sheathing or walking off = exit | start: SetState; strikes: PadInject A/X/Y/B/LB (later: the btnk 94..98 query answered true); exit: RT | which button is "next" is the game's secret (section 5); the game's own Jin animation and the timer | **M**; real slicing **L** |
| **Shinto shrine** (climb, pray at the top) | climbing is the player's (parkour); at the top a prompt (`Shrine`, `HonorShrine`, `ShrineClimb`) gives a charm in a short scene [static, public] | RT | walk up to the altar = pray; or **palms together** (HandInteract `pray`, probe-only) | SetState | the scene takes the camera (cutscene POV) | **S** |
| **Inari shrine** (follow the fox, pray, pet) | the fox runs ahead (`CFoxChaseComponent`, waits at `FoxChaseWait`); the shrine prompt (`FoxShrine`); then a pet (`FoxPet` scene) [static, public] | the chase is the game's; prompts RT | follow = as now; shrine = walk up or palms together; **pet = fingertips on the fox** (the fox is a character, type 16: RE-NOTES.md; its place is known) for 0.3 s with a stroking motion | SetState on the pet prompt | the pet prompt may be off-centre from the fox; the fox moves | S (shrine), **M** (pet) |
| **Hot spring** (sit, reflect) | prompt (`Onsen`), a sit scene, then a choice of two reflections: btnk 104/105 = X/Y [static]; raises health [public] | RT | walk into the water = start; **a hand dipped under the water** also; choose by pointing at one of two floating words (WorldUi) and closing the hand | SetState; X or Y via PadInject | the choice text is the game's UI (we need its place on the VR window) | S (start), M (choice) |
| **Haiku spot** (sit, compose) | prompt (`Haiku`), `HaikuMenu`: three lines, three options each [public]; options most likely `PlayerChoiceUp/Down/Right` = Y/A/B [static names, the mapping a guess] | RT | walk up = sit; choose each line by pointing and closing the hand | SetState; Y/A/B via PadInject | which btnk the menu reads must be logged once (the menu may read the menu stick) | S (start), M (choice) |
| **Pillar of honour** | prompt at the pillar (`SwordKitShrine`), gives a sword kit [static, public] | RT | walk up; or a **hand on the pillar** (grab, built) | SetState | none known | **S** |
| **Lighthouse** | prompt at the beacon (`Lighthouse`, verb `Light` [guess]) [static, public] | RT | walk up; or the hand (or a lit torch) in the brazier | SetState | the lighting scene | **S** |
| **Loot and supplies** (bodies, chests, baskets) | prompt (`CItemContainer` chain, verb `Take`/`OpenContainer` [guess]); some are hold prompts | walk-in ON but blind (kind `none`, section 2); RT works | **walk over = take** (the overtuned walk-in), and grip at it (HandInteract grab) | SetState | taking from enemy bodies in a fight (the ALLOW_IN_COMBAT field `+0x37C`); hold prompts | **S** |
| **Records, artifacts, sashimono banners, journals** | collectibles: a prompt to read/take, sometimes a short read screen [static, public] | RT | walk up = take; banners: grab and pull | SetState | the read screen needs a close (B) | **S** |
| **Singing crickets** | follow the sound, catch it at a prompt; a flute song is learned (`Cricket`, `t_train_collectible_crickets`) [static, public] | RT | **cupped hands** (both hands within 15 cm, low) at the cricket's prompt | SetState | a small prompt place; the cricket sound guides already | S |
| **Doors, gates** | some are walk-through; others a `CDoor` prompt (`Open`, `Push`) | push built (probe-only), RT works | open hand pushed at the door (built) | SetState | which doors are prompts (probe lines `A DOOR`) | **S** (switch live) |
| **Barricades, barred doors** | `BreakDoor`, verbs `Break`/`Kick` [static] | RT | a real sword hit or a hard palm shove at it | SetState on its prompt when the hit lands | a swing near enemies also hits them (fine) | M |
| **Crawlspaces, squeezes, fence gaps** | navigation prompts | walk-in ON (`squeeze`, `crawl`), but the class read fails too | as now, once the classifier works | SetState | - | S (with rank 1) |
| **Ladders, ropes, climbing** | `CLadder`/`LadderMount`, parkour: the game mounts them by walking at them | the game's | none needed: already walk-up | - | - | - |
| **Grapple points** | in the air at a grapple point, A asks `002C301D55FDBF56` on the type-25 thing (GrappleRope) (DirectAsk.h) | A | a **throw motion** of the left hand toward the point while in the air | the grapple ask by key (D+P) | a throw that is a punch; timing in a jump | M |
| **Guiding wind** | a gesture action (btnk 134, no pad button: the touchpad swipe) | CONTROLS.md: "wind call" planned | not an interaction (an arm raised to the sky is the gesture) | its key, once logged | - | M (separate task) |
| **The standoff** | btnk 23 (PadUp) near unaware enemies | retired 2026-12-08; the challenge replaces it (walk up + scabbard, confirmed) | done | - | - | - |
| **Petting animals** (Iki: flute charm, then pet) | `FluteCharm`, `PetCharmedAnimal`, `FluteGameCat/Deer/Monkey` [static] | none | as the fox: fingertips on the animal; the flute stays a button | SetState on the pet prompt | Iki only; the flute minigame | M |
| **Meditation / sitting** | `MeditationMenu`, `EmoteMeditate` (an emote: btnk 138, a gesture) [static] | none | sitting down for real (head 60 cm under the standing height for 2 s) = the emote | the emote, through its key once logged | false triggers when crouching (crouch is R3) | M |
| **NPC talk** | prompt with `TalkInteractMod` (verb `Talk`) [static] | `talk` kind, trigger only, `kAutoTalk = false` | trigger only; or a raised open palm toward them | SetState | walk-up would start a talk with everyone passed: keep it off | S (no change) |
| **Vendors** | `Vendor*` prompts (talk) and the shop menu | as talk | as talk; the shop menu in the VR window | SetState | as talk | S |
| **Rescues** | `RescueInteractMod` (free a captive) | RT | grip the captive's bonds (hand grab at the prompt) | SetState | in a fight | S |

## 5. The bamboo strike in depth

**How it starts.** The stand's prompt is an ordinary CInteract (it turns CURRENT and goes through the
same states; the activity kind `BambooGame` and the tutorial `t_train_bamboo_load_screen` name it).
Walk-up: an `activity` entry with the stand's text id, zone 150 cm, facing within 60 deg, dwell
0.3 s (walking past a stand should not start it; the horse's "standing facing it" rule fits).

**How it is driven.** Three rounds of 3, 5 and 7 inputs shown, then hidden after the first press, with
a timer; Simplified Controls (Accessibility) removes the timer [public]. Each input is one of btnk
94..98 = **A, X, Y, B, LB** on our pad (section 3.1). The game judges the order itself.

Three ways to turn real cuts into those inputs, simplest first:

1. **Cut direction = button (no RE).** Five cut directions, one per button, drawn on the stalks as a
   small legend while the minigame runs: A = straight down, X = left to right, Y = right to left,
   B = rising, LB = a thrust. A real cut (RealHit's swing at 200 cm/s or more, crossing a stalk's
   column, or any swing in front of the stand when the stalk's collision is unknown) presses that
   button for 80 ms through PadInject. The player reads the game's own sequence of glyphs and cuts
   accordingly. Wrong cut = the game's fail, as on the pad. Works today.
2. **Any cut = the expected button (a probe first).** If the game asks the btnk query only for the
   next expected strike (or reads the sequence from a field we can find), any clean cut presses the
   right one. Needs the probe in section 6 (log each `+0x536970` query of btnk 94..99 with its
   caller, once a second, while the minigame runs). If the script polls all five every frame, this
   way needs the sequence's field instead (a write watch while it is shown).
3. **No pad.** A hook on the btnk query (`+0x536970`, and its siblings `+0x536860`, `+0x536580`,
   `+0x536E50`, which take the same btnk) that answers "pressed" for the chosen btnk on the frame of
   the cut. The OpenXR-only route (OPENXR-ONLY.md step 6); after 1 works.

**Exit:** sheathing the katana, or walking 2 m away, presses RT (btnk 99).

**The stalks.** Whether they are `CBreakable` (type 34), `CLiveGrowthSet` (12) or plain world with
surface Bamboo is still open (BLADE-TREES.md, "Not known"); the `bladeprobe: met` line at the first
poke answers it. For the owner's later wish of **real mesh slicing on the stalks**: the stand is a
fixed place, the stalks are few and static, and the cut plane is the blade's (RealHit already has it),
so they are the easiest first target for MESH-SLICING.md's fake slice (its render-time split by the
blade's plane), before enemies. Separate task, **L**.

**Risks.** The minigame plays its own Jin animation (the arms are the mod's, so the blade and the
animation disagree; hide Jin's swing or accept it); the round timer is short for real arm swings
(recommend Simplified Controls in the launcher's tips); a cut must not count twice (one press per
swing id, as `MeetProp`).

## 6. Probes needed (one walk-past bout; no new code needed for the first)

1. **The text ids (no code).** `hand_interact.txt` `probe` (shipped) and the default prompts already
   log `auto traverse: a prompt: ... text <id>` for every CURRENT prompt. One bout, walking up to each
   activity once and saying its name on the recording: a bamboo stand, a shrine's altar, an Inari
   shrine and its fox, a hot spring, a haiku spot, a pillar of honour, a lighthouse, a chest, a body,
   a record, a sashimono banner, a cricket, a door, a barricade, a talk, a vendor. Each `text` id goes
   into the activity table. (Text ids of the same activity are very likely the same everywhere, as
   they are localisation ids [guess]; two of each kind confirm it.)
2. **The class read (code, small).** Log the vtable, slot 8's first 8 bytes and the secondary base
   for the first 4 CURRENT prompts, to fix `ClassOf` (so containers, doors and crawlspaces classify
   again without a list).
3. **The btnk queries (code, small; for bamboo way 2 and the haiku).** A record-only hook at
   `+0x536970` logging, once a second, each btnk asked in 89..105 and the caller's return address,
   only while a scene kind / activity runs. Behind a dev word (e.g. `walkup_probe.txt btnk`).

Probes 2 and 3 are not built on this branch: neither is needed before the first build step, which
only uses text ids from probe 1.

## 7. Order of work

1. **Activity table + walk-up** (`Interaction.h`, `Kind::Activity` or one kind per activity row,
   keyed by text id; `activities.txt` or entries in `auto_interact.txt`: `activity <name> text <hex>
   auto on|off gesture pray|touch|grab|none radius <cm> dwell <s>`). Loot and collectibles walk-in on;
   shrines, Inari, hot springs, haiku, pillars, lighthouses, bamboo walk-up on with a 0.3 s facing
   dwell; talk and vendors off. The action is the existing `Via::Call` (SetState) with RT on even
   tries. Selftests: the table's parse and the per-kind decision. **S** once probe 1's ids are in.
2. **Bamboo by cuts** (way 1): a `bamboo_cuts.txt` switch, the minigame detected by its stand's
   prompt having been taken (and ended by RT or 60 s), RealHit's swing classified into five directions
   (a pure header with a selftest), one PadInject press per swing. **M**.
3. **Gestures live**: HandInteract's pray (shrines, Inari), grab (pillars, banners, crickets as cupped
   hands), push (doors) switched from probe to act for the activity kinds only, plus the new
   fingertip touch on the fox (fox pawn place, the index tip within 20 cm for 0.3 s). **M**.
4. Hot spring and haiku choices by pointing (needs the VR UI window's choice places). **M**.
5. Barricades by a real hit; grapple by a throw. **M** each.

## 8. Risks shared by all

- **Fights.** Walk-up must keep the existing gates (no walk-up prompts while the fight flag is on,
  except loot, which the game itself allows in combat or not by ALLOW_IN_COMBAT).
- **Scenes take the camera.** Shrines, hot springs and haiku play short scripted scenes: the
  cutscene POV rules apply (CUTSCENE-POV.md), and our arms must hand over to the game's pose.
- **Two prompts close together** (a body beside a chest): the game's CURRENT one wins; walk-up only
  acts on it, so nothing is taken that the game would not offer.
- **Text ids may differ per language** [guess: unlikely, ids are keys, not strings]. Check once with
  another language.
- **The direct mount ask is refused** in the latest run (section 2): copying its pattern for
  activities (SetState first) is fine, since SetState is not the ability ask; but the mount itself
  should be looked at (arg5).

## 9. Built (2026-12-15, `feat/walkup-build`; untested in the headset)

- **The bamboo strike by real cuts** (`src/game/Walkup.h`, `WalkupGame.cpp`, HeadTracking.cpp
  `PlayBamboo`). New static fact: no exe code asks for btnks 94..99 by a constant, so the minigame
  reads them from its script through the btnk natives. Ten natives at `+0xCEC240..+0xCF9840`
  (`40 53 48 83 EC 20 48 8B DA`, then `mov edx,[rdx+4]; call <query>`: down `+0x536580/+0x536620`
  (bits `+0x79C0`), pressed `+0x5367B0/+0x536860/+0x5366C0/+0x536970/+0x536A70` (`+0x79E0`),
  released `+0x536CB0/+0x536DB0/+0x536B10` (`+0x79F0`)) are hooked, each byte-checked; the query
  `+0x536970` itself stays PadInjectGame.cpp's. A cut answers the script's own read of its btnk
  (down 120 ms, pressed for one frame or until a clearing read, then released): no pad. The strike
  the script reads alone is taken as the one it wants; else the cut's way (section 5 way 1).
  Sheathing = BambooStrikeExit. Without the hooks or with `pad`: the pad button. While it runs,
  A/X/Y/B/LB/RT from the mod's other systems are kept off the pad. Intents `BambooStrike`,
  `BambooExit` (xr/Intents.h).
- **Probes** (walkup.txt `probe`, shipped): `walkup: btnk reads in 1 s: ...` (every read of btnks
  89..105 by native, with the caller); `walkup: prompt seen: interact X text <id> ...` once per
  prompt, and `walkup: prompt text ids seen this run` every 30 s; `walkup: class probe: ...` once
  per vtable whose class does not read. `ClassOf` now also follows a `jmp` thunk and knows the two
  interact vtables by their place (`+0x11405C8` 0xCE, `+0x120CC58` 0xD0).
- **The text-id table** (`Walkup.h kRows`, `Interaction.h Kind::Activity`): rows empty until the
  walk-past bout; `text <row> <hex>` in walkup.txt fills them. Take rows are loot (walk over),
  start rows an activity (walk up, 150 cm, facing 60 deg, standing 0.3 s, SetState then Y).
- **Gestures live** (`hand_interact.txt` shipped empty = on): grab, push, pray, and the new touch
  (a hand with no grip on the prompt 0.3 s) and water (a hand 95 cm under the head beside it 0.4 s)
  start the prompt by `SetState(2)`; `pad` for the button.
- **bamboo repeat** (dev word): a completed bamboo stand (location kind 13) within 15 m has its
  mission asked back to Available (task-graph gate writer `Walkup`), after a save-folder backup;
  the Resolve stat (Jin `+0x4644`) is held at its value until the stand is Complete again and
  10 s pass; walking 30 m off unplayed asks it Complete again.

## 10. Bamboo by one real cut (research, then build; 2026-12-15 afternoon, `feat/bamboo-real-cut`)

The owner at a stand, 2026-12-15 ~13:45: "It should just be a speed-based threshold that aligns the
sliced mesh with your cut, and then you get the event reward."

### 10.1 What the logs say [log]

- Every bamboo session so far (11:50:24, 11:50:30, 12:02:01, 12:02:06, 12:02:12, 13:40:21) ended
  about 2 s after it began, because of the mod's own exit: `walkup: bamboo: the katana sheathed during
  the bamboo strike -> BambooStrikeExit` came 130 to 170 ms after `the strike runs`, while the line
  before said `the sword OUT (HELD)` (11:50:29.801). At the start the game takes the camera
  (`camlock: active camera ... kind=scripted`, `floating ui: play -> cutscene or dialogue`), so the
  mod's sword state goes not known or stored for a moment; `stored = !known || ...` read that as a
  sheathe. So no one has yet reached the strike rounds in VR.
- The script reads all five strikes the same number of times (3, 11 to 17 a second, each through
  `pressed (clears)`, caller `+0x712161`) and the exit 1 to 2 more: it never reads the expected strike
  alone in the phase seen, so "the strike read alone" never chose one.
- `+0x712161` is inside `+0x7120E0`, one of the script VM's native-call handlers (CUTSCENE-SKIP.md:
  `+0x711EB0`, `+0x7120E0`): the minigame is game script (bytecode in the data), not exe code. Its
  sequence and its success branch are in that script [static].
- The blade's probe at the stand met nothing but walls (`0x3B`) and `0x200` (11:50:29.637): the stalks
  do not answer the blade's ray [log].

### 10.2 How the game draws the stalks and their cut state [static, names; wiring a guess]

- The exe has a breakable system with **authored break sequences**: `CBreakable`,
  `CBreakableFragment`, `CBreakableSequence`, `CBreakableGraph` (data `SBreakableSequenceData`,
  `SBreakableGraphData`), `CSo::CCallbackBreakSequenceToState` (vtable string `+0x1135D98`, built at
  `+0x574330`), and the data fields `BREAK_TO_NAMED_STATE` (descriptor built at `+0xF7A4D`, hash
  `0xBA7C0E57DB7EFB89`), `ENSURE_BREAKABLE_BROKEN`, `HANDLE_STANDARD_BREAKABLE`, `COMPLETED_BY_BREAKABLE`.
- **The task data** has `SET_BREAK_SEQUENCE_STATE_ON_AVAILABLE` and `..._ON_COMPLETE` (descriptors in
  the task-field block `+0x1D82C8..+0x1DBB0E`, beside `GEAR_STAT_INCREASE_REWARDS`,
  `ADD_GEAR_STAT_BONUS_ON_COMPLETE`, `INCREMENT_TROPHY_COUNTER_ON_COMPLETE`, `UNLOCK_ITEM_ON_COMPLETE`).
  So a stand's stalks are most likely a break sequence whose named state the stand's **task** sets:
  whole while Available, cut once Complete [guess, strong: the names sit in the same table].
- **So the cut pieces are authored**: a named state of a pre-made sequence, at fixed heights and
  angles. Nothing in that path takes a plane, a height or an angle. Aligning the game's own pieces to
  the blade is not reachable without moving the fragments by hand each frame (their transforms are
  driven by the sequence), and true slicing of the stalk's mesh is MESH-SLICING.md's render-time
  slice (built for characters, untested), which needs the stalks' draws first. **Gap: the stalk is
  shown cut the game's way, not along the player's cut. Real slicing is a post-beta item.** The mod
  logs each cut's height and tilt now, so that work has the numbers.

### 10.3 The reward through the game's own path [static names, guess]

- The same task block has `GEAR_STAT_INCREASE_REWARDS` (and `STAT_INCREASE_THUNK`, `REWARD_TASK`,
  `NP_ACTIVITY_REWARD`): a stand's reward (Resolve) and its count for the trophy
  (`INCREMENT_TROPHY_COUNTER_ON_COMPLETE`, `CompleteBambooGame`) are the task's on-Complete effects,
  applied by the task system when the task turns Complete [guess, strong].
- So the mod completes the stand the way the game's own success does at its end: **the stand's own
  task asked Complete** through the task graph's request queue (`+0x6C2520`, state 2), through the
  gate (writer Walkup; the gate refuses every act, ending and trophy task, TaskGraphGate.h
  kForbidden). It is never a story or trophy task: it is the location's own task (map kind 13,
  `BambooGame`, the nearest within 15 m with a task Available or Active).
- The minigame itself is left first: the mod answers the script's own read of `BambooStrikeExit`
  (99), then asks Complete once the script stopped reading (the minigame is over), so the script's
  exit cannot undo it.
- Not reachable today: the script's own success branch (its sequence is a script variable; reads give
  no hint). A later probe could read the VM's locals at `+0x712161` (a mid hook gives the VM in rbx).

### 10.4 The design as built

1. While the minigame runs, a cut of the drawn katana (the mod's CutDetector: the right hand's peak
   speed, at least 20 cm of path, not a thrust) faster than `bamboo_speed` (walkup.txt, m/s of the
   hand, default 2.5; today's one logged cut was 3.8, idle moves stay under 1.8) is a clean cut. One
   line per cut: speed, path, contact height (the hand's height over the floor at the middle of the
   cut), tilt (0 level, 90 straight down), accepted or why not.
2. No strike is answered (the button sequence is not the player's any more); `bamboo strikes` (dev)
   brings back the old answers per cut.
3. After `bamboo_cuts` clean cuts (default 3, the game's first round): the exit is answered, and when
   the script stops reading, the stand's task is asked Complete (after a save-folder backup, as the
   repeat). The Resolve stat is logged before and 5 s after. `bamboo nocomplete` leaves the task.
4. Sheathing exits only when the katana was seen drawn in the hand during the strike, at least 1.5 s
   after it began, and then seen sheathed (a not-known sword state is no sheathe).
5. `bamboo repeat` keeps its reward hold: the stand turning Complete is what starts its 10 s hold.

## 11. The game's "Collect" prompt, walked up to (2026-12-16, `fix/walkup-collect`; untested in the headset)

The owner in the headset, 2026-12-16 ~14:40: "I'm in front of a reward interaction; it says
'Collect' -- this should be an auto-walk interaction."

### 11.1 What the logs say [log]

- `tsushimavr.1.log` (13:54 to 14:40): the owner stood at one prompt from 14:34:50 to 14:36:06:
  `walkup: prompt seen: interact 53986291C00 text 988D64CD572740B8 ... CURRENT, 108 cm from Jin`,
  then once a second `interact: the game's prompt: in range: the right trigger does it ... walking 5
  cm/s` (101 to 112 cm, -42 to 5 cm/s). The prompt was `Kind::Prompt` (`auto interact kind: none`:
  no row, `container 0`, class unread), so only the right trigger did it.
- 14:36:06.411 the trigger's Y started it (`CURRENT -> active`, his crouch began), and the stick
  pulled back undid it (`active -> off`); 14:36:08.611 Y again: `approach -> ready -> begin`, then
  `begin -> complete` at 14:36:13.254 (4.6 s: an animation, not the instant pickup of section 2).
- `988D64CD572740B8` is the most common text id: 17 of today's 37 `prompt seen` lines, 15 of 29 on
  12-14/15, on many objects (fixed places met again on every run, e.g. (-138079, -405764) and
  (-137377, -407762)). One id for many objects fits one verb, "Collect".
- Other ids today, not named: `1712299B53680FFA` (5), `BA786A1BEF97A24A` (4, a cluster of four
  walked past at 87 cm/s, 14:51:11), `7C5298E987FDEBEB` (3), `5F40513EECEED428` (3),
  `11B9A577026F1446` (3), `E734E0AA6A4AD40A` (2). They stay the game's prompt (the trigger).

### 11.2 As built

- `Walkup.h`: the row `collect` ("Collect (a reward, supplies, flowers, resources)", take, grab)
  with its id in the table itself (`kCollectText`), so every walkup.txt has it, the owner's own one
  included (`probe / text haiku ... / bamboo repeat` is left alone by the migration). The shipped
  walkup.txt also lists it (`probe` + `text collect 988D64CD572740B8`), so a player's old default
  (`probe`) is brought up to it at the next start (SwitchMigrate.h, ShippedHistory.h), and the line
  shows how a probe's id is added. `nocollect` leaves Collect prompts and loot to the trigger.
- A take row is `Kind::Loot` (Interaction.h). Loot's tune (the tune block's `kLoot` numbers):
  walking in on; within **200 cm** when the prompt is placed (the game's own CURRENT otherwise);
  **standing facing it within 60 deg for 0.3 s**, or walking at it (20 cm/s along his facing, or the
  stick) for **0.3 s**; only under **250 cm/s** ground speed (the new `slow` rule: a run past takes
  nothing, no retry while running; the dwell starts over once at a walk); Y 150 ms, a second try
  after 1.5 s if it is still there, then left until he walks off. `loot slow <cm/s>` in
  auto_interact.txt changes the speed (0: any).
- Never in a fight (the game's flag or an enemy within 15 m), with the sword or tanto out, the bow
  up or a gadget in hand (Y is theirs), riding, in the fist stance, a menu or a cutscene: the
  machine's blockers (`interact: pick up: would act, but ...`). The right trigger still takes it at
  once, at any speed.
- Each one taken by walking up: `walkup: AUTO-COLLECT #n (walked up, try 1): Collect (...), text
  988D64CD572740B8, interact X, N cm from Jin, N cm/s (N along his facing): Y`.

## 12. Bamboo in normal play (2026-12-17, `fix/bamboo-playable`; untested in the headset)

The owner in the headset, bout 368: "I started a bamboo strike and it's unplayable so I'm bugged."

### 12.1 What happened [log, recording]

- 08:23:27.945: the first swing met all three stalks at 3333 cm/s, before any minigame: `prophit:
  swing 249 ... type 34 CBreakable ... Bamboo ... point 8 at 3333 cm/s` (props `...3000`, `...3C00`,
  `...3600`). Their places are within a metre of the map's BambooGame location (-93654, -355546,
  19468), which is also the place of the prompt's parent. The stalks stayed whole: that hit does not
  break them.
- 08:23:30.564: the prompt (`559A67D85125C073`, "Cut bamboo") went approach, ready, begin.
- 08:23:31.487: `camlock: active camera ret=+0xA38D31 kind=scripted`, then `floating ui: play ->
  cutscene or dialogue (the game's own camera)`. The minigame **is** an outside camera with Jin in a
  scripted pose, so the mod did what it does for every scripted camera: the picture on the floating
  screen, no pose of the arms, `sword: 637 hand=-1`, the sword's state not known.
- That is why not one swing was judged ("0 not accepted"): section 10's cut detector runs only while
  the katana is known in the hand (`armed = session && BladeInHand`), and `sword.known` is false
  under a scripted camera. Sheathing could not leave it for the same reason, and A, X, Y, B, LB and
  RT were kept off the pad: the only way out was the menu button (08:23:44).

### 12.2 The choice

First person inside the minigame would need the view, the arms and the blade taken back from a
scripted scene that owns the samurai's pose and place, and the game's button round still running
behind it. Normal play has all of it already: the player's view and hands, the blade's real contact
with each stalk, and the stand's task, which section 10 completes anyway. So the minigame is never
started.

### 12.3 As built

- **The start.** The stand's id is in the table. Its prompt is taken out of the interaction machine;
  within 3 m of it the right trigger and Y are kept off the game's pad. The trigger, standing at it
  (2 m, 60 deg, 0.3 s), or simply the first clean cut begins the count.
- **The judging** (`JudgeBlade`, `SwingCuts`; fed by RealHit.cpp `MeetProp`): the blade meets a
  Bamboo CBreakable within 2 m of a BambooGame location whose task is Available or Active. Clean: a
  whole stroke, not a thrust, `bamboo_blade` (4 m/s) or more where it meets the stalk, and neither
  its way nor the blade within 20 deg of upright. One verdict a swing, however many stalks; a cut
  back the other way without resting is a new one. **Not judged: which way the edge faces** (the
  swing path has no edge direction; no logs yet to set a limit from).
- **Feedback.** Clean: sparks at the stalk, a knock in the right hand, a synthesized cut
  (JutsuSynth.h `Bamboo`; with `jutsu_sounds`), "Bamboo strike: 1 of 3". A miss: a long dull buzz,
  the fizzle, and why ("Too slow: cut faster").
- **The end.** `bamboo_cuts` (3) clean cuts ask the stand's task Complete (section 10.3: the gate,
  the save backed up first). 5 s later one line tells the Resolve stat and what the stand reads. If
  it could not be asked, the stand may be cut again at once.
- **Leaving.** Sheathing, B, walking 6 m off or 60 s without a cut drops the count. Nothing is taken
  from the player meanwhile, so there is nothing to be stuck in.
- **The minigame running all the same** (`GameLeaver`): its exit is answered after 0.2 s and every
  0.8 s while the script still reads its strikes, with the pad's RT as well from the third try.
- `bamboo repeat`: a stand just cut is offered again only after walking 30 m off and back.
- `bamboo game` (dev) is section 10 as it was; B leaves it too now.

### 12.4 Not known yet

- Whether the task turning Complete cuts the stalks (section 10.2, a guess) and raises Resolve. No
  log has a completed run. **Gap: the stalks do not come apart cut by cut.**

## Sources

- Our logs: `tsushimavr.log` to `tsushimavr.10.log`, game folder, 2026-12-14/15 and 2026-12-16
  (read only).
- The game binary (static, read only): addresses as given.
- Inverse, "Ghost of Tsushima bamboo strikes tip": rounds of 3, 5 and 7 inputs, the sequence hidden
  after the first press, the timer, Simplified Controls, resolve reward:
  https://inverse.com/gaming/ghost-of-tsushima-bamboo-strikes-tip-guide-cheat
- Steam community discussion (Simplified Controls for bamboo strikes):
  https://steamcommunity.com/app/2215430/discussions/0/4330853251136411370/?ctp=2
- GamingBolt, all collectibles and locations (hot springs, Inari shrines, haiku, Shinto shrines,
  pillars of honour, lighthouses, bamboo strikes, singing crickets, records, artifacts, sashimono):
  https://gamingbolt.com/?p=449963 and https://gamingbolt.com/ghost-of-tsushima-iki-island-guide-all-collectibles-and-their-locations
- Kotaku, hot springs: https://kotaku.com/i-love-ghost-of-tsushimas-hot-springs-1844587225
- Fextralife wiki, secrets: https://ghostoftsushima.wiki.fextralife.com/Secrets

### 12b. One clean cut (2026-12-17)

The owner: "it was just one cut that required a certain speed to cut through with 5 stalks being the fastest ... It sounds
confusing how it's designed right now. Should just be one clean cut." So the three cuts of section 12 are gone:

- The stand's stalks are counted once with rays across it (`CountStalks`), one to five; not seen: three.
- One clean cut completes it, when the blade meets a stalk at `bamboo_one` (8 m/s) plus `bamboo_step` (4) for each stalk more:
  three stalks 16 m/s, five 24. From 158 real cuts of bouts 357 to 369: median 20.5 m/s, a quarter over 26.
- Too slow: "Faster: that cuts 2 of 5". Both words are read live, to tune with the owner.

## 13. The stalks come apart (2026-12-17, `feat/bamboo-cut-anim`; untested in the headset)

The owner, after the one clean cut worked (bout 370): "Great but we need to animate a cut bamboo we can build a quick
prototype based off of our dismemberment feature to achieve the same effect."

### 13.1 The game has the cut already [static: the exe, and the player's own packages, read only]

- The stalks are seven `CBreakable` models, one a peg (data names `89D47E16...`): 96 to 100 cm long, 10 cm thick, hollow.
  Each has two break sequences: `817D2D5B21CFDB29`, the **clean cut** (hides the whole mesh and its collision, shows a
  stump, drops ONE piece, the top, 10 ms after a small effect), and `E0B87926DC1AFEFC`, which shatters it into three or
  four splinters round the cut (a failed strike's look; not used).
- The origin of each stalk IS its cut, on its axis, 23 to 71 cm above its foot. The cut faces, fitted to the stump meshes,
  are the planes `z = -slope * y`, 23.6 to 48.2 deg: side by side the seven make one slanting cut.
- **Why a hit never broke them:** a breakable's damage handler (vtable +0x1D8, `+0x58A1E0`) breaks only the sequences that
  the hit itself lists (its flags +0x90 bits 17, 18, 19 and the lists at +0x100, +0x120, +0x140). The mod's hit has none.
- The call that does it is `+0x769430 (breakable, sequence, state, HitInfo*)`, with an empty HitInfo as the game's own
  callback gives it. `+0x76D630` makes the piece: a `CBreakableFragment` (type 35) with the game's physics.

### 13.2 As built (`BambooCut.h`, `BambooCutGame.cpp`)

- At THE CUT each whole stalk of the stand is asked for its clean cut. First `Plan` puts the cut on the blade's plane
  (the blade and its way where it met): the stalk is moved along its axis to the blade's height and turned about it (it is
  round) so that the face rises the right way; then the stump is stretched back to its foot and sheared to the plane's slant,
  the top squeezed to what is left. A cut is kept 12 cm from both ends and at most 50 deg.
- The stretch, turn and place are the object's own (+0x100, +0x110, +0x120, SetWorldMatrix `+0x93F2E0`). The shear cannot
  be: it is written to the rows the palette reads (+0x150), the joints and the render proxy, and again if the game rebuilds them.
- The top gets the swing's push, a lift and a tipping spin (its own setters, as the cut limbs do). The stump's collision is
  off for 0.7 s so the top cannot catch on it.
- The tops are taken out of the world after `bamboo_gone` seconds. A stand offered again (`bamboo repeat`, or one not
  counted) has its stalks whole: the sequence's ranges the other way round, its state back to 0, its own place.
- Live in walkup.txt: `bamboo_follow` (1), `bamboo_tilt` (1), `bamboo_push` (0.08), `bamboo_push_most` (220),
  `bamboo_lift` (60), `bamboo_spin` (3), `bamboo_gone` (20), `bamboo nofall`.

### 13.3 The stalk count

"0 stalk(s) counted" in bout 370: `CountStalks` gave its rays `ignore` 0, and `groundray::CastAt` refuses a ray that leaves
nobody out (the samurai). So no ray was ever cast. Now `FindStalks` casts for breakables only (`CastProp`), with the samurai
left out, goes on behind each one met, and counts the stalks themselves, each once.

## 14. Someone to talk to (2026-12-28, `feat/talk-live`; untested in the headset)

The people of a freed village have no prompt of the game's, and the text ids of the game's own talk and vendor prompts are
still unknown, so the prompt is ours: from their spot's distance and the view
(`DialoguePlay.h PickStand`). `Walkup.h TalkGate` is the hand's side: the right trigger is ours from the least squeeze until
it is let go, never one that came there held; loot, a door, a way through, an activity and the horse go first. While our
prompt is up the log names the text id of a game prompt beside it, which may be the talk or vendor row's. The rest:
[DIALOGUE.md](DIALOGUE.md).
