# Chi-Homura (血焔, "blood blaze"): the blade's life-stealing fire (UNTESTED IN GAME)

> **Status (2026-12-10):** ✅ the skill is confirmed in the headset (README). 🧪 The black and red fire on the blade is new and not confirmed. The title's "untested" is from 2026-12-06.

The owner, 2026-12-06: "Research what the Legends samurai drain health skill is. I want to use its
sword graphics for a skill that needs a name relating to life steal and fire. Left grip on
scabbard, right grip on katana, R3 click and the effect starts on sword and around Jin to give
him an aura of it." The name is one constant (`chihomura::kName`); the owner chose Chi-Homura.

Code: `src/game/ChiHomura.h` (the rules, tested in `tests/chi_homura_selftest.cpp`),
`src/game/ChiHomuraGame.cpp` (the game's side). Research, with the exe's offsets and the
sources: `build/housekeeping/captures/LIFE-FIRE-SKILL-2026-12-06.md`.

## The Legends ability it follows

The Legends Samurai's **Spirit Pull** ("While active, your Spirit Pull passively siphons health
from a nearby enemy", rank 1, 36 s;
[Fextralife](https://ghostoftsushima.wiki.fextralife.com/Samurai+Abilities+and+Perks)). In the
exe the Samurai's role ability is the **vampire sword**: `RoleAbilityVampsword`, with the kinds
`VampLeech` (Spirit Pull), `VampExplode` (Explosive Blade), `VampTaunt`, `VampSwordHeal`, the
stats `VampLeechCount` and `VampExplodeRadiusScale`, and next to them `FireBladeLegends`. Their
effects are data in the archives: no effect ID for them is in the code.

## How it plays

1. **The pose** (`chihomura::PoseOf`, a weapon of the katana class: `IsKatanaClass`, to move
   into the weapon system's `weapon::WeaponClass`). The owner, 2026-12-07: "Even if the scabbard
   is floating or whatever, just go ahead and allow it to be triggered whenever you put the
   katana-class weapons sheathed and do that gesture." **Sheathed** (stored, sheathed, being
   drawn, or sliding with the blade still in it): the left grip holds the scabbard or is pressed
   within 60 cm of it (or anywhere, when its distance is not known), and the right grip holds
   the hilt or is pressed within 35 cm of it (NativeDraw's `hold` and `reach`). **Drawn**: as
   before, the left grip holds the scabbard and the sword is in the right hand. The katana in
   the left hand (dual wield) is not it. Every tap it does not take is logged with its reason
   (`Chi-Homura: the click refused: the right grip is not on or near the hilt (the tap goes on
   to Kage-Kubi or the crouch)`).
> **2026-12-17 (the owner, bout 373: "Remove chi homura from RT with kantana"):** its hand sign alone
> starts it now (`gesture sign`, the default). The right trigger with a sword is the air dash's, in the air.
> `gesture trigger` brings the hold back.

2. **The gesture** (since 2026-12-08 the right trigger held 0.5 s with the pose; the R3 tap below
   is `gesture click`): a tap of the right stick click (R3, read through OpenXR's right stick click
   action and StickShift's tap). With the pose held the tap is Chi-Homura's: neither the game's
   crouch nor Kage-Kubi gets it (`input: the right stick click's tap is Chi-Homura's`).
3. **The gate**, in order: off, no Jin, the pose let go, dead, downed, a cutscene, a menu, on the
   horse, a game move or Kage-Kubi running, it burns already, the cooldown (from the end), not
   enough Resolve. A refused click buzzes lightly and logs `Chi-Homura: the click refused: ...`.
4. **It lights**: the cost is spent (Mushin's way: `mushin.txt`'s `resolve at`; free while
   Resolve is not known, free with `infinite_resolve.txt`), both hands buzz, the focus sound
   plays, and `Chi-Homura: BEGINS (the sword sheathed|drawn): ...`.
5. **While it burns** (12 s, or until the sword goes back into its scabbard after it was drawn
   out into the hand; a blade that only slid in the scabbard is no draw, bout 227):
   every hit Jin (or his weapon) lands on a person of another team gives Jin back `steal` (25%)
   of the health the hit took, never above his most, never reviving him
   (`Chi-Homura: drain N: X lost 40.0 (amount -40.0): Jin 50.0 -> 60.0 of 150.0`), with a tick
   in the right hand. The game's hit is read at the start of its damage function (`+0x694180`,
   HitLog's hook): the amount at hit `+0x94` kept to the target's health (`+0x1974`); Jin's
   health is written at `+0x1974` (his most at `+0x1970`).
6. **It ends** (`Chi-Homura: ENDS (why): N drain(s), H health stolen`): its time, the sheathe,
   death or downed, a cutscene, a menu, `off`, or the pose job stalling for a second. The kept
   effects fade out (`fade`), the cooldown starts.

## Where the fire is, and why nothing was ever found (2026-12-08, evening)

Static research on the pinned exe (v1053.9.1110.1020) and the extracted `core_common.sprig`,
`hero.xpps` (read only, clean room). Tags as in the catalogue: [static], [data], [log].

1. **The bug: a table row's second word is a holder, not the resource.** [static, data; sure]
   The game's search `+0x9D4D70` ends `mov rax, [rows + i*16 + 8]; test rax, rax; je;
   mov rbx, [rax]` (`+0x9D4DED`): the resource is the holder's first word. Chi-Homura and grass
   touch read the kind at holder+0x10, so **every name failed the kind check whatever the table
   held**: grass touch's `not found in Jin's or his parents' tables` for all four names (bouts
   of 2026-12-08) is this. The packages agree: core_common's table holding `fire_blade` has
   8-byte-apart slots (`0xE78A20..0xE78C58`) as its second words.
2. **How TRIGGER_PSYS resolves a name** [static; sure]. `+0xCEFC60`: the table is the SCRIPT
   OWNER's (`[ctx+0x10]`, then `[[[owner+0x28]+0x30]]`), the hash `[ctx+8]`, the entity the
   native's first argument; `+0x58DA70` searches that one table, checks the kind (0x3C8) and calls
   `+0x747E30`. Its sibling native `+0xCFD3F0` uses its first argument's table. `+0x747E30` has
   that one caller: **every psys the scripts start comes from the prefab table of the object
   that runs the script.**
3. **No global name-to-psys map.** [static] All 47 callers of `+0x9D4D70` pass one object's
   table (an object's `+0x28` data, a sound/action table, an animation db); some try a second
   object's after the first (`+0x876EBA`, `+0x6A13C5`), none a global registry. The resource
   maker (`+0x59F740`) registers nothing by name. So the "global" lookup is the walk the objects
   allow (below).
4. **The fire blade's psys name is `fire_blade`, not `fireblade`.** [data] In core_common
   `fire_blade` (`0x1C1967A7C7053839`) is **a row of a 72-row prefab table** (file `+0x1CBDA858`)
   beside `arrow_fire` (`0xD18FED74256417E8`), the fire arrow; core_common is always loaded.
   `fireblade` is only in the scripts' generic by-name op (`0x1ADC`, the same op as `vox_alert`;
   20 copies in core_common, one in hero.xpps): most likely the skill's or the buff's name
   (`FireBlade` is a skill, a buff and a gadget kind in the exe). Which object owns that table
   (Jin's hero prefab, the katana's, a fire gadget's) is only known in the game: `list` now logs
   every table of the search with its source.
5. **Fire arrows as the fallback**: `arrow_fire` sits in the same table as `fire_blade`, so
   whatever object holds one holds the other; it is now the `firearrow` entry's first name and
   in the `fireblade` entry's list.

**The lookup now** (`src/game/PsysLookupGame.cpp`, the order in `EffectCatalogue.h`
`SearchOrder`, tested): the katana's table, its parents' (up to six), Jin's table, his parents'
(for the aura and the drain Jin's chain comes first), then the tables of Jin's things (his
children: the scabbard, the bow, his gear, up to 32), then a live psys under the katana or Jin
whose own name hash (resource `+0x18`) it is. A table met twice is read once. Each find logs its
source: `Chi-Homura: effect: blade `fireblade`: psys 1C1967A7C7053839 (fire_blade) found in
Jin's table (owner ..., table ...; 9 table(s) in the search)`, or `NOT in any of the 9 table(s)
searched ...`. Grass touch uses the same search (`displacement psys ...: found in ...`).

## The global scan (2026-12-09, bout 243)

Bout 243 lit it (`TEST: BEGINS`) but found nothing: **the 27 tables of the katana, Jin, their
parents and Jin's things held no particle system at all** (`list: 0`), whatever the name. Grass
touch's search found none either in every bout (`grass touch: no displacement psys found: nothing
fed`): the grass parting the owner saw on 2026-12-08 is the game's own, not ours.

Why [static, data]: the 72-row table holding `fire_blade` and `arrow_fire` (and the short name
`BELL`) sits in core_common among script data: it is a table of a SCRIPT resource, not of a
prefab near Jin. TRIGGER_PSYS (`+0xCEFC60`) reads the table of the script that runs (`[ctx+0x10]`
then `[[[x+0x28]+0x30]]`); no exe global points at that script, and the trigger itself
(`+0x747E30(psys, entity)`, confirmed: `+0x8488A0(psys, [entity+0x30], entity, 0)` instances it,
`+0x846750` parents it) takes the resource, not a table. So the resource is found directly.

**The scan** (`src/game/PsysIndex.h`, tested in `tests/psys_index_selftest.cpp`;
`src/game/PsysIndexGame.cpp`): once, on a background thread, 10 s after Jin is first there (or at
the first psys not found near Jin), every committed private or mapped region of the game's memory
is read (VirtualQuery; no images, guard, no-cache or write-combined pages; every read guarded;
bounded at 96 GB and 60 s), two ways in one pass:

- **a table row**: a word equal to a wanted name (every catalogue name, and any name looked up),
  the next word a holder whose first word is a resource of kind 0x3C8 with a vtable in the exe:
  what the game's own search reads (`+0x9D4DED`, then `+0x58DA86`);
- **its own name**: a resource whose kind at +0x10 is 0x3C8, its first word a vtable in the exe,
  its +0x18 its name hash.

The lookup (`psyslookup::Find`) tries the tables near Jin first, then the live ones, then the scan's
index (`Source::Global`). The resource is checked again before each use (its vtable, its kind, a
row's holder still holding it); a stale one asks a rescan (at most 4 scans a session). A burn that
starts while the scan runs waits for it (`WAITING for the global scan`), then starts the fire.

The log: `psys index: scan 1 started ...`, then `psys index: scan 1: N MB in R region(s), T ms ...;
P psys by their own name (D distinct), ... table row(s) holding a psys`, the psys vtables seen, each
wanted row found (`row 1C1967A7C7053839 (fire_blade) at ...: holder ..., resource ..., kind 0x3C8: a
PSYS (its own name at +0x18 agrees)`, or `kind 0x...: not a psys`), the catalogue's names found
(`psys index: `fire_blade` (fireblade): psys ... by a table row ...`), and **the owner chase**:
from the row back to the table's first row, then pointer passes for the table (+0x30 its rows), its
holder, the prefab data (+0x30) and the object (+0x28), each logged with its vtable
(`psys index: owner chase 4 (object ...): ... -> <object> (vt exe+0x...)`). Then Chi-Homura:
`effect: blade `fireblade`: psys 1C1967A7C7053839 (fire_blade) found in the global scan: a table row
at ...`, and `... STARTED on <katana>`.

If the scan finds `fire_blade`'s row but `not a psys` (another kind), or none of the names: the
lines say which, and the next step is the owner chase's object (its vtable names the script or
prefab that owns the fire) and `probe` with Way of the Flame.

## Our own fire (2026-12-10): always visible feedback

The owner, 2026-12-10, after lighting it (the haptics fired, `BEGINS ... 1.0 Resolve spent`):
"There's no visual feedback right now ... We need some sort of crazy looking flame or something on it."

**Why the game's fire still shows nothing** [log, 2026-12-10 13:17]. The global scan (`psys index:
scan 1: 4438 MB ... 6 psys by their own name (1 distinct)`) found the rows of `fire_blade`,
`arrow_fire` and `fire_glow`, but the resources they hold are of **kind 0x2D1** (one 0x2E7), not a
psys (0x3C8): `row 1C1967A7C7053839 (fire_blade) at ...: holder ..., resource 0, kind 0x2D1: not a
psys`. And the whole of the game's memory held only ONE distinct psys by the 0x3C8 layout. So the
names are wrappers of another resource class (most likely an effect/prefab that owns the psys and is
streamed in when used), and TRIGGER_PSYS cannot start them. Next steps on the game's side (not done):
find what takes a kind 0x2D1 resource (a prefab spawn native) and whether its holder is loaded on
demand. Static note: `C:\Apps\ghidra_projects\Got.exe` is NOT the pinned build (its kind check sits
at +0x58D929, the pinned one at +0x58DA86), so offsets from it must be shifted.

**Our fire** (`src/render/FlameMath.h`, `src/render/Flame.cpp`, `shaders/flame.hlsl`; tested in
`tests/flame_selftest.cpp`, which also draws it on the software device): while it burns,

- **the blade**: 12 tongues of fire (`fx points`) from the guard to the tip of the drawn katana (either
  hand: `realhit::HeldBladeEnds`), placed again every image so they follow the blade; each rises
  along the world's up, sways, flickers and throws two embers; the steel itself glows red-hot along
  its line. Lit while the sword is sheathed (the owner's gesture), the blade's fire appears as it
  comes out.
- **the aura**: 6 tall tongues (`fx aura`) in a slowly turning ring 42 cm round Jin's feet (his
  place, read on the game's thread), seen when looking down; shown from the moment it lights.
- a flare as it lights (1.8x, 0.5 s) and a 0.4 s fade as it ends. Colours: a white-gold heart,
  orange, crimson edges (the blood blaze). Light is added (as the sparks), in both eyes with one
  time per stereo pair, over the world and under the HUD; **no depth test** (the sparks' path has
  none; the blade is in the hand, in front of the world). Also in the window for recordings with
  `window_sparks.txt`. Its pipeline is the overlay `flame` (`no_flame_pipeline.txt` leaves it out).

The log: `Chi-Homura: fx own `blood blaze` (our shader, shaders/flame.hlsl) spawned at 12 points
along the blade (guard to tip, following it each image) and 6 round Jin; size 1.00, intensity 1.00
(fx both, no game psys)`; sheathed: `fx own: the blade is not in a hand (sheathed): 6 flame(s) round
Jin now, the blade's when it is drawn`; a game psys: `fx game <hash> (<name>) spawned at 1 point
along the blade (the katana's origin: the psys places itself)`.

**It no longer ends at every kill move.** `ENDS (the pose job stalled)` was logged 32 times on
2026-12-10: while the game has Jin's body (a pair, a finisher) the draw is not posed, Drive was
not called and after 1 s the burn ended. That branch now keeps it alive (`PoseJobAlive`).

| Word (chi_homura.txt) | Default | |
|---|---|---|
| `fx game` / `own` / `both` | both | game: the game's psys, ours only while none burns on the blade; own: ours only (the game's not looked up) |
| `fx_key <hex|name>` | none | a game psys for the blade before all else (then the catalogue) |
| `fx size <x>` (`fx_size`) | 1 | 0.25 to 4: the tongues' size |
| `fx intensity <x>` (`fx_intensity`) | 1 | 0 to 4: their light |
| `fx points <n>` | 12 | 1 to 14 along the blade |
| `fx aura <n>`, `fx aura off` | 6 | 0 to 6 round Jin |
| `fx color <name>` | black-red | crimson, blue, violet, white-gold, green, black-red, spirit (read live) |
| `fx color <r g b>` | | one colour, 0..1 or 0..255: it at the edge, lighter inside |
| `fx ignite <s>` | 0.4 | 0 to 3: the fire runs up the blade, guard to tip |
| `fx die <s>` | 0.6 | 0 to 5: it dies down the blade, tip to guard, embers left 0.5 s |

**2026-12-10 evening** (the owner, seen live: "Beautiful"). The colours are a ramp the shader
takes as root constants (`flame::kRamps`: heart, middle, edge). **Black-red is the default** (the
owner's pick): the core hides the world behind it (the blend is now colour + world x (1 - alpha);
alpha is 0 for every other colour, so they stay plain added light) and gives no light, a deep red
rim runs round its outline and a red halo outside it, so it reads as fire against a bright sky
(checked over white on the software device: `flame_selftest` "dark core"). **In and out**
(`flame::FrontAt`, `ApplyFronts`): no all-at-once start. As it lights, a front runs up the blade
from the guard in `ignite` s; each tongue grows as the front passes it, brightest at the leading
edge, and the steel's glow follows the front. Lit sheathed, the blade's front starts as it is
drawn (again at each draw). At the end a front runs down from the tip in `die` s; each tongue
shrinks and fades as it passes, its embers last 0.5 s more. Sheathed at the end, the blade's fire
goes with the blade. The aura's ring takes the same timing round the ring.

Test (untested in the headset): light it (or `test`), look at the blade and down at the feet; the
log line above says how many points; if nothing shows, look for `flame: ready` / `pipeline: flame`.

## How it is lit (2026-12-08): the hold, `test`

Bouts 236 and 237: every R3 tap was refused (`the sword is neither sheathed nor in the hand`),
and R3 is also the crouch. So:

- **The hold (default)**: the same pose (the left grip on or near the scabbard, the right on or
  near the hilt; or drawn with the left grip on the scabbard), and **the right trigger held
  0.5 s**: `Chi-Homura: the right trigger held 0.5 s with the scabbard and the hilt gripped: lit`.
  Letting go of the trigger arms it again. R3 is then left to the crouch and Kage-Kubi.
- `gesture click`: the old R3 tap back (alone); `gesture both`: either. `hold <s>`: 0.1 to 3.
- **`test`** (or `always`): no gesture: it lights by itself whenever the katana is drawn in the
  hand (free, no cooldown), burns while it stays drawn, goes out at the sheathe, and lights again
  at the next draw: `Chi-Homura: TEST: BEGINS (the katana drawn in the hand)`. A refusal (a
  cutscene, the horse) is logged once: `TEST: the katana is drawn but it does not light: ...`.

## The sword's trigger (2026-12-11, the default)

The owner, after a bout where every later hold was `the click refused: still cooling down (12.0 s
left)` and he could not tell: "if it's a sword class weapon, so like a katana or like a Mongol
weapon or something like that, that is not a tanto, let's make it so right trigger starts that
skill, because left on the scabbard is going to lock you out if you're ever dual wielding".

- **`gesture trigger`** (the default; `hold` and `sword` are the same word): the right trigger
  held `hold` (0.5 s) while the RIGHT hand holds a sword-class weapon (`WieldOf`): the katana
  drawn in it, or an enemy's sword taken into it whose game type is `Kind::Sword` in
  WeaponTypes.h (katana, saber, hook sword, elite sword). Never the tanto (also not when it is
  pinched beside the katana), never a dagger or a spear, never bare hands. No scabbard grip.
- **Still**: the clock starts again while the right wrist moves 300 cm/s or faster against Jin's
  body (a swing; Mushin's strike speed), so a trigger squeezed through a fight is no cast.
- **A fresh press**: a trigger already held when the sword comes into the hand counts only after
  a let-go; so does a press the dual wield pinch took (it takes the tanto into the katana's fist
  with the trigger: `TriggerSpent`).
- **The answer is felt**: lit, one long strong pulse in both hands; cooling down, two short ticks
  in the right hand and `Chi-Homura: cooling down, N s` on the banner strip (the Resolve readout's
  place; never over an item's banner); any other refusal, one light buzz (`PulsesOf`).
- `gesture pose`: the old scabbard and hilt pose with the trigger; `gesture click`: the R3 tap with
  the pose; `gesture both`: the sword's trigger or the tap.

Right trigger conflicts while a sword is in the right hand: the dual wield pinch (above); the
interaction's trigger is already off while a sword is out; the fist gate, the charge and the hand
signs need empty hands; the blade wipe is the free hand's trigger. The game still gets the right
trigger as before (the old hold did not keep it either).

## The effects (2026-12-08: the game's particle systems)

The research of 2026-12-08 (`build/housekeeping/captures/EFFECT-CATALOGUE-2026-12-08.md`) found
that the first spawn (`+0x5B4600`, its "library" of 328) is the game's **audio events**: the
library is common_sound.sprig's sound bank. That is why nothing ever showed. The particle
systems are resources of kind 0x3C8, named by the game's string hash (`h*101 + c`, lower case)
and kept in an object's prefab table; the script native TRIGGER_PSYS finds one by its name and
instances it on an entity (`+0x747E30`). The psys carries its own placement: no joint is passed.

All on the game's thread (the steady blend hook), every piece byte-checked at start
(`Chi-Homura: the game's particle systems found (trigger +0x747E30, kind 0x3C8 check +0x58DA86,
stop +0x74DC30)`):

- **The blade** (`blade <word>`, default `fireblade`): the catalogue entry's names
  (`src/game/EffectCatalogue.h`) are looked up in the search above (the katana's chain, Jin's, his things'); the first
  particle system found is instanced on the katana, kept, stopped at the end (`+0x74DC30`) and
  given back. It is started once a burn (again only on another katana); whether it is a loop or
  a one-shot is logged a second in (`a second in: still running` / `over`).
  `Chi-Homura: effect: blade `fireblade`: psys <hash> (<name>) found in the katana's table`, then
  `... STARTED on <katana>`; or `none of its 6 name(s) is a particle system in the katana's or
  Jin's prefab table: NOT spawned`, and the `list` follows.
- **The aura** (`aura <word>`, default `burn`): the same, on Jin.
- **The drain** (`drain <word>`, none by default): on each drained person (his own table, then
  Jin's), stopped 1.5 s after it began (a loop would run on). The blood shot `0xBEC8C1DA3C341B99` is a **sound**: it stays as
  the drain's sound (`drain <hex>` another, `drain 0` none).
- `effect <hex|name>` / `aura <hex|name>` name a particle system directly (a name is hashed).
- `sound <hex>`: one of the game's audio events on the katana's origin (joint -1). The katana has
  no joints: a joint on it crashed the game (bout 230), `blade joint` is refused there.

The catalogue's words: on the blade `fireblade` (`flame`), `firearrow`, `vampsword` (`legends`),
`explode`, `glow`, `ashes` (`embers`), `torch`; round Jin `burn` (`onfire`), `drainaura`,
`charm`, `smokeheal`; on the drained `leech` (`spiritpull`), `poison`, `hunter`. Which of them
Jin's and the katana's tables hold is only known in the game.

### `list`, `cycle`, `probe`

- `list`: every particle system in the katana's and Jin's prefab tables, with the catalogue's
  name when it knows the hash: `Chi-Homura: list 3/41: psys <hash> (<name>) on Jin's table`.
  Also logged by itself when the blade's entry is not found. `list sounds`: the audio bank.
- `cycle` (`cycle <n>` from the n-th): light it, draw, and each R3 tap while it burns puts the
  next particle system of that list on the blade (`Chi-Homura: cycle 4/41: blade psys <hash>`);
  no cooldown, the clock restarts. Name the one that looks right with `effect <hash>`.
- `probe` (read only): the audio events on Jin, his things or near him (`probe: sound ...`), and
  now each particle system the game instances under Jin or one of his things (`+0x8488A0`,
  byte-checked): `Chi-Homura: probe: PSYS <res> on one of Jin's things (the katana?): parent ...,
  name hash <hash> (...) in Jin's table`. Use Way of the Flame with it: that line is the fire
  blade's own particle system.

## chi_homura.txt (a development switch: on without the file)

| Word | Default | Range |
|---|---|---|
| `off` / `on` | on | |
| `test` / `always` (lit whenever the katana is drawn) | off | |
| `gesture trigger` (also `hold`, `sword`) / `pose` / `click` / `both` | trigger | |
| `hold <s>` (how long the right trigger is held) | 0.5 | 0.1 to 3 |
| `time <s>` | 0 (no limit: a toggle, 2026-12-11) | 0, or 1 to 120 |
| `steal <share>` (of each hit's damage) | 0.25 | 0 to 2 |
| `cooldown <s>` (from the end) | 0 (none, 2026-12-11) | 0 to 600 |
| `cost <Resolve>` | 1 | 0 to 10 |
| `sheathe 1` (the sheathe after a draw ends it) | 0 (2026-12-11: it stays lit) | |
| `blade <word>` (a catalogue entry), `blade off` | `fireblade` | |
| `aura <word>`, `aura off` | `burn` | |
| `drain <word>` (a psys on each drained enemy) | none | |
| `effect <hex|name>` (a psys for the blade, up to 4) | none | |
| `aura <hex|name>` (a psys round Jin, up to 4) | none | |
| `sound <hex>` (an audio event on the katana, up to 4) | none | |
| `drain <hex>` (the drain's sound), `drain 0` (no sound, no psys) | the blood shot | |
| `blade points <n>` | 3 | 1 to 8 |
| `blade from <cm>`, `blade to <cm>` | 20, 80 | 0 to 150 |
| `blade joint <n>`, `aura joint <n>` | -1 (the root) | -1 to 4095 |
| `aura up <cm>` | 90 | 0 to 250 |
| `every <s>` (a one-shot spawned again) | 0.4 | 0.05 to 10 |
| `fade <s>` (a kept effect's fade at the end) | 0.4 | 0 to 5 |
| `probe`, `probe radius <m>` | off, 5 | up to 50 |
| `list`, `list sounds`, `cycle`, `cycle <n>` | off | |

## Not built yet

- **The burn on enemies.** The game has its own melee fire (the stats `MeleeBurnChance`,
  `MeleeBurnDuration`, `MeleeBurnDmgScale`; the hit-reaction flag `0x100000 Ignite`), but where
  Jin's stats live and which request field carries the flag are not known.
- **The game's own vampire sword** (`VampLeech`, `FireBladeLegends` as a buff on Jin): how the
  game gives a hero a buff was not traced.
- **A heal through the game** (`HEAL_HIT_POINTS`, `SET_HEAL_HIT_POINTS` natives): not traced; the
  plain write of `+0x1974` is used.

## Test plan (2026-12-08 evening: see the fire first)

1. `chi_homura.txt` with the one word `test`. Draw the katana: the log says `TEST: BEGINS`, then
   `effect: blade `fireblade`: psys ... found in <source>` and `... STARTED on <katana>`. Look
   at the blade. Sheathe: `ENDS (the sword went back into its scabbard)`; draw again: lit again.
2. If `NOT in any of the N table(s)`: add `list` (every psys of every table, with its source),
   then `cycle` with `test` and tap R3 while drawn to step through them.
3. Without `test`: draw the katana (or take an enemy's sword) into the right hand, hold the right
   trigger 0.5 s with the hand still: `asked`, then `BEGINS`. R3 alone still crouches. `gesture
   pose` for the scabbard and hilt pose, `gesture click` for the old tap.

## Test plan (the first bout)

1. Start the game from the launcher with no `chi_homura.txt`. The log at start:
   `Chi-Homura: the game's particle code found ...` and `chi_homura.txt not there (on by default): ON`.
2. In a fight, left grip on the scabbard, right grip on the hilt, tap the right stick click:
   `BEGINS`, a strong buzz, no crouch. Without the pose the tap still crouches; with the tanto it
   is still Kage-Kubi.
3. Get hurt, then land hits: `drain N ... Jin a -> b`, the health bar rising, a red burst (the
   blood shot) on each drained enemy.
4. Sheathe after drawing: `ENDS (the sword went back into its scabbard)`; tap again at once:
   `refused: still cooling down`.
5. With `probe` in `chi_homura.txt`: use Way of the Flame if Jin has it, a fire bomb, a fire;
   send the log.
6. (2026-12-08) The fire: the log after BEGINS says which particle system the blade and the aura
   got, or that none was found and what the tables hold (`list`). With `cycle`, tap through them.

## The toggle (2026-12-11)

The owner: "Make the spell last forever until you turn it off. Make it more like a toggle" ("Yes and
Mushin as well"). `time` 0 (the default) is no time limit. While it burns, its gesture (the sword's
trigger hold, the pose's R3) or its sign turns it off: a firm pulse and "Chi-Homura: off" on the
banner (`ChiHomura.h Burn::Stop`, End::Toggled). Sheathing no longer ends it (`sheathe 1` brings that
back); it stays lit and shows again on the next draw. It still ends when Jin dies or is downed, in a
cutscene or a menu. `test` still goes out at the sheathe.
