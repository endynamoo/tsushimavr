# The onryō's arts: new jutsu, stealth skills and a skill tree (research, 2026-12-16)

> **Status:** research only, on `research/jutsu-tree` (from `test/beta` f1c0c3779). No feature code.
> Nothing here has run in the game. Every number is a starting value for the headset to tune.

The owner, 2026-12-16 ~11:10:

> "Research more jutsus to add, to replace copies of Legends skills. We need the basics like shield,
> health, damage, fireball, lightning, ghost kunai that auto attack."
> "Sneaking jutsu and skills are needed too."
> "Research a jutsu skill tree while you're at it."

Tags: **[repo]** in the mod's code on test/beta (file:line); **[branch]** on an unmerged branch;
**[static]** read in the pinned exe (v1053.9.1110.1020) by earlier research, cited by its doc;
**[public]** a public source (section 9); **[guess]** not checked; **[new]** to be built.

Related: [JUTSU.md](JUTSU.md) (signs, seals, the shipped spells), [SNEAK.md](SNEAK.md) (the sneak
rebuild's numbers), [CHI-HOMURA.md](CHI-HOMURA.md), [EFFECTS.md](EFFECTS.md) (what the game lets the
mod spawn), [HUD-PERIPHERAL-CUES.md](HUD-PERIPHERAL-CUES.md), [RE-NOTES.md](RE-NOTES.md)
("Experience and technique points", "Enemy awareness"), `build/housekeeping/captures/KI-SYSTEM-DESIGN.md`.

---

## 0. For the owner (the short version)

**The new set: 11 arts of our own, in four schools.** Each is one word, so each is its own button.
The first sign names the school, the second the art. The six basics you asked for are known from
the first minute; the sneaking arts are earned.

| School (first sign) | Art | What it does | Ki | Replaces |
|---|---|---|---|---|
| **Combat** 武 (both back) | **Urami** 怨 "the grudge" | Blade empowerment, a toggle: hits mark enemies, 3 marks burst; every enemy takes one strike fewer | 1, then 0.1 a burst | Chi-Homura |
| **Elements** 天 (left forward) | **Onibi** 鬼火 "demon fire" | A ball of ghost fire in your hand; throw it, it homes like the kunai and burns | 1 | (new) |
| | **Ikazuchi** 雷 "thunder" | Point: a bolt from the sky strikes that enemy (two strikes' damage and a stun) | 2 | Hachiman's Fury |
| **Spirit** 霊 (right back) | **Gofu** 護符 "warding talisman" | Shield: three paper talismans circle you, each eats one hit | 1 | (new) |
| | **Hitodama** 人魂 "soul flame" | Heal: soul-flames flow into you, a quarter of your health | 1 | (new) |
| | **Tsukumo** 付喪 "tools with a soul" | Ghost kunai: three spectral kunai orbit you and strike nearby enemies on their own | 2 | Spirit Dog |
| **Stealth** 影 (left back, right forward) | **Sumigakure** 墨隠れ "hiding in ink" | Ink cloak: enemies cannot fill their meters for you; the game's smoke breaks their sight | 1 (or a smoke bomb) | Kemuri |
| | **Kagefumi** 影踏み "shadow step" | Point at a spot within 8 m; you are there, silently | 1 | (new, earned) |
| | **Reigan** 霊眼 "spirit eye" | Ghost sight: every enemy within 40 m glows through walls, coloured by what they know | 1 | (new, earned) |
| | **Nukegara** 抜け殻 "the cast-off shell" | Decoy: a husk of you stays behind and draws them; upgraded, it is thrown as a lure (Kodama) | 1 | (new, earned) |
| | **Shijima** 静寂 "silence" | 30 s in which enemies cannot hear you (two hands only) | 1.25 | (new, earned) |

Kept as they are (the mod's own, not copies): **Ghost Host** (Spirit), **Genjutsu** (Spirit),
**Shuradō: Kanashibari** (the secret, outside the tree), the **Guide** sign (the VR menu).
2026-12-18: Ghost Host is reworked as **Bunshin** 分身, the shadow double (id `ghost_host` kept; the owner:
"Ghost host needs to be reworked it doesn't make sense and is too powerful"): one double steps out
beside the onryō for 8 s and echoes the next 3 strikes that land onto the nearest other enemy within
6 m (one strike of his hits-to-kill floor each); II Kasane 4 echoes and 10 s, III Kage-uchi each echo
staggers (never a boss); 2 Ki. The rule and ghost_host.txt's words: `src/game/jutsu/ShadowDouble.h`.

**Stealth skills (passive), section 3:** quieter steps (Nukiashi), quiet at a faster pace
(Kagebashiri), deeper cover (Kakure), longer assassination reach (Kagenote), a grace before each
enemy's meter fills (Kasumi), an earlier tell (Mimi). Each one moves a number the sneak rebuild
already has (`sneak.txt`).

**The tree, section 4:** four schools, three tiers; points are **Tama** 魂 (souls), earned by
kills, assassinations, standoffs, freed camps and fortresses, Oni elites, raids held and rewards
found (shrines, haiku). The game's own experience is already stopped by the mod; its grants can be
turned into Tama instead (the hook exists). Respec is free out of combat. Six loadout slots, a
seventh from the Spirit school's capstone. The VR page is **Skills** (it takes the Jutsu page's
place; the loadout is a view in it). The save is `tsushimavr_skills.json` beside
`tsushimavr_gear.json`, plus one per save slot.

**For the beta (Fri 12-18), section 6:** the six basics plus Sumigakure, the new sign table with
its migration, and a first Skills page (Tama, learn the earned arts and the stealth skills). The
upgrades (II, III), Shijima, Nukegara and the experience redirect come after.

**Decisions for you (one line each):**
1. Chi-Homura goes (its fire look and toggle become Urami's; its life steal moves to Hitodama II)?
   Or keep Chi-Homura as a fifth Combat art beside Urami?
2. The names (all original Japanese words, section 2.3), and "Tama" for the points.
3. The page: "Skills" replaces "Jutsu" on the first page (7 pages is the menu's most), OK?
4. The basics learned at the start (recommended), or bought with starting Tama?

---

## 1. What exists today, and what is a Legends copy

| Jutsu (id) | Signs today (two hands / one hand) | Origin | Verdict |
|---|---|---|---|
| Ghost Host (`ghost_host`) | `R+90` / forward | The mod's own clones and echoes (GhostHost.h); its spawn sound is Legends' | **Keep** |
| Chi-Homura (`chi_homura`) | `L+90` / in | The Legends Samurai's **Spirit Pull** / vampire sword (`RoleAbilityVampsword`) [CHI-HOMURA.md] | **Replace** |
| Kemuri (`kemuri`) | `R-90` / back | After the Legends Assassin's **Toxic Vanish** [JUTSU.md 2.2] | **Replace** |
| Guide (`guide`) | `L-90` / out, out | The VR menu | Keep |
| Hachiman's Fury (`hachiman`) | `L-90R-90 L+90R+90` / out, back | The Legends Samurai's ultimate, under **the game's own name** | **Replace** |
| Spirit Dog (`spirit_dog`) | `L-90R+90` / out, in | The Legends Ronin's **Spirit Animal** | **Replace** |
| Genjutsu (`genjutsu`) | `L+90R+90` / out, forward | The owner's design | Keep |
| Shuradō: Kanashibari (`kanashibari`) | `L+90R-90 out in` / none (secret) | The owner's design | Keep |

[repo] `src/game/Jutsu.h:49` (the Spell enum), `:69` (kSpellTable), `:126` (DefaultRule: costs, no
cooldowns since 2026-12-11), `:164` (PowerOf, the two-hand power); `src/game/HandSigns.h:136`
(kBetaTable, the shipped two-hand table); `src/game/OneHandSeal.h:104` (the one-hand table,
`kMaxTips 2` at `:82`); `src/game/JutsuGame.cpp:98` (Start: each spell's effect); `src/game/Ki.h:178`
(DefaultCost), `:196` (DefaultGain); `src/game/JutsuLoadout.h:51` (6 slots).

Outside the jutsu, the war table's four loadouts are the Legends class names (Samurai, Hunter,
Ronin, Assassin; `WarUpgrades.h`, WAR-TABLE.md). Not part of this task; section 5.4 suggests
folding them into the schools later.

---

## 2. The onryō's arts (the new jutsu)

### 2.1 The sign system: school first, then the art

Today every one of the eight two-hand first signs is taken (six single-sign spells and two chain
starts, Hachiman's and Kanashibari's), and the one-hand seal has two tips at most. Replacing the four Legends copies frees four
first signs: `L+90`, `R-90`, `L-90R-90`, `L-90R+90`. Each becomes a **school sign**, the same sign
its old spell had where that fits (the fire's `L+90` stays with fire, Hachiman's both-back stays
with the blade):

| School | Two hands (first sign) | One hand (first tips) | Was | Why this sign |
|---|---|---|---|---|
| Elements | `L+90` left forward | in | Chi-Homura (fire) | fire keeps its sign |
| Spirit | `R-90` right back | back | Kemuri | the shield and the heal are cast mid-fight: the fastest sign (one hand, two tips) |
| Combat | `L-90R-90` both back | out, back | Hachiman's start | the blade keeps the draw-back |
| Stealth | `L-90R+90` left back, right forward | out, in | Spirit Dog | cast calmly from cover; an opposite pair, which the recogniser already guards (below) |

The **art's sign** then means the same thing in every school, so a player learns four school
signs and a handful of art signs, not 15 chains:

| Art sign (two hands) | One-hand tip | Its sense |
|---|---|---|
| `R+90` right forward | forward | strike, send out (Onibi, Tsukumo, Kagefumi) |
| `L+90` left forward | in | raise (Gofu's ward, Ikazuchi's call, Reigan's eye) |
| `L-90` left back | out | draw in (Hitodama), leave behind (Nukegara) |
| `R-90` right back | back | veil (Sumigakure) |
| `L+90R+90` both forward | forward (after out, back) | the thrust (Urami, as Hachiman's second sign was) |
| the school sign again | none | Shijima (two hands only) |

**The full two-hand table** (the shipped `hand_signs.txt`, replacing `kBetaTable`):

```
probe
step 90
tolerance 29
hold 0.15
timeout 2.7
purity 47
menutap 1
settle 0.1
spell ghost_host R+90
spell guide L-90
spell genjutsu L+90R+90
spell kanashibari L+90R-90 out in
spell onibi L+90 R+90
spell ikazuchi L+90 L+90
spell tsukumo R-90 R+90
spell hitodama R-90 L-90
spell gofu R-90 L+90
spell urami L-90R-90 L+90R+90
spell sumigakure L-90R+90 R-90
spell kagefumi L-90R+90 R+90
spell reigan L-90R+90 L+90
spell nukegara L-90R+90 L-90
spell shijima L-90R+90 L-90R+90
```

**The full one-hand (and fist) table** (`OneHandSeal.h` kTable, `kMaxTips` 2 -> 3):

| Tips | Art | | Tips | Art |
|---|---|---|---|---|
| forward | Ghost Host | | back, forward | Tsukumo |
| out, forward | Genjutsu | | back, out | Hitodama |
| out, out | Guide | | back, in | Gofu |
| in, forward | Onibi | | out, back, forward | Urami |
| in, in | Ikazuchi | | out, in, back | Sumigakure |
| | | | out, in, forward | Kagefumi |
| | | | out, in, in | Reigan |
| | | | out, in, out | Nukegara |

Shijima and Kanashibari are two hands only. **Checks** (both tables): no chain is another's or the
start of another's (`HandSigns.h:561` Collisions, logged at load; the one-hand table has the same
rule), every first sign is either a whole spell or only a start, and `in`, `back`, `out`, `out,
back` and `out, in` cast nothing alone. **Left free for later arts:** Elements `L+90 R-90` and `L+90
L-90` (in, back / in, out), Spirit `R-90 R-90` (back, back), most of Combat, and every opposite
pair as a second sign.

**Two small recogniser changes [new, S each, `HandSigns.h`, selftested]:**

1. **Settle between school and art** (`settle <s>`, 0.1): after a sign that only starts spells,
   the next angle sign counts once both hands have been back near upright (within `tolerance` of
   0) for `settle` s. Why: in a school whose arts use all four one-hand signs, a hand that arrives
   first on its way to the art makes another art's sign for a moment (the Kanashibari lesson of
   2026-12-15, JUTSU.md 2.8). `PassedOver` (`HandSigns.h:599`) only helps when the passing sign
   goes on with no spell; here it would. The rhythm becomes "school, clasp, art", which the hand
   poses already show (the Clasp shape, SignPose.h). The one-hand seal already works this way (a
   hand back under 35° before the next tip). Tips (`out`, `in`) are unchanged.
2. **The same-way pair** (as `OppositePair` for L+R-): when both hands tip the same way, each past
   30°, and a spell starts with that pair (`L-90R-90` Combat, `L+90R+90` Genjutsu), no one-hand
   sign is taken for 0.25 s. Why: today a left hand that reaches -90 first opens the Guide on the
   way to Hachiman, and a right hand first casts Ghost Host on the way to Genjutsu (`hold` is
   0.15 s). This exists today; the new table leans on both-back more, so it is worth closing.

The hand poses (`SignPose.h`) need nothing new: the signs are the same eight shapes.

### 2.2 Shared rules for every new art

- **Cost:** Ki, through the jutsu gate (`Jutsu.h` Book::Decide, `KiGame.h:34` Pay, `:38` Refund).
  No cooldowns by default (the owner, 2026-12-11: "No more cooldowns. We cool down when we die");
  `jutsu.txt cooldown <id> <s>` still sets one. Each art adds a `ki::Ability` (Ki.h:46) and a
  `cost <id>` word.
- **Two hands empower** (`Jutsu.h:164` PowerOf, x1.25 the cost): each art's power line is in its
  card.
- **Refusals** are never silent: the soft three pulses, `ki::Refuse`'s banner, one log line with
  the reason (`<art>: REFUSED: ...`).
- **Looks**, two kinds:
  - *The mod's own, drawn after frame generation in each eye* (the same in both eyes of a pair,
    held over made frames by `render/FgOverlayHold.h`): `render/Flame.h` (Chi-Homura's tongues of
    fire, any colour, placed in the world), `render/Sparks.h` (bursts), `render/Highlight.h` (a
    glow), `render/GadgetMesh.h` (our own procedural meshes, the kunai included, tested against the
    game's depth), `render/Vignette.cpp` with `xr/PeripheralCues.h` (the edge cues), and on
    feat/kanashibari-realm `render/RealmMath.h` (each enemy marked by capsules round his joints, the
    ink pass, sprites of crows, leaves and smoke) [branch]. Banners: `xr/DebugPanelLayer.h:82`
    ShowBanner (the ink-wash style).
  - *The game's own, spawned:* any of the 31 quick-fire ammo kinds made and launched from a point
    (`SmokeAtPointGame.h:79` Throw, `:84` TemplateLoaded; EFFECTS.md lists them: FireArrow 1,
    FlashBomb 10, FireBomb 11, SmokeBomb 19, WeakenBurst 27, ThrowingDaggerSpirit 28,
    ThrowingDaggerFire 30 ...), steered in flight (`CameraProbe.cpp:18707` SetAmmoVelocity, the
    kunai's arc `KunaiArc.h:155` PickTarget, `:251` Steer); the environment's blended parameters
    (sky, fog, desaturation: `GenjutsuSky.h`, `MushinStorm.h:400` the strike flash); the weather
    maker's Thunder (`MushinStorm.h`); a particle system only when it is in a resident table
    (rarely found, EFFECTS.md). The game's ammo brings its own hit, reaction and sound.
- **Sounds:** synthesized at start from sines, noise, filters and envelopes, played through XAudio2
  in the game's process (`game/JutsuSynth.h`, `game/JutsuSound.cpp`, feat/kanashibari-realm
  ec12bbc60) [branch]: each art adds one `Sound` to its enum. The game's own events by ID
  (`GameSound.h`) where the game makes the thing (the ammo's own sounds come with it). Every cast
  also has its haptics.
- **Player text** (the `says` line, the page): "you" and "the onryō", never he or the hero's name,
  never the base game's name.

### 2.3 The arts

Each card: the player's line; the signs; the effect (base, two hands, II, III: the upgrades of
section 4); look; sound; cost; counters; hooks (exists / missing); effort and risk.

---

#### Gofu 護符, the ward (SHIELD) · Spirit, tier 0

*"Three talismans circle you. Each one takes a blow meant for you."* Ofuda (gofu) are the paper
talismans of shrines and temples, believed to hold a protective power [public: Ofuda].

| | |
|---|---|
| Signs | two hands `R-90` then `L+90` (right back, then left forward: raise the ward); one hand back, in |
| Effect | 3 talismans for 20 s. Each hit on you that would do health damage does none and burns one talisman. A hit over 40% of your most health burns two. Recast while up: refreshed to full, the cost again |
| Two hands | 5 talismans (power 5/3) |
| II "Kaeshi" | an absorbed blow staggers its striker (the game's Stun) |
| III "Kekkai" | while it stands, arrows that would reach you within 2 m are turned away |
| Look | mod-drawn: three paper strips (cream quads with a brush-drawn 護, the glyph made from the system's fonts through `debug/WideGlyphs.cpp`, no files) circling the chest at 45 cm, slowly; a burned one flares (Sparks, white-gold) and curls to ash. A white flash at the edge of the view on each absorbed hit (PeripheralCues, a new kind "warded") instead of the blood cue |
| Sound | cast: a paper flutter (short noise bursts, band-passed high) and the cast's bell; each absorbed hit: a short struck bell (the chime partials an octave down) with a paper tear |
| Cost | Ki 1 |
| Counters | 20 s cap; grabs and unblockable heavies still burn two; does not stop the hit's reaction if the game plays one at 0 damage (to see) |
| Hooks | **exist:** the damage step's join `+0x854533`, Jin only, health damage in xmm7 (`JinBuffsGame.cpp:86` OnDamage), and its guard chain `SetLethalGuard` (`JinBuffsGame.h:40`; called on every hit, 4 slots, 2 used by Genjutsu and the training yard); the Stun `EnemyReactionGame.h:38` OnKicked(code 3); the last attacker (RealHit's NoteAttackerOfJin, as Genjutsu uses); arrows in flight (`ArrowDeflect.h:27`). **Missing:** a guard order (the ward before Genjutsu's death swap: a priority per slot), the talismans' quad painter (a small textured-quad pass like the highlight's) |
| Effort / risk | **S-M** (guard: S; talisman look: M) / **low** (the hook is proven by Genjutsu and Kanashibari) |

#### Hitodama 人魂, the soul flame (HEAL) · Spirit, tier 0

*"The souls around you come to the onryō, and its wounds close."* Hitodama are the floating flames
said to be souls leaving the body [public: Hitodama].

| | |
|---|---|
| Signs | `R-90` then `L-90` (right back, then left back: draw them in); one hand back, out |
| Effect | 25% of your most health over 1.5 s (refused at full health, nothing spent) |
| Two hands | 37% (power 1.5) |
| II "Shiryō" | the souls of the slain: +8% for every enemy killed within 15 m in the last 30 s, at most +32% (Chi-Homura's life steal lives on here) |
| III "Nagori" | after the heal, 1% a second for 15 s |
| Look | mod-drawn: 5 to 9 small blue-white flames (Flame tongues as balls, the shader's colour from the root constants) drifting in from 2 to 4 m and into the chest over the 1.5 s; with II, one more from each fallen body |
| Sound | a breath in (noise, band-pass sweeping up) under a rising sine glide (220 to 660 Hz, 1.2 s, slow vibrato) |
| Cost | Ki 1 |
| Counters | the game's own heal (Resolve) is untouched and separate; refused at full health; the onryō can still be hit while it fills |
| Hooks | **exist:** Jin's health `+0x1974` and most `+0x1970` and the write (`GenjutsuGame.cpp:32-33`, `:156` Heal); the deaths near the onryō (`debugtools::AllFoesNear`, `DebugTools.h:82`, `PersonNow` `:87`; the spawn system's death notes); `HealthRegenScale` 0x56 for III through `jinbuffs::SetExtra` (`JinBuffsGame.h:30`; a guess that the game reads it there). **Missing:** a "recently slain near here" list (small: a ring of the last 16 deaths with place and time) |
| Effort / risk | **S** / **low** |

#### Urami 怨, the grudge (DAMAGE: blade empowerment) · Combat, tier 0 · replaces Chi-Homura

*"The blade carries the onryō's grudge. Every cut marks; three marks, and the grudge bursts."*
Onryō (怨霊) are spirits of resentment; 怨 (on, urami) is the grudge itself.

| | |
|---|---|
| Signs | `L-90R-90` then `L+90R+90` (both back, then both forward: the old Hachiman chain); one hand out, back, forward. Its sign alone lights it (the owner, 2026-12-17: "Remove chi homura from RT with kantana"); `gesture trigger` in `chi_homura.txt` brings the right trigger's hold back |
| Effect | A toggle (as Chi-Homura): while lit, every enemy needs **one strike fewer** to fall (`damage.txt`'s N: normal 5 -> 4; elites and bosses never under 4), and each landed cut puts a mark on him; at 3 marks the grudge bursts: one more strike's damage and the game's Stun. The sign again puts it out |
| Two hands | the burst at 2 marks (power 1.5) |
| II "Tatari" | a burst passes one mark to the nearest enemy within 3 m |
| III "Onryō-giri" | an Iai Flash or a Mushin cut on a marked enemy (3 marks) kills him outright (an elite or a boss loses a third of his most health instead) |
| Look | mod-drawn: Chi-Homura's flame along the blade in ink black with a red core (FlameMath's colours; the black-and-red fire already exists, CHI-HOMURA.md), no aura; each mark is a small red brush ring on the enemy's chest (Highlight glow); a burst is a red Sparks ring |
| Sound | lighting: a low growl (two detuned saws through a low-pass, 80 Hz) fading to a near-silent bed; each mark a dry knock; a burst a reversed swell into a thump |
| Cost | Ki 1 to light, then 0.1 Ki a burst; it goes out when Ki is empty |
| Counters | guards still block (Mushin's guard cut is Mushin's); no heal (that is Hitodama now) |
| Hooks | **exist:** Chi-Homura's toggle, sign and pose (`ChiHomuraGame.h:62` CastFromSign, `:72` Active), the flame painter (`render/Flame.h`, `FlameMath.h`), the hits seen (`ChiHomuraGame.cpp:1547` OnDamage), hits to kill (`HitsToKill.h`: the floor per class), the Stun (`EnemyReactionGame.h:38`). **Missing:** a per-enemy mark count (a small table keyed by person), and an extra hits-to-kill step ("N less 1 while Urami burns") |
| Effort / risk | **M** (mostly Chi-Homura's code with the drain swapped) / **low** |

#### Onibi 鬼火, demon fire (FIREBALL) · Elements, tier 0

*"A ball of ghost fire burns in your hand. Throw it."* Onibi are the ghost lights of Japanese
legend, said to rise from the dead or from resentful people turned to fire [public: Onibi].

| | |
|---|---|
| Signs | `L+90` then `R+90` (left forward, then right forward: the throwing hand); one hand in, forward |
| Effect | The fire burns in the hand that made the last sign (the right with two hands) for 10 s. Throw it as a kunai (the hand's speed decides, `KunaiArc` Decide): it leaves along the throw and bends into the nearest enemy in a 60° cone within 25 m (assist 1, as the kunai). On the hit, the game's own fire: the target burns (the fire kunai's hit), and nearby grass may catch (the game's) |
| Two hands | a bigger ball, its burst the FireBomb's (a small area) |
| II "Hōka" | every throw bursts (the game's FireBomb at the hit: an area burn) |
| III "Mitsu-bi" | three wisps in a fan (multi-hold's fan), each to its own enemy |
| Look | in the hand and in flight, mod-drawn: a ball of 8 flame tongues (Flame, a new "ball" layout next to the blade and aura), blue-white at the core and green-orange at the tips, on the carrier's place each frame. The hit: the game's fire |
| Sound | in the hand: a soft crackle loop (noise through a resonant band 2-4 kHz, random gates); the throw: a whoosh (noise, band-pass sweeping down); the hit: the game's own |
| Cost | Ki 1 (spent on the cast; a ball not thrown in 10 s goes out, nothing back) |
| Counters | shields block it as they block kunai (the game's); a miss still burns where it lands; rain (to see whether the game's fire ammo cares) |
| Hooks | **exist:** the throw from the hand (`SmokeAtPointGame.h:79` Throw: any ammo kind made at the hand, the onryō its owner, launched along the hand), the arc and steering (`KunaiArc.h:155`, `:251`; `CameraProbe.cpp:19381` the hit check), the template check (`SmokeAtPointGame.h:84`), the throw decision (`ThrowRelease.h`). **Carrier order:** ThrowingDaggerFire (30), else FireArrow (1, loaded with the bow), else FireBomb (11), by `TemplateLoaded`. **Missing:** the Flame ball layout; a "held spell" state in the hand (the grip after the stance holds the fire, as multi-hold holds kunai) |
| Effort / risk | **M** / **medium** (which fire ammo is loaded in the open world; the throw path is used by the kunai and the Oni) |

#### Ikazuchi 雷, thunder (LIGHTNING) · Elements, tier 0 · replaces Hachiman's Fury

*"Point. The sky answers."* The eight thunder gods (Ikazuchi) were born from the dead body of the
creator goddess in the land of the dead [public: Yakusanoikazuchi]: lightning born of death, an
onryō's weapon.

| | |
|---|---|
| Signs | `L+90` then `L+90` again (left forward twice: call the thunder); one hand in, in |
| Effect | After the cast, the casting hand aims for up to 2 s (a thin glowing line from the hand to the chosen enemy; the trigger, or 2 s, lets it fall): the nearest enemy in a 20° cone within 30 m of the hand's line, else the one you look at. A bolt strikes him: two strikes' worth of damage (hits to kill) and the game's Stun; enemies within 2 m of him are stunned too. Under a roof (a ray up from him hits within 25 m) the bolt leaves the hand instead |
| Two hands | the damage x2 (power 2) |
| II "Inazuma" | the bolt jumps to 2 more enemies within 6 m (nearest first: `Hachiman.h:68` Plan's order) |
| III "Raikō" | the onryō follows the bolt: Hachiman's old dash-cut chain through the struck (`RealHit.h:156`, `:163` AskChainDash), 3 Ki |
| Look | mod-drawn: a jagged bolt (a new `render/Bolt`: 12 to 20 glowing segments from 30 m up to the chest, a fresh jitter each 40 ms from one seed shared by both eyes, 150 ms bright and a 300 ms afterglow), forks to the stunned; the sky flash (`MushinStorm.h:400`, 420 ms, the comfort limits Mushin's storm already keeps); a ring of Sparks at his feet |
| Sound | a crack (a 20 ms white-noise burst, very fast attack) and a rumble (brown noise through a 120 Hz low-pass, 2 s decay); a hard pulse in the aiming hand |
| Cost | Ki 2 (III: 3) |
| Counters | duelists and bosses are struck but not stunned (`EliteBoss.h` flags); 2 s to aim is 2 s not blocking |
| Hooks | **exist:** the targets (`DebugTools.h:82` AllFoesNear), the cone pick (`KunaiArc.h:155`), the gaze (`RealHit.h:98` Gaze), the flash, the Stun, the chain plan and dash (Hachiman). **Missing:** a public spell hit: `RealHit.cpp:506` MakeHit is the game's own hit request but internal; a `realhit::SpellHit(target, strikes, why)` that sends it with the hits-to-kill floor; the bolt painter; an "up" ray (`GroundRay.h:142` Look upward) |
| Effort / risk | **M** (bolt painter M, spell hit S) / **low-medium** (the hit path is the real hits'; no game lightning at a point exists, so the look is ours) |

#### Tsukumo 付喪, tools with a soul (GHOST KUNAI, auto attack) · Spirit, tier 0 · replaces the Spirit Dog

*"The kunai have served long enough to wake. They circle the onryō and strike on their own."*
Tsukumogami are tools that gain a spirit after a long life of use [public: Tsukumogami].

| | |
|---|---|
| Signs | `R-90` then `R+90` (right back, then right forward: like a throw); one hand back, forward |
| Effect | 3 spectral kunai circle you at chest height (60 cm out) for 30 s or 9 strikes. Every 1.2 s, if an enemy in the fight is within 7 m, one flies at the nearest (a different one each when there are several), hits with the kunai's own hit and stagger, and reforms in the ring. They never strike an enemy who has not seen you (so they never spoil a sneak) |
| Two hands | 5 kunai, 45 s (power 5/3) |
| II | 5 kunai always (7 with two hands, the most drawn), and they strike every 0.8 s |
| III "Kakure-tsukumo" | they also strike enemies who have not seen you, silently, at the head (a sneak kill's helper), and a kunai through an unaware neck counts as an assassination for Ki and Tama |
| Look | mod-drawn: the mod's own kunai mesh (`render/GadgetMeshData.h`, procedural) in a pale ghost blue, additive, a short trail; the flying one is the game's kunai object with the mesh drawn on it. With multi-hold [branch feat/multi-hold], kunai held between the fingers at the cast join the ring and are given back at the end |
| Sound | each launch a metallic ping (an FM bell, ratio 1:1.4, 0.3 s); the ring a faint hum (two sines beating 1 Hz apart) while it lasts |
| Cost | Ki 2 (the Spirit Dog's) |
| Counters | the game's shieldmen block kunai; staggers, not kills (the kunai's own damage); 9 strikes then gone |
| Hooks | **exist:** the throw from a point (`SmokeAtPointGame.h:79` Throw with ammo ThrowingDaggerSpirit 28, else ThrowingDagger 18), the steering (`CameraProbe.cpp:18707`, `KunaiArc.h:251`), the targets (`DebugTools.h:82`, `aware` = in the fight), the mesh painter. **Missing:** a "spectral" flag so the kunai field (`KunaiArc.h` Field, AddOnBody/AddGround) does not leave a spectral kunai to pick up and the onryō's kunai count is not spent; the ring placement (pure, S) |
| Effort / risk | **M** / **medium** (ThrowingDaggerSpirit may not be loaded in the open world: then the plain kunai with our look) |

#### Sumigakure 墨隠れ, hiding in ink (INK CLOAK) · Stealth, tier 0 · replaces Kemuri

*"The onryō dissolves into ink. Those who have not seen you will not; those who have, lose you in
the smoke."*

| | |
|---|---|
| Signs | `L-90R+90` then `R-90` (the stealth sign, then right back: the veil); one hand out, in, back |
| Effect | 8 s. Every enemy's meter for you fills at x0.05 (the floor the sneak rebuild allows) except within 2 m; the game's smoke bomb at your feet (Kemuri's, silent) breaks the sight of those already aware, as in the story. It ends early when you strike, cast, or sprint. The first strike from the ink on an unaware enemy is an assassination (the tanto's, as today) |
| Two hands | 12 s and three smoke bombs (Kemuri's wall of smoke) |
| II "Sumi-nagare" | 14 s; a sprint no longer ends it |
| III "Sumi-uchi" | the first strike from the ink is an assassination even on an aware enemy (the game's stealth kill asked as Genjutsu's stab does, else the mod's killing hit) |
| Look | mod-drawn: the view's edges bleed into black ink (the realm's ink pass at 0.35 strength, edges only, never the middle: comfort), your hands and blade drawn as ink (dimmed, as the realm dims them); the game's smoke |
| Sound | an ink drop (a sine falling 900 to 300 Hz in 80 ms) and a slow exhale of filtered noise |
| Cost | one of the onryō's smoke bombs, else Ki 1 (Kemuri's rule, `Jutsu.h` `smokeFirst`) |
| Counters | dogs and enemies within 2 m still notice; an aware enemy who saw where you went keeps searching (the game's) |
| Hooks | **exist:** the awareness fill hook (`SneakNotice.cpp:137` OnRate, xmm6 the rate, the record's target and onlooker; the challenge's `ForceNoticeUntil` at `:243` is the same lever the other way), the posture publish (`:288`), Kemuri's smoke (`JutsuGame.cpp:105`), the tanto's assassination (`Sneak.h:386` AssassinArmedBy), Genjutsu's stab path. **Missing:** `SuppressNoticeUntil(untilMs, scale, nearCm)` beside ForceNoticeUntil (S); the ink-edge pass (the realm's, merged first) |
| Effort / risk | **S** (from Kemuri) + **M** for the ink look / **low** |

#### Kagefumi 影踏み, the shadow step · Stealth, tier 1 (earned)

*"Point to a shadow. The onryō is there."* Kagefumi is the children's game of stepping on shadows.

| | |
|---|---|
| Signs | `L-90R+90` then `R+90` (step forward); one hand out, in, forward |
| Effect | After the cast the hand aims for up to 3 s: an ink ring on the ground where the hand's line meets it (within 8 m, on ground the game's ray finds, never water, never more than 2 m up or down). The trigger steps: a 120 ms ink blink and the onryō stands there, facing the way the hand pointed. Silent; no smoke |
| Two hands | 12 m |
| II | 14 m; ending within 1.5 m behind an unaware enemy arms the assassination at once |
| III | two steps in one cast (the second within 3 s) |
| Look | mod-drawn: the ring (a flat ink circle, the realm's sprite style), the blink (the ink edge pass for 120 ms, both eyes; `GameFade.h` is the fallback) |
| Sound | a soft whoosh in, a muted footfall out |
| Cost | Ki 1 |
| Counters | not through walls (the ray must reach), not into water; Kage-Kubi stays the kill-blink (this one only moves) |
| Hooks | **exist:** the warp `PlaceJinGame.h:36` PlaceNow (Genjutsu's swap: SetWorldMatrix, the hero's reset, the ground ray), `GroundRay.h:142` Look. **Missing:** the aim ring painter (S), a check that the spot is not inside geometry (a second ray down from 1.8 m) |
| Effort / risk | **S-M** / **medium** (placing the hero on odd ground; Genjutsu's live check is still open) |

#### Reigan 霊眼, the spirit eye (GHOST SIGHT) · Stealth, tier 1 (earned)

*"For a breath, the onryō sees every living enemy near, through wood and stone."*

Stand-in (2026-12-18, `feat/ki-levels-2`): with `ki_levels.txt` on, Reigan's signs cast **Ki sense**
(docs/KI-LEVELS.md 5: an up, down or even mark over each enemy, 15 s within 40 m; 22 s and 60 m with two
hands), registered `interim` so this art replaces it. Without the word Reigan is "coming later" as before.

| | |
|---|---|
| Signs | `L-90R+90` then `L+90` (raise the eye); one hand out, in, in |
| Effect | 15 s: every hostile within 40 m glows through walls: pale white (has not noticed you), amber (his meter for you is filling), red (in the fight). Archers get a thin line along their facing |
| Two hands | 22 s and 60 m |
| II | each enemy's facing drawn on the ground as a soft cone of his sight (15 m) |
| III | a toggle while crouched (0.05 Ki a second), off when you stand |
| Look | mod-drawn: the realm's per-enemy capsule marks [branch `render/RealmMath.h` BodyCaps] drawn as an outline glow with no depth test (through walls), no ink; the edge cue for an amber enemy behind you |
| Sound | a glassy swell (the crystal chime's partials, slow attack, 1.5 s) |
| Cost | Ki 1 |
| Counters | does not show traps or animals; 15 s |
| Hooks | **exist:** the enemies and whether they are in the fight (`DebugTools.h:82` AllFoesNear: `aware`, `archetype`), the meters filling (`game/ThreatCues.h` seen slots from `SneakNotice.cpp`), the joints by name (the realm). **Missing:** the outline mode of the realm's painter (M, after feat/kanashibari-realm merges) |
| Effort / risk | **M** / **low** |

#### Nukegara 抜け殻, the cast-off shell (DECOY), and Kodama 木霊 (WHISPER LURE) · Stealth, tier 1 (earned)

*"The onryō steps out of its own shape. They will strike the empty shell."* Utsusemi, the cicada's
empty shell, is the classic image of a body with no one inside; nukegara is the plain word for it.
Kodama are tree spirits, and the echo in the mountains was thought to be their answer [public: Kodama].

| | |
|---|---|
| Signs | `L-90R+90` then `L-90` (leave it behind); one hand out, in, out |
| Effect | A husk of the onryō stays where you stood for 8 s; enemies who were aware turn to it and attack it; you get Sumigakure's notice floor for 2 s to slip away |
| Two hands | 12 s |
| II "Kodama" | cast it where you point, up to 15 m: an echo of your voice there draws enemies to look (a lure) |
| III | two husks |
| Look | mod-drawn: an ink silhouette of the onryō (the proxy body's shape, `ProxyBody.h`, inked) on the husk; it bursts into ink when struck |
| Sound | a hollow wooden knock; Kodama: the knock with three echoes (a 180 ms delay, each softer) at the lure's place (panned) |
| Cost | Ki 1 |
| Counters | the husk does not fight back; enemies who never saw you ignore it |
| Hooks | **exist:** an ally made on the onryō's side for enemies to fight (the Spirit Dog's spawn, `JutsuGame.cpp:136` MakeDog, `spawnsys::Spawn` Faction::Ally; or Ghost Host's clone, `GhostClones.cpp`). **Missing [static research]:** the game's attract-noise (the AI flag `IgnoreAttractNoise` 0x1000000 and `Distracted` 0x2000000 show it exists, RE-NOTES.md "An NPC's behaviour flags"; the wind chime is a craft item, `AmmoBell` 12, not a quick-fire ammo, so not reachable by the ammo spawn). A `gadget_probe.txt` run while throwing a wind chime finds what it launches |
| Effort / risk | **M** (decoy) / **high** (an ally clone with the onryō's look is untested; the lure needs research) |

#### Shijima 静寂, silence · Stealth, tier 1 (earned)

*"For a while, the onryō makes no sound the living can hear."*

| | |
|---|---|
| Signs | two hands only: `L-90R+90`, then the same again (cross the hands twice: hush) |
| Effect | enemies cannot hear you: the awareness fill's other sense (likely hearing) is cut to 0 for you; steps, a run and a kill make no sound they react to. Always cast with two hands, so always empowered: 30 s for Ki 1.25 |
| Two hands | (always) |
| II | a kill in the silence does not alert the dead man's group (if the call-out is found) |
| III | 45 s |
| Look | mod-drawn: the edges of the view a shade colder (a faint blue in the vignette pass), nothing else |
| Sound | a long "shh" (pink noise with a closing low-pass, 1.2 s), then the game's own sounds as they are (the game's volume is not reachable) |
| Cost | Ki 1 |
| Counters | sight is untouched: stand in their view and they see you |
| Hooks | **exist [static]:** the fill is `rate = max(0, sight +0x94EAE0, other +0x94F0D0)` at `+0x95413D` and `+0x9593FF` (RE-NOTES.md "Enemy awareness"); the mod's hook sits after the max (`SneakNotice.cpp:137`). **Missing:** a hook on the other sense's return (both paths) to cut it for the onryō; a live probe that it is hearing (log both rates while a stick-sprint passes behind a guard); the kill call-out for II |
| Effort / risk | **M** / **medium-high** (one function's meaning is inferred) |

### 2.4 Effort and risk at a glance

| Art | Effort | Risk | Beta? |
|---|---|---|---|
| Gofu | S-M | low | yes |
| Hitodama | S | low | yes |
| Urami | M | low | yes |
| Onibi | M | medium | yes |
| Ikazuchi | M | low-medium | yes |
| Tsukumo | M | medium | yes |
| Sumigakure | S (+M look) | low | yes (ink look if the realm is merged) |
| Kagefumi | S-M | medium | stretch |
| Reigan | M | low | stretch (after the realm) |
| Nukegara / Kodama | M / L | high | after |
| Shijima | M | medium-high | after |

---

## 3. Stealth skills (passive)

Each moves a number the sneak rebuild already has (`src/game/Sneak.h`, `sneak.txt`; SNEAK.md
"Sneaking in VR"). The tree hands the sneak its numbers through `SetSneak` (`SneakNotice.cpp:269`)
after `sneak.txt`'s: the player's file still wins for a word it names (the mod owns its settings).
Today's defaults: crouched creep or walk `notice` 0.30, standing creep `notice_creep` 0.40, standing
walk `notice_stand` 0.50, run `notice_run` 0.80, sprint 1.0; `notice_duck` 0.70 at `duck_share`
40%; `notice_cover` 0.50; `tell_at` 0.25 (a tell at most every 4 s); `behind_reach` 10 cm (0 to 30);
a creep is under 150 cm/s (`kCreepSpeed`, `Sneak.h:278`), a run 330, a sprint 500.

| Skill | Tier / Tama | Rank 1 | Rank 2 | Lever |
|---|---|---|---|---|
| **Nukiashi** 抜き足 (quieter steps) | T1 1 / T2 2 | `notice_creep` 0.40 -> 0.32, `notice` 0.30 -> 0.25 | `notice_creep` 0.25, `notice` 0.20, `notice_stand` 0.45 | sneak numbers |
| **Kagebashiri** 影走り (quiet at pace: the faster crouch-walk) | T1 1 | a creep counts up to 200 cm/s (not 150); a crouched run counts as `notice_stand` x0.8 | - | `kCreepSpeed` made a setting (S). The game's own crouched speed: no lever found (the crouch's movement set F50C99EF28 has no known speed scale): research |
| **Kakure** 隠れ (deeper cover) | T1 1 / T2 2 | `notice_cover` 0.50 -> 0.40, `notice_duck` 0.70 -> 0.60 | `notice_cover` 0.30, `notice_duck` 0.50, `duck_share` 40% -> 30% | sneak numbers |
| **Kagenote** 影の手 (longer reach for assassinations from cover) | T1 1 / T2 2 | `behind_reach` 10 -> 20 cm | 30 cm, and 5 cm more from the front | `Sneak.h:395` BehindExtra; the word's cap is 30 |
| **Kasumi** 霞 (the detection slowdown) | T2 2 | each enemy's meter fills at x0.5 for his first 1.0 s of noticing (a grace to duck) | - | `SneakNotice.cpp:137` OnRate: a small per-onlooker first-seen time (M) |
| **Mimi** 耳 (an earlier tell) | T1 1 | `tell_at` 0.25 -> 0.15, the tell every 2 s (not 4); the peripheral "seen" cue starts at the same point | - | `Sneak.h:379` TellNow, `xr/PeripheralCues.h` |

Not done: a slower decay of awareness after you break their sight (`AWARENESS_DECAY_RATE` is a
script function, not a tuning field; the decay was not found, RE-NOTES.md 2421).

**Other schools' passives** (for the tree's shape; section 4.3): Combat: **Hara** 腹 (most Ki
5 -> 6 -> 7, `ki.txt most`), **Zanshin** 残心 (Ki from parries and perfect dodges x1.25 -> x1.5,
`Ki.h:196`). Spirit: **Inori** 祈り (out of combat Ki climbs to 2 keys, not 1: `regen_to`),
**Musubi** 結び (a two-hand cast costs x1.1, not x1.25: `Jutsu.h` kEmpoweredCost), **Kuji** 九字 (a
seventh loadout slot). Elements: **Raiu** 雷雨 (while Mushin's storm rages, Ikazuchi costs 1 Ki less
and always jumps).

---

## 4. The skill tree

### 4.1 What others do (public sources, facts and ideas only)

- **The Wizards** (VR): six spells, one gesture each, and an upgraded spell keeps its gesture
  [public; JUTSU.md 2.1]. *Ours: an upgrade never changes a sign.*
- **Blade & Sorcery 1.0** (VR): a skill tree of five branches (Fire, Gravity, Lightning, Body,
  Mind), unlocked with crystal shards and cores found in its Crystal Hunt mode; some skills sit
  where two branches meet and need both [public: Road to VR; GamePressure; community posts].
  *Ours: points from deeds; joined arts later (section 4.3).*
- **Sekiro**: skill points from experience, trees opened by texts found in the world, no respec
  [public: Fextralife; GamePressure]. *Ours: free respec (players are testing a beta).*
- **The base game's techniques**: trees by archetype, points from Legend (exploration, story,
  quests) [public: Fextralife "Skills and Techniques"; Push Square]. The mod stamped this out on
  2026-12-09 (Progression.h: "Stamp out experience, leveling up and the skill menu"); the tree is
  its VR replacement.

### 4.2 The game's own technique points: readable, not used [static]

From RE-NOTES.md "Experience and technique points" and `ProgressionXp.h`: every experience write
goes through `+0x519030(save, track, delta, flag, context)`; the technique points are
`+0x5227F0(save, track)` (points from XP by the table `+0x6CA650`, minus the spent at
`[profile + 0x58 + 4 * track]`); tracks 0 and 1 are the hero's; event 0xFB is "technique point
earned". The mod already hooks it (`ProgressionXpGame.cpp:24`, `+0x519039`) and **blocks** every
positive grant on tracks 0 and 1 by default (`progression.txt` off/`noxp`), so the game's points do
not grow.

- **Read them:** yes (`+0x5227F0`, read only). Used once per save at the first run of the tree:
  the game's unspent points, if any, become Tama (a gift for old saves).
- **Award them:** possible (the writer with a positive delta, let through by our own hook), but
  useless: they are spent on the game's techniques screen (screen 56 HeroUpgrades), which the mod
  closes on sight.
- **Redirect them (recommended, after one probe):** the hook already sees every grant it blocks,
  with its source by return address (`ProgressionXp.h` kSources: a reward item, a script's adjust,
  the XP table, a script's set). Counting what it blocks and turning it into Tama
  (`xp_per_tama`) makes every deed the game rewards (tales, liberations, whatever it pays for)
  feed the tree with no new hook. `progression.txt xpprobe` (log only) on one session gives the
  amounts to set the rate from; until then the redirect is 0.

### 4.3 Schools, tiers and nodes

**Tiers.** Tier 0: learned from the start, free. Tier 1: 1 Tama, open. Tier 2: 2 Tama, open once
3 Tama are spent in all (any school). Tier 3: 3 Tama, needs 6 spent in that school (tier 1 and 2
count). A node with ranks (II, III, or a passive's rank 2) is bought rank by rank, in order. Tier 0
does not count as spent. Every school can reach its tier 3 (Elements by its three tier-2 nodes,
Spirit by Inori and three tier-2 ranks, Combat by both passives to rank 2); the selftest checks it.

| School | Tier 0 (start) | Tier 1 | Tier 2 | Tier 3 |
|---|---|---|---|---|
| **Combat** 武 | Urami; (Mushin, Iai, Raiken and Kage-Kubi shown, learned) | Hara 1, Zanshin 1 | Urami II, Hara 2, Zanshin 2 | Urami III "Onryō-giri" |
| **Elements** 天 | Onibi, Ikazuchi | - | Onibi II, Ikazuchi II, Raiu | Onibi III, Ikazuchi III "Raikō" |
| **Spirit** 霊 | Gofu, Hitodama, Tsukumo, Ghost Host, Genjutsu | Inori | Gofu II, Hitodama II, Tsukumo II, Musubi | Gofu III, Hitodama III, Tsukumo III, **Kuji** (7th slot) |
| **Stealth** 影 | Sumigakure | Kagefumi, Reigan, Nukegara, Shijima, Nukiashi 1, Kagebashiri, Kakure 1, Kagenote 1, Mimi | Sumigakure II, Kagefumi II, Reigan II, Nukegara II "Kodama", Shijima II, Nukiashi 2, Kakure 2, Kagenote 2, Kasumi | Sumigakure III, Kagefumi III, Reigan III, Nukegara III, Shijima III |

Later, **joined arts** across two schools (each needs tier 2 in both), e.g. **Kitsunebi** 狐火
(Onibi + Tsukumo: the ghost kunai burn) and **Raijin-fuda** (Ikazuchi + Gofu: an absorbed blow
calls a bolt on its striker).

**The whole tree costs** about 86 Tama (12 tier-1 nodes, 19 tier-2 ranks, 12 tier-3 ranks; 22
upgrades of arts, 12 skills).
Kanashibari stays outside it: it is found, not learned (JutsuLoadout.h's `found`).

### 4.4 How Tama is earned

| Deed | Tama | Where the mod already sees it |
|---|---|---|
| A kill | 0.02 | every `ki::Earn(Source::Kill, ...)` (`KiGame.h:49`) |
| A clean kill, a decapitation, a hand-to-hand kill | 0.04 | `Earn(CleanKill / Decapitation / HandToHand)` |
| An assassination (the tanto's, Kage-Kubi's) | 0.10 | `RealHit.h:61` TakeTantoAssassinationEnd; Kage-Kubi's kill line |
| A standoff won | 0.25 | `Earn(StandoffWin)` |
| An elite, a duelist or an Oni elite down | 0.50 | the flags at his death (`EliteBoss.h` OniElite 0x400000, Duelist 0x1000000) |
| A camp freed / a fortress freed / a village held | 1 / 2 / 1 | the territory book's Clearing -> Freed (`Territory.h`, `TerritoryGame.cpp`) |
| A raid held | 0.50 | the book's Raided -> Freed (`Raids.h`) |
| A reward found (a shrine's charm, a haiku's headband, any reward card) | 0.50 | the reward card the mod closes (`Progression.h` screen 83 RewardCelebration, 85 ToolUnlockFullscreen); what it was is not readable yet |
| The game's experience (redirected) | XP / `xp_per_tama` | the blocked grants (section 4.2), after the probe |
| An old save's unspent technique points | 1 each, once | `+0x5227F0` read |

At these rates a player who frees a few camps an hour earns roughly 6 to 8 Tama an hour: tier 1
in the first session, the whole tree in 11 to 14 hours. One line per gain (`skills: +0.25 Tama (a
standoff won): 3.42`), a 10 s summary while gaining, and a banner on each whole point ("Tama: 4").

### 4.5 Respec and slots

- **Respec:** the page's **Reset**, then **Confirm**: every spent Tama back, tier 0 kept, the
  loadout keeps only what is still learned. Free, out of combat only (no aware enemy for 10 s:
  Ki's `calm`). `skill_tree.txt respec anywhere` lifts the combat rule.
- **Slots:** 6 (today's `jutsu_loadout.txt slots`), 7 with Kuji. Only learned arts can be equipped;
  only equipped arts cast (JutsuLoadout.h's gate, unchanged). The Guide is never a slot.

### 4.6 The VR page: "Skills"

The first page already holds the most pages (7, `InGameMenu.h:324` kMaxPages: Inventory, War,
Equipment, Samurai, Settings, Jutsu, Training). **Skills takes Jutsu's place** (`kPageJutsu`,
`InGameMenu.h:239`), and the loadout becomes one of its views. Every button is one word
(`InGameMenu.h:228` OneWord). The side column holds up to 8 rows (`kSideRows`), the text 10 lines.

```
Skills                                          | Combat   |
Tama 3  (the next: 40%)                         | Elements |
Learned: 9 of 13 arts, 2 of 22 upgrades,        | Spirit   |
         3 of 12 skills                         | Stealth  |
Equipped: 6 of 6 slots                          | Loadout  |
Earn Tama: kills, assassinations, standoffs,    | Reset    |
freed camps and fortresses, Oni, rewards.       |          |
```

A school (here Spirit; ticked = learned, the number its rank):

```
Spirit 霊: the onryō's ward and souls            | Gofu     |
Gofu 護符        learned   II: 2 Tama             | Hitodama |
Hitodama 人魂    learned   II: 2 Tama             | Tsukumo  |
Tsukumo 付喪     learned   II: 2 Tama             | Host     |
Ghost Host       learned                         | Genjutsu |
Genjutsu 幻術    learned                         | Inori    |
Inori 祈り       1 Tama                          | Kuji     |
Kuji 九字        tier 3: 6 Tama in Spirit first  | Back     |
```

An art:

```
Gofu 護符, the ward (Spirit, learned, rank I of III)    | Upgrade |
Three talismans circle you; each takes one blow.       | Equip   |
Now: 3 blows, 20 s. Two hands: 5.                      | Back    |
Next, II "Kaeshi" (2 Tama): an absorbed blow staggers  |         |
its striker.                                           |         |
Cost: Ki 1 (x1.25 with two hands)                      |         |
Two hands: right back; then left forward               |         |
One hand: tip back, then in                            |         |
Equipped, slot 2 of 6.                                 |         |
```

Buttons: Combat, Elements, Spirit, Stealth, Loadout, Reset, Confirm, Learn, Upgrade, Equip,
Unequip, Back. Ghost Host's button word is **Host**, Kanashibari's **Shura** (a name's first word
breaks OneWord). Greyed buttons say why in a line (not enough Tama, the tier's need, every slot
full). The secret stays "??? — a secret sign. Find it" until found. Kanji through
`debug/WideGlyphs.cpp` as today. The text is built by a pure `SkillTree.h` page builder, as
`JutsuLoadout.h:418` Build does today.

### 4.7 The save

The mod's own, never the game's save:

- **Live:** `tsushimavr_skills.json` in the game folder, beside `tsushimavr_gear.json`, written on
  every change through a temp file (as Gear.h writes the gear).
- **Per save slot:** `<save folder>\TsushimaVR Skills\<slot>.skills.json`, written when the game
  writes that slot and read when it reads it, by the hook `.jutsu` and `.gear.json` already use
  (`JutsuLoadoutGame.cpp:24` the folder; EQUIPMENT-LOOT.md 6). A slot with no record takes the live
  file, else the first run.
- **The loadout moves in:** `equipped` and `found` here; an old `<slot>.jutsu` (`tsushimavr-jutsu
  1`, `JutsuLoadout.h:211` SaveText) is read once and migrated (section 5.2).
- Read strictly: a broken file is never half used (as `gear::FromJson`); unknown ids are kept in
  the file but not used (a newer build's art survives an older build).

```json
{
  "format": "tsushimavr-skills",
  "version": 1,
  "tama": 3.42,
  "earned": 12.42,
  "learned": { "gofu": 2, "kagefumi": 1, "nukiashi": 2, "kuji": 1 },
  "found": [ "kanashibari" ],
  "equipped": [ "ghost_host", "gofu", "hitodama", "urami", "onibi", "ikazuchi", "sumigakure" ],
  "gifts": [ "first-run", "technique-points" ],
  "migrated": [ "jutsu-1" ],
  "sources": { "kill": 140, "standoff_win": 3, "camp": 4, "reward": 6, "xp": 0 }
}
```

`learned` holds only what was bought (tier 0 is implied). `sources` counts each deed, for tuning.

### 4.8 The switch: `skill_tree.txt`

Ships `on` (ShippedDefaults.h, the launcher's list, the uninstaller, `MOD-SETTINGS.md` regenerated).
Words: `on`; `off` (no tree: every art learned, as `jutsu_loadout.txt off` lets every jutsu cast);
`all` (everything learned, for tests and the owner's runs); `start <tama>` (a first run's gift, 0);
`rate <x>` (every gain times x, 1); `gain <deed> <tama>`; `xp_per_tama <n>` (0: no redirect);
`respec anywhere`. One line at load: `skills: on, 3.42 Tama, 9 arts learned (...), slots 6`.

---

## 5. Replacement and migration

### 5.1 Who replaces whom

| Old (Legends copy) | New | Code carried over |
|---|---|---|
| Chi-Homura (Spirit Pull / vampire sword) | **Urami** (the blade; its toggle, sign, pose and flame); its life steal becomes **Hitodama II** | `ChiHomura.h`, `ChiHomuraGame.cpp`, `render/Flame.h` |
| Kemuri (Toxic Vanish) | **Sumigakure** (the smoke kept, the ink and the notice floor added) | `JutsuGame.cpp` Kemuri path, `SmokeAtPoint` |
| Hachiman's Fury (the Samurai ultimate) | **Ikazuchi** (a bolt; its III follows the bolt with the old dash-chain) | `Hachiman.h` Plan, `RealHit` HachimanStep, AskChainDash |
| Spirit Dog (Spirit Animal) | **Tsukumo** (the fighting companion is now the kunai) | none of the dog's spawn; the kunai's throw and arc |

### 5.2 Migration

- **`hand_signs.txt`:** today's shipped table (`kBetaTable`, and its settings-tuned form) joins
  the old tables `HandSigns.h:220` Migrated already knows, so it becomes the new table with the
  player's settings kept. A player's own table is left alone; its old effect ids still work as
  aliases (`chi_homura` -> `urami`, `kemuri` -> `sumigakure`, `hachiman` -> `ikazuchi`,
  `spirit_dog` -> `tsukumo`) and the log says which new arts it has no sign for.
- **The one-hand table** is code (`OneHandSeal.h:104`): replaced. "back" and "in" alone no longer
  cast (they start Spirit and Elements): one line in the release notes.
- **Loadouts** (`<slot>.jutsu`, `current.jutsu`): `equip` lines through the same aliases, in the
  same slot order; `found kanashibari` kept. With the aliases every old loadout keeps six working
  arts.
- **Ki and jutsu files:** `ki.txt` and `jutsu.txt` words with the old ids (`cost chi_homura 1`)
  are read as the new ids; `key hachiman <hex>` becomes Ikazuchi III's (the game's flurry, if ever
  found). `chi_homura.txt` keeps working for Urami's look and pose (its `steal` word is ignored
  and logged).
- **The first run of the tree:** tier 0 learned, so every player has the six basics, Sumigakure,
  Ghost Host and Genjutsu at once; nothing anyone has today is taken away (the loadout's rule since
  2026-12-14). The game's unspent technique points become Tama, once.
- **Urami's chain** is Hachiman's old one, but with the settle rule (2.1) the hands rest at the
  clasp for 0.1 s between both-back and both-forward, where Hachiman's swept straight through.
- The `Spell` enum grows from 8 to 15; `Loadout::found` is a 32-bit mask (`JutsuLoadout.h:113`), so
  it fits; the save is by id, so the enum's order does not matter.

### 5.3 Other places that name the old jutsu

The Jutsu page's text is built from the tables (`JutsuLoadout.h` ClapWords, TipWords), so it
follows. Written by hand, to update in the same change: `docs/CONTROLS.md:60` (Chi-Homura's row,
which becomes Urami's) and `:132` (the one-hand spells' row), the release notes, and the training
yard's hand-sign lesson (`TrainingYard.h:55`, `Skill::Jutsu`: it counts any sign, so it needs no
change; its spoken hint becomes "school, clasp, art").

### 5.4 Later: the war table's classes

The war table's loadouts are named Samurai, Hunter, Ronin and Assassin (the Legends classes) with
small buffs (`WarUpgrades.h`). Suggestion, not part of this: rename them to the schools (Combat,
Elements, Spirit, Stealth), each a small passive that fits its school, unlocked by villages as now.

---

## 6. Build order

### 6.1 The beta (Fri 2026-12-18): MVP

Two waves of up to five agents, each in its own worktree from `test/beta`. The ids, the sign tables
and the Ki abilities (wave A, agent 1) are agreed up front, so the others build against them.

| Wave | Agent | Work | Effort |
|---|---|---|---|
| A | 1 | `Jutsu.h` table (15 rows) and rules; `HandSigns.h` new table, Migrated, aliases, `settle`, the same-way pair; `OneHandSeal.h` 3 tips and the new table; `JutsuLoadout.h` alias migration; `Ki.h` abilities and words; selftests (collisions, migration of every old table, the settle and pair cases replayed from the logs) | M |
| A | 2 | Gofu (the guard slot with an order, talismans as a simple quad pass, the warded edge cue) and Hitodama (heal, soul flames) | M |
| A | 3 | Onibi and Tsukumo (the held spell in a hand, the Flame ball, the ammo carriers by TemplateLoaded, the spectral flag in the kunai field, the ring) | M-L |
| A | 4 | Ikazuchi (`realhit::SpellHit`, the bolt painter, aim, the sky flash, the roof ray) | M |
| A | 5 | Urami (Chi-Homura's code: the drain out, marks and bursts in, hits to kill less one) and Sumigakure (Kemuri plus `SuppressNoticeUntil`; the ink edges if the realm is merged) | M |
| B | 6 | The tree: `SkillTree.h` (pure: nodes, tiers, needs, Tama, respec, the page, the JSON), the Tama sources (Ki's earn sites, the territory book, elites, reward cards), the save and its per-slot hook, `skill_tree.txt` (ShippedDefaults, launcher, uninstaller), the Skills page replacing Jutsu; the stealth passives through `SetSneak` | L |
| B | 7 | Kagefumi, then Reigan once feat/kanashibari-realm is merged | M |

The test sheet's one run: each art cast once with two hands and once with one; a slot swapped on
the page; one Tama gained from a kill and one from a camp; Reset.

### 6.2 After the beta

1. The upgrades (II, III) of the six basics and Sumigakure (data plus small effects; Ikazuchi III
   reuses Hachiman).
2. Shijima: the other sense's hook and its probe.
3. Nukegara, then Kodama after the wind-chime research.
4. The experience redirect (`xp_per_tama`) after one `xpprobe` session.
5. Joined arts; the war table's classes as school passives; Ghost Host and Genjutsu upgrades.

---

## 7. Headset checks and log lines (when built)

- Load: `hand signs: no spell chain collides with another (15 spells; ...)`, `one-hand seal: 13
  chains, none collides`, `skills: on, ... Tama, ... learned`.
- Each cast: the existing `jutsu: <art> CAST (two hands x..)` and the art's own line, e.g.
  `gofu: UP: 3 talismans, 20 s`, `gofu: ABSORBED a hit of 23.0 from <who> (2 left)`, `hitodama:
  healed 61 -> 98 of 150 over 1.5 s`, `ikazuchi: STRUCK <who> at 14.2 m (2 strikes, stun)`,
  `tsukumo: kunai 3 of 9 at <who> (6.1 m): HIT`, `sumigakure: the ink for 8 s (notice x0.05,
  smoke 1)`.
- The settle rule: `hand signs: settle: the art waits for the clasp (0.1 s)`.
- Tama: `skills: +1.00 Tama (a camp freed: <name>): 4.42`, and the page's numbers match.

## 8. Open questions (probes that settle them)

1. Which fire ammo and whether ThrowingDaggerSpirit are loaded in the open world:
   `SmokeAtPointGame.h:84` TemplateLoaded for 1, 11, 28, 30, logged at load (a read, no build risk).
2. Does a 0-damage hit on the onryō still play the hit reaction? (Gofu's feel.) Partly settled,
   2026-12-17. [static] A blow of 0 is still delivered (`+0x859930` sets its flag whatever the
   amount); only its two "did damage" tags are left out. [rec] The reaction starts in the same game
   update as the damage (bout 370). Whether it waits for the damage: Gofu's `gofu: probe:` line says.
   And the damage step also runs as an ESTIMATE, every frame of an attack's wind-up (the parry grade,
   `+0x8582AD`): `JinBuffs.h` "What one damage step is". Only its call at `+0x850A60` is a blow.
3. Is `+0x94F0D0` hearing? (Shijima.) Log both rates while a stick-sprint passes behind a guard.
4. What the wind chime launches (Kodama): `gadget_probe.txt` while throwing one.
5. The game's experience per deed (the redirect's rate): `progression.txt xpprobe` for one session.
6. A Kagefumi step onto slopes, roofs and stairs: the same check Genjutsu's swap still needs.

## 9. Clean room and sources

Ideas and facts about other games come from public pages only; no code, assets or data of theirs
or of other mods. The game's facts come from the mod's own static reading of the pinned exe,
recorded in the docs cited above. Every name here is an ordinary Japanese word or a figure of
public folklore; none is taken from another game's ability list.

- The Wizards: [Unreal Engine developer interview](https://www.unrealengine.com/developer-interviews/how-the-wizards-perfected-the-art-of-throwing-fireballs) (via JUTSU.md 2.1).
- Blade & Sorcery 1.0 skill tree: [Road to VR](https://roadtovr.com/?p=171817),
  [GamePressure, Crystal Hunt explained](https://gamepressure.com/newsroom/crystal-hunt-in-blade-and-sorcery-new-mode-explained/z36f52),
  [Steam community discussion](https://steamcommunity.com/app/629730/discussions/4/6513974776606248561).
- Sekiro skill trees: [Fextralife, Skills](https://sekiroshadowsdietwice.wiki.fextralife.com/Skills),
  [GamePressure, character development](https://www.gamepressure.com/sekiro-shadows-die-twice/character-development/z8c1a3).
- The base game's techniques: [Fextralife, Skills and Techniques](https://ghostoftsushima.wiki.fextralife.com/Skills+and+Techniques),
  [Push Square](https://www.pushsquare.com/guides/ghost-of-tsushima-all-techniques-and-best-techniques-to-learn);
  the Legends classes: [Fextralife, Samurai Abilities and Perks](https://ghostoftsushima.wiki.fextralife.com/Samurai+Abilities+and+Perks) (via CHI-HOMURA.md).
- Folklore: [Onibi](https://en.wikipedia.org/wiki/Onibi), [Hitodama](https://en.wikipedia.org/wiki/Hitodama),
  [Tsukumogami](https://en.wikipedia.org/wiki/Tsukumogami), [Kodama (spirit)](https://en.wikipedia.org/wiki/Kodama_(spirit)),
  [Yakusanoikazuchi](https://en.wikipedia.org/wiki/Yakusanoikazuchi), [Ofuda (gofu)](https://en.wikipedia.org/wiki/Ofuda),
  [Onryō](https://en.wikipedia.org/wiki/Onry%C5%8D).
