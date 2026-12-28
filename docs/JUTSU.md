# Jutsu: hand-sign spells for the beta (research and design, 2026-12-09)

> **Status (2026-12-10):** 🟡 the seal stance and the five beta spells are built and on, not confirmed in the headset (README).

Beta gate (Fri 2026-12-18): "jutsu spells". Branch `research/jutsu` from `test/rolling-23`.
This is the design; the only code on the branch is a small, safe fix to the seal stance's
feedback (section 1.4). Nothing here has run in the game yet.

Tags: **[log]** read in the owner's logs of 2026-12-08/09; **[repo]** in the mod's code;
**[static]** read in the pinned exe (v1053.9.1110.1020) by earlier research, cited by file;
**[public]** a cited public source; **[guess]** not checked.

Related: `src/game/HandSigns.h`, `src/game/GhostHost.h`, `src/game/GhostClones.cpp`,
`docs/CHI-HOMURA.md`, `docs/MUSHIN.md`, `docs/KAGE-KUBI.md`, `src/game/SmokeAtPoint.h`,
`src/game/EffectCatalogue.h`, `build/housekeeping/captures/HAND-SIGN-SPELLS-RESEARCH.md`,
`build/housekeeping/captures/GHOST-HOST-VISIBLE-RESEARCH-2026-12-08.md`,
`build/housekeeping/build/legendsgear/docs/LEGENDS-GEAR.md`, and on `feat/spawn-system`
`src/game/SpawnSystem.h`.

## For the owner (the short version)

- **Why the hand signs did nothing:** the recogniser worked. You entered the seal stance 8 times
  on 2026-12-08 (two sessions) and felt its buzz, but in every one your hands turned at most
  about 7 degrees about the sign axis (the most any hand turned any way was 34), and you let a
  grip go within 0.3 to 1.3 s. With your `hand_signs.txt` (`step 90`, `tolerance 22`) a sign
  needs one hand turned at least 68 degrees and held a quarter second. No sign was made, so no
  spell was cast and no ghost clone was ever asked for. The menu didn't open because the clap
  no longer opens it (since 2026-12-07 the clap is the seal stance) and your table has no
  `guide` spell. After 14:21 on 2026-12-08 no clap was tried again.
- **The fix on this branch:** a stance that ends with no sign now logs how far each hand turned,
  and `menutap 1` in `hand_signs.txt` brings back the old clap: a clap let go within 1 s with no
  sign opens the VR menu. Off without the word.
- **The beta's spells (5, plus one stretch):** each is one big wrist turn (90 degrees), except the
  ultimate, which is two:

  | Spell | Sign | What happens | Cost |
  |---|---|---|---|
  | Ghost Host (clones) | right hand tipped forward | ghost fighters at your enemies, attack when you swing | 1 Resolve + drain |
  | Chi-Homura (fire blade) | left hand tipped forward | the fire blade and drain, no pose needed | as Chi-Homura |
  | Kemuri (smoke vanish) | right hand tipped back | the game's smoke bomb bursts at your feet | 1 Ki |
  | Guide | left hand tipped back | the VR menu | free |
  | Hachiman's Fury (ultimate) | both back, then both forward | a chain of Mushin dash cuts through up to 3 enemies | 3 Resolve |
  | Spirit Dog (stretch) | left back, right forward | a dog that fights for you | 2 Resolve |

## 1. The current recogniser, and why the owner saw nothing

### 1.1 What is built [repo]

- **The seal stance** (`HandSigns.h`, run by `xr/HeadTracking.cpp` UpdateHandSigns on the XR
  thread): the prayer clap (both grips and both triggers, the controllers together and side by
  side at the chest, nothing in either hand) held 0.3 s. On entry: both hands buzz 0.5 for
  40 ms, the log says `SEAL STANCE`, and each controller's orientation is the baseline. The
  stance lasts while both grips are held.
- **A sign:** each hand's turn since the baseline. With only x-axis spells, the swing-twist split
  (the twist about the grip's +X, the palm normal: the fingertips tipping forward or back with
  the palms still pressed). Once a spell names y or z (`Ry+90`), every hand's turn is a rotation
  vector and all three axes must sit on a step. A hand within `tolerance` of a step for `hold` s
  is a sign; chains of up to 6; auto-cast when the chain is a spell no longer spell starts with.
- **Effects** (HeadTracking.cpp CastSpell): `guide` (the VR menu) and `ghost_host`
  (realhit::CastGhostHost, GhostHost.h; with `visible` in ghost_host.txt, real clones,
  GhostClones.cpp).
- **Cancels:** a grip let go, the hands apart 0.3 s, anything in a hand, riding, down, a
  cutscene, a menu, 8 s with no sign.

### 1.2 The owner's settings [log]

`hand_signs.txt` in the game folder (2026-12-08 12:34):

```
probe
step 90
tolerance 22
spell gh_x as ghost_host R+90
spell gh_xn as ghost_host R-90
spell gh_y as ghost_host Ry+90
spell gh_yn as ghost_host Ry-90
spell gh_z as ghost_host Rz+90
spell gh_zn as ghost_host Rz-90
```

So: any 90-degree turn of the right hand, about any axis, casts Ghost Host. The `y`/`z` spells
switch on the axes recogniser. `ghost_host.txt` is `visible`. Every session from 2026-12-08 13:43
to 2026-12-09 10:31 logged `hand signs: ON ...` with that table.

### 1.3 What happened [log]

`tsushimavr.10.log` (2026-12-08 13:43 to 14:21) and `tsushimavr.8.log` (16:23 to 16:54) are the only
logs with stances. All of them:

| Time | Stance lasted | Biggest x turn (L / R) | Biggest swing (L / R) | Ended by |
|---|---|---|---|---|
| 13:59:43.6 | 0.25 s | 0.5 / 3.1 | 7 / 9 | a grip let go |
| 13:59:44.4 | 0.6 s | 3.2 / 1.2 | 16 / 17 | a grip let go |
| 13:59:45.8 | 1.3 s | 4.5 / 4.4 | 34 / 23 | a grip let go |
| 13:59:47.6 | 1.2 s | 7.0 / 0.9 | 13 / 11 | a grip let go |
| 13:59:49.2 | 1.1 s | (similar) | | a grip let go |
| 16:35:14.0 | 0.5 s | | | a grip let go |
| 16:35:15.0 | 0.4 s | | | a grip let go |
| 16:35:18.5 | 1.0 s | | | a grip let go |

Four more claps formed (14:11, 14:12, 14:16, 16:50) but never became a stance (busy, or released
before 0.3 s). No `sign`, `fizzle`, `CAST` or Ghost Host cast line exists in any log. The
`Ghost Host: learned an attack ...` lines are the clones' attack keys being learned from enemies
hitting Jin, not clones. No log after 2026-12-08 16:54 has a clap.

**Conclusion.** The recogniser did fire (the stance), and the angle maths matched the probe. The
owner never made a sign, because nothing told him what to do next: the stance's only feedback is a
40 ms buzz, the clap he knew used to open the menu, and the sign (a 68+ degree wrist tip with both
grips and triggers squeezed) was never explained in the headset. He waited, saw nothing, and let go.
Two smaller factors: with the axes recogniser, a hand counts only when all three axes are near a
step, so a big but sloppy tip (40 degrees off another axis) is "unclear"; and squeezing both
triggers while tipping a wrist is awkward, which may have made the grips slip.

### 1.4 The fix on this branch (code, behind hand_signs.txt)

- `HandSigns.h`: the recogniser reports a stance that ended with no sign (`Output::noSign`) with
  each hand's biggest turn about x, y and z (`Output::peak`) and how long it lasted. HeadTracking
  logs it: `hand signs: no sign was made in 1.3 s; the biggest turns: left x 5 y 30 z 16, right
  ... (a sign: a hand turned 90 deg, +-22, and held 0.25 s)`. Every stance now says why it did
  nothing.
- `menutap <s>` (new word, 0.2 to 3 s, off without it): a stance let go (a grip) within `<s>`
  seconds with no sign made opens the VR menu (the clap's old meaning, as the `guide` spell does).
  A sign made, a cast, or a longer stance never opens it.
- `tests/hand_signs_selftest.cpp`: 10 new checks (231 in all).

**Suggested `hand_signs.txt` for the next headset test** (x only, so the simple recogniser and
`purity` are used; the five beta spells' signs, the unbuilt ones log "no spell the mod knows"):

```
probe
step 90
tolerance 22
hold 0.2
menutap 1
spell ghost_host R+90
spell chi_homura L+90
spell kemuri R-90
spell guide L-90
spell hachiman L-90R-90 L+90R+90
```

`tolerance` accepts 5 to 22 today, so a sign is a tip of 68 degrees or more. If that proves
too far, the beta could widen the word's range with step 90 (the cap `0.5 * step - 0.5` already
keeps the bins apart): a one-line change, not made here.

## 2. The jutsu design for VR

### 2.0 The onryō's arts: what is in the build (2026-12-17)

The design is [JUTSU-TREE.md](JUTSU-TREE.md): 15 spells in four schools (`Jutsu.h` `kSpellTable`, one row
each: name, school, signs, Ki, power, cast sound). The first sign names the school, the second the art:

| School | Two hands | One hand | Arts (the second sign) |
|---|---|---|---|
| Elements 天 | left forward | in | Onibi (right forward / forward), Ikazuchi (left forward / in) |
| Spirit 霊 | right back | back | Tsukumo (right forward / forward), Hitodama (left back / out), Gofu (left forward / in) |
| Combat 武 | both back | out, back | Urami (both forward / forward) |
| Stealth 影 | left back, right forward | out, in | Sumigakure (right back / back), Kagefumi (right forward / forward), Reigan (left forward / in), Nukegara (left back / out), Shijima (the same sign again / two hands only) |

Ghost Host, Genjutsu, the guide and the secret keep the one sign each they had.

**Each art registers its own code** (`JutsuArts.h` `Register`). Since 2026-12-17 eleven have it: Gofu,
Hitodama, Urami, Onibi, Ikazuchi, Tsukumo, Sumigakure, Ghost Host, Genjutsu, the secret and the guide.
Kagefumi, Reigan, Nukegara and Shijima come later.

- **The four old spells are gone:** Urami took Chi-Homura's place, Sumigakure Kemuri's, Ikazuchi
  Hachiman's Fury's, Tsukumo the Spirit Dog's. Their old signs (left forward, right back, left back with
  right forward) are now the schools' first signs and cast nothing alone; both back, then both forward is
  Urami. An old save's loadout has each art in the old spell's slot. If an art's code is missing from a
  build, the old spell stands in for it with its own name and signs (`ActiveSigns`, `ShownOf`).
- **A jutsu that does not go says why in view** (`JutsuGame.h` `Say`, `JutsuArts.h` `WhyFor`): not equipped,
  not learned, coming later, or the art's own reason ("Sumigakure: no smoke could be made here"). The log:
  `jutsu: told the player: "..."`.
- **An art with no code** cannot be equipped or learned; its sign is refused with the fizzle and "coming later"
  (`... REFUSED: not built yet`).
- **A player's own `hand_signs.txt`** is never changed; an old id in it (`spell kemuri L+90`) casts the art
  that took its place. A shipped table with tuned settings keeps them and is read with today's spells; the
  update's migration adds only the new settings to the file, never a spell in the way of one of the player's
  (`SignLineFits`). The old ids are read in `jutsu.txt`, `ki.txt` and the saved loadouts too.

**`settle <s>`** (`hand_signs.txt`, 0.1; 0 turns it off): after a school's sign, when more than one art can
follow, the art's sign counts at its usual hold once both hands have rested near upright that long. Without
that rest it must be held `settle` longer, so quick hands are slowed, never refused; what is left of the
school's sign while one hand comes back first never counts. A chain with only one way on (Hachiman's Fury,
Urami, Kanashibari) has no settle at all.

**Two hands on their way the same way** (a pair such as both back): a one-hand sign waits up to 0.25 s, only
while the hand behind is still moving.

Both were checked against the owner's own signs from the log (`tests/owner_signs.h`: bout 370 and
2026-12-16 15:29 to 15:32, 14 seals), replayed in `hand_signs_selftest` and `one_hand_seal_selftest`: the
same spell each time, within 60 ms of the log.

**Cast sounds:** every spell has one (`jutsu_selftest` checks it). The four schools' are synthesized
(`JutsuSynth.h`): Combat a low growl and a drum, Elements a crack, fire and a rumble, Spirit a breath into a
temple bell, Stealth an ink drop and an exhale. An art may name its own (`Art::sound`). A refusal is the
fizzle.

The rest of this section is the design of 2026-12-09; the arts are 2.9 to 2.12.

### 2.1 Principles

- **Few, big, distinct signs.** The Wizards, a gesture-casting VR game, kept six basic spells,
  one gesture each, and kept the gesture when a spell was upgraded; reviewers praised it for
  avoiding complex rune drawing, and noted gestures sometimes were not detected [public: Unreal
  Engine developer interview; UploadVR review; Skarred Ghost review]. Our signs are 90-degree
  wrist tips about one axis: the easiest to make and to tell apart, and already built.
- **Single signs for everyday spells, a two-sign chain for the ultimate** (it should take a
  moment). No spell is the start of another except where noted, so auto-cast fires at once.
- **Resolve is the cost**, as Mushin and Ghost Host already use it (Jin +0x43A4, [repo]
  Mushin.h). Legends' ultimates cost 3 Resolve, its class abilities run on cooldowns of 36 to 55 s
  [public: Fextralife Samurai, Hunter, Assassin, Ronin pages]. We use both: Resolve to cast,
  plus a short cooldown so a spell can't be spammed.
- **Feedback at every step:** the stance (a buzz, then a soft hum every 0.5 s while held, new),
  each sign (existing: a pulse on the hand that moved, ticks for the chain's length), half way to a
  sign (new: a faint tick when a hand passes half a step, so the player feels progress), the cast
  (existing: 0.9 for 120 ms on both), a fizzle (existing: two weak ticks), refused for Resolve or
  cooldown (new: three short weak pulses and a log line). Visible: the spell's own effect, plus a
  small sign glyph at the hands while in the stance (later, through the VR menu's overlay).

### 2.2 The spells

**1. Ghost Host (影武者 style "shadow clones"; the mod's name)** — `R+90` (built).
- Game call [repo]: realhit::CastGhostHost; GhostHost.h's echo hits (ray from each ghost's anchor,
  `echo` x weapon damage) and, with `visible`, GhostClones.cpp's real clones (section 3).
- Cost 1 Resolve to cast, 0.10 per echo hit, 0.25 per hit taken (ghost_host.txt), a toggle with no time limit (`time` sets one), no cooldown
  (2026-12-11: Ki is the only limiter; a recast while it is up is refused).
- Feedback: the cast pulse; each echoed swing a light pulse on the sword hand (new); the clones.
- 2026-12-11, "it didn't do anything" (log 12:28:41): five clones were asked of Mongol rosters
  (no ally roster near) and all five were given up at 6 s (GhostHost.h kAppearMs), before the spawn
  system asked their persons (it waits for the encounter to be whole for 3 s, at its looks; groups'
  members appeared 3.5 to 8.5 s after they were made; its own limit is 12 s). The echo struck only
  on Jin's swings, and his sword stayed sheathed; its sparks show only with sparks.txt. Fixed: a
  clone is waited for 13 s; the ghosts strike on their own every `strike` s (4; free, no swing
  needed); every ghost's arrival and strike sets off the game's smoke bomb there (`smoke` s apart
  at one ghost, 4) and plays the Legends spawn-in's sound; the hit is the game's own (blood). Time
  30 s (later: no limit, a toggle). Still open: a clone copied from a Mongol roster shares its team id (section 3.2); the log
  says whether the game calls it hostile after the turn.
- 2026-12-11, later (the owner: "Make the spell last forever until you turn it off. Make it more
  like a toggle"): `time` 0 (the default) is no time limit; its sign while it is up turns it off,
  whatever Ki is left (each ghost vanishes in the game's smoke bomb, the spawn-in sound, a firm
  pulse and the banner "Ghost Host: off"). It still ends when Jin is down or rides, in a cutscene
  or a menu, or when Ki runs out from the drains (a swing's echo hit, a hit taken; the ghosts' own
  strikes are free). No enemy near no longer ends it: the ghosts wait for the next.
- Chi-Homura and Mushin are toggles too (same day): Chi-Homura burns with no time limit until its
  gesture or sign again turns it off (docs/CHI-HOMURA.md, the toggle); Mushin costs 1 Ki once
  (ki.txt `mushin_drain 0`, `mushin_swing 0` are the defaults) and runs until it is kicked off.

**2. Chi-Homura (血焔, the fire blade)** — `L+90`.
- Today it starts from a pose (the katana sheathed, hands on scabbard and hilt) and R3 [repo,
  docs/CHI-HOMURA.md]. The sign adds a second way in: a new `chihomura::CastFromSign()` that starts
  it as the R3 click does, but without the pose (the hands are empty in the stance; the blade burns
  once drawn). The effects: the game's particle systems by name through TRIGGER_PSYS's path, the
  name looked up (+0x58DA70, kind 0x3C8) and instanced on the katana or Jin (+0x747E30), stopped
  by +0x74DC30 [static, EffectCatalogue.h; the global psys scan on fix/chi-homura-fx-2]. Default
  `fireblade` on the blade, `burn` round Jin, optional `leech` on drained enemies. The drain heals
  Jin per hit (OnDamage).
- Cost and time: Chi-Homura's own (chi_homura.txt); no cooldown (a recast while it burns is refused).
- Risk: the psys may not be in the katana's or Jin's prefab tables in story mode (only known
  live; fix/chi-homura-fx-2's scan is the answer). Until it shows, the drain still works.

**3. Kemuri (煙, smoke vanish)** — `R-90`. After the Assassin's Toxic Vanish ("turns you invisible
in a poison smoke cloud that staggers nearby enemies", 55 s cooldown) [public: Fextralife Assassin].
- Game call [repo, static, untested]: SmokeAtPoint's path: the game's own smoke bomb made at Jin's
  feet (+0xBABA70(ammo 19, matrix)) and set off at once (+0xBB0460, fuse 0), as Kage-Kubi's
  `smoke cost 1` does (CameraProbe SpendSmokeBomb takes one of Jin's). The game's smoke then does
  what it does in the story: enemies lose Jin, and an assassination window opens.
- Cost: 1 Ki (`cost kemuri`). Since gadgets cost Ki (2026-12-17) no smoke bomb is taken for it; with
  ki.txt `gadgets ammo` one of the player's smoke bombs first, the Ki with none left. No cooldown.
- Feedback: the smoke itself, a low long pulse on both hands. Optional `smokeheal` psys
  (`fx_legends_smoke_heal`) round Jin, if it is in his table.

**4. Guide (the VR menu)** — `L-90` (built: the `guide` effect), and `menutap` for the old clap.
Free, no cooldown.

**5. Hachiman's Fury (the Samurai's ultimate; the game's name)** — `L-90R-90 L+90R+90` (both hands
tipped back, then both forward: drawing back, then the thrust). Legends: "a series of
lightning-fast strikes against a group of enemies", 3 Resolve [public: Fextralife Samurai].
- In the exe the ultimates are gear kinds `UltimateBrutalStance / Shadowstep / Highmoon /
  Strategist / Flurry`, and **`UltimateFlurrySinglePlayer`** [static, LEGENDS-GEAR.md]. A
  "single player" flurry kind suggests the game itself has a story-mode variant [guess]. Whether
  its ability rows are on Jin's katana in story mode is unknown.
- Two paths, A first:
  - **A (the mod's own, all parts built):** Mushin's dash strike (docs/MUSHIN.md: the dive asked
    through the ability ask +0x873320, always hits, dismembers) chained to up to 3 enemies within
    8 m, nearest first, with Mushin's slowed time round it. Ends early if a target dies or goes.
  - **B (probe first):** look for the Flurry's ability rows on Jin's weapons (the rows at
    `[weapon+0x28]+0x350`, 0xE0 each, as GhostClones scans) and ask the key with reason 123 at the
    nearest enemy. A `hachiman probe` word logs every row key of Jin's katana while Legends'
    `UltimateFlurry*` kind is looked up; if a key matches, B replaces A's cuts.
- Cost 3 Resolve (refused below), no cooldown.
- **Built (step 5, src/game/Hachiman.h, untested live):** path A as above (8 m from Jin, then
  8 m from each last target; the cuts never handed to Mushin, so no draw-cut Resolve on top).
  Path B: the first cast of a session logs every row key of Jin's katana (read only);
  `key hachiman <hex>` in jutsu.txt makes the flurry asked first when the katana has that key.
  The log names the path that ran.
- Feedback: a rising pulse train while the chain runs, a hard pulse per cut.

**6. Spirit Dog (stretch; the Ronin's class ability)** — `L-90R+90` (the hands opposed). Legends:
"Spirit Animal: summons a friendly dog companion for a short time" [public: Fextralife Ronin].
- Game call: one ally made through the SpawnSystem (section 3) from an animal roster entry (a
  wild dog archetype, AnimalKind.h), turned to Jin's side like a clone, 25 s, then Release. Same
  risks as the clones plus "is any dog roster near".
- Cost 2 Resolve, no cooldown. Post-beta if the clones are not solid by Tuesday.
- **Built (step 6, src/game/SpiritDog.h, untested live):** the kind is the first resident dog,
  wolf or Oni dog kind (enemies::RosterKinds, read only) the spawn manager may spawn; made by
  spawnsys::Spawn (caller `spirit`, Faction::Ally) in a hostile roster within 40 m, turned like a
  clone when it appears (paid then), let go after 20 s by spawnsys::Release. No resident dog kind:
  logged, refused, cooldown given back. The Ronin's own spirit-dog look is not used (no kind known).

**7. Genjutsu (幻術, the illusion; 2026-12-11)** — `L+90R+90` (both hands tipped forward at once).
The owner: "if you die, you and the enemy switch places, and you're stabbing him in the back when
he stabs you in the back, and you keep fighting after that."
- **Built (src/game/Genjutsu.h, GenjutsuGame.cpp; untested live).** The cast arms it: 2 keys of
  Ki (ki.txt `cost genjutsu`), paid when it is armed, no cooldown, no time limit. A toggle: its
  sign again ends it (nothing given back); a cutscene, a menu, a load (a new Jin) or a death by
  another way end it too. The banner "Genjutsu: the illusion is cast" / "Genjutsu: off".
- **How death is stopped:** the game's damage step is hooked at its join after Jin's Defense and
  before the lethal checks (+0x854533, JinBuffs.h; the hook is put in at the first cast, never in
  safe mode; no hook, the cast is refused and refunded). While armed, a hit whose health damage
  (xmm7) takes all of Jin's health is cut so he keeps a quarter of his most health; the spell is
  spent; for 2 s every other lethal hit is cut the same way (the swap is never killed in its
  middle). He is never downed, so spirit.txt's final death never comes into it.
- **The killer:** the last attacker of Jin the mod saw (RealHit's NoteAttackerOfJin: the game's
  hit request on Jin in BlockHit's Meets, or a hit the game blocked) within 1.5 s, alive, not an
  ally, within 6 m.
- **The swap (the camera update):** the smoke (the game's smoke bomb set off at once,
  SmokeAtPoint) at both spots, Kage-Kubi's slowdown, the banner "Genjutsu", a strong pulse; he is
  placed on Jin's old spot facing the way he struck, then Jin 90 cm behind him facing his back
  (placejin::PlaceNow: the warp's SetWorldMatrix, no velocity, CHero's reset for Jin, on the
  ground the game's ray finds). 0.3 s later the slowdown ends and Jin's stab: the game's own
  stealth kill asked at him (the hidden tanto's 0F2E52D49C0F3A98, then 0F2E52D4830016D5, as the
  lethal tanto's trigger asks it, with the mod's killing hit behind it), else the mod's own killing
  hit through his guard. The fight goes on.
- **No killer** (an arrow from far, a fall, fire, a stale or dead attacker): Jin survives, the
  smoke at his spot, and he blinks 4 m away (from the attacker when one is known, else back from
  the way he faces). Logged with the reason.
- **The black sky** (the owner, 2026-12-11: "When Genjutsu gets cast, it should have an effect
  where it turns the sky black"; src/game/GenjutsuSky.h; untested live). While the illusion is
  armed the sky goes to a black void and the world stays lit: the blended environment set gets
  SKY_BRIGHTNESS, CLOUD_BRIGHTNESS and VOLFOG_RAYLEIGH_STRENGTH toward 0, VOLFOG_BRIGHTNESS
  x0.15, no SUN_FLARE_TINT, DESATURATION at least 0.3. In over 1 s at the cast; at the trigger it
  snaps back in 0.12 s with a flash of the sky (the illusion breaking); 1.5 s back when the sign
  ends it; at once for a cutscene, a menu, a load or a death. Written after Mushin's storm and
  the Legends red, so it wins over the storm while both are up. jutsu.txt: `genjutsu sky
  black|none`, `genjutsu sky strength <0..1>`, `genjutsu sky ease|back|break <s>`, `genjutsu
  sky flash yes|no`. Log lines `genjutsu: sky: ...`.
- Log lines start `genjutsu:` (ARMED, TRIGGER, grace, THE SWAP, no swap, the stab).
- Needs a live check: the enemy kept at his new spot (his AI and navigation may pull him back),
  the stealth kill's yes on an aware enemy (else the mod's hit), falls and fire that may not go
  through the damage step's join, and the ground ray on slopes.

**Considered and left out of the beta:** the Hunter's Eye of Uchitsune ("targets three enemies and
guarantees a headshot on each", 3 Resolve [public: Fextralife Hunter]) needs the bow in hand, which
the stance forbids; it fits a bow gesture better. The Assassin's Shadow Strike (strike from a
distance) overlaps Kage-Kubi's blink. The Ronin's Breath of Izanami revives allies (none in story).

### 2.3 The sign map at a glance

```
        L-90 (back)        L 0               L+90 (forward)
R-90    [chain start]      Kemuri            -
R 0     Guide              (neutral)         Chi-Homura
R+90    Spirit Dog         Ghost Host        Genjutsu (alone) / Hachiman's 2nd sign
Hachiman's Fury = L-90R-90 then L+90R+90
```

No spell is a prefix of another (L-90R-90 is only a chain's start), so every spell auto-casts the
moment its last sign is held. Genjutsu's L+90R+90 is a spell by itself only as a first sign; after
L-90R-90 it is Hachiman's second.

### 2.3b The one-hand seal (2026-12-11, `OneHandSeal.h`)

The owner: jutsu must be castable while holding weapons and in hand-to-hand. **Any free hand
makes a FIST with the thumb on the thumb rest** (grip, trigger and the rest's touch: three
buttons, not two) and holds it **still** on the chest's centre line (within 10 cm of the middle)
0.3 s: a short buzz on that hand. The owner, 2026-12-11: "you'll be looking for 3 buttons, not
2" - the first version took the grip alone (a point), which is every grab's, and sealed instead
of two-handing the katana. The grip alone never seals now, so grabbing a hilt, the reins or a
haft is untouched. The third button is the thumb rest (or, on controllers without one, the
thumb resting on the stick: touched, not pressed, inside the dead zone; 2026-12-12,
`ThumbSense.h`, `thumb_rest.txt`); without a real thumb rest the fist is held 0.5 s. A
controller with no thumb sensor at all: the grip and trigger held 0.5 s (the log says which).
A fist moving faster than 0.4 m/s, or within 0.4 s of a punch (1.5 m/s),
does not arm. The other hand may hold the katana, the tanto or a spear; a free fist near it
(35 cm) is the fist seal forming (2.3c), and Raiken's stance (both fists at the ribs, 20-24 cm
to each side) is off the centre line. Then
**tip that hand about 90°** and hold it `hold` s (hand_signs.txt's, 0.2 s in the beta table);
the hum and the half-way tick are the clap's. While the fist forms and the seal lasts (and
until that grip is let go after it), that hand's grip and trigger are kept from the game (the
left grip is the game's block).

The tips are measured in the world against the head's level frame (not the controller's own
axes), so they mean the same however the hand is held: **forward** (fingertips away from the
chest), **back**, **in** (toward the body's middle: the left hand to the right, the right hand
to the left) and **out**. Turning the hand like a key is ignored. Each tip counts within 30° of
90 with the other part under 45°, and a hand must come back near upright (under 35°) before the
next tip counts.

```
forward            Ghost Host     (the clap's R+90)
back               Kemuri         (R-90)
in                 Chi-Homura     (L+90)
out, forward       Genjutsu       (both forward)
out, back          Hachiman's Fury (both back, then both forward)
out, in            Spirit Dog     (L-90R+90)
out, out           Guide          (the VR menu, L-90)
```

One hand cannot make the clap's two-hand signs, so they are **two tips in a row, the first
always out**. Out alone casts nothing, so no single tip is the start of a longer chain and every
spell still casts the moment its last tip is held (no waiting). Out with no second tip within
`timeout` s fizzles. The effects, costs and toggles are the jutsu rules' (below), the same as the
clap's. The seal ends when the grip is let go, the hand leaves the chest (25 cm from where it
began, 0.3 s), it takes something, the clap's stance starts, riding, down, a cutscene, a menu or
the bow, or after `idle` s with no tip. It is on whenever hand_signs.txt is; the log says
`one-hand seal: ...`, and `probe` logs the hand's tip angles.

### 2.3c The fist seal, and empowered two-hand casts (2026-12-11)

**The fist seal** (`OneHandSeal.h`, for hand-to-hand): both free hands are fists (grip and
trigger) held **knuckle to knuckle** at the middle of the chest for 0.3 s: the controllers within
16 cm, each pointing at the other. Then tip the fists together (or one of them) with the
one-hand seal's tips and mapping above. Both fists' mean turn is read, and left and right are
the right hand's: to the right is **out**, to the left is **in**. It ends when a fist opens, the
fists part, or a hand takes something; both hands' buttons are kept from the game meanwhile.
- **Not the clap:** the clap's palms point both controllers the same way; knuckles point them
  at each other. `HandSigns.h` Input::fistShape keeps the clap from forming on the knuckle shape
  (selftested: without that gate the clap would take it).
- **Not Raiken:** Raiken's stance is the fists chambered at the ribs, 20-24 cm to each side and
  44 cm apart (`RAIKEN-POSE-2026-12-11.md`, feat/raiken `Raiken.h`: each fist 10-36 cm to its
  side, scaled 0.75-1.35). The fist seal needs the fists within 16 cm, each about 5 cm off the
  middle, so neither can be taken for the other (selftested with the capture's pose and the
  copied ranges). Raiken.h could also refuse fists under 20 cm apart, to be safe.

**Empowered casts.** The owner: "if you use two hands, you get a more powerful spell." The clap
(the seal stance) and the fist seal cast the **empowered** spell; the one-hand seal casts the
plain one. Each spell's power (`Jutsu.h` PowerOf) multiplies one thing and is logged by the cast
(`jutsu: <spell> CAST EMPOWERED (two hands) x..`) and by the spell:

| Spell | Empowered | Where |
|---|---|---|
| Ghost Host | x1.5 ghosts (6 -> 9, at most 8) | RealHit.cpp GhostList |
| Chi-Homura | x2 the heal: 50% of each hit's damage back to Jin, not 25% | ChiHomuraGame.cpp drain |
| Kemuri | x3 smoke: two more of the game's smoke bombs, 2 m to either side | JutsuGame.cpp GameStep |
| Hachiman's Fury | up to 5 cuts, not 3 (and the chain's time x5/3) | Hachiman.h Plan, RealHit.cpp BeginFury |
| Spirit Dog | out 30 s, not 20 | SpiritDog.h Life, JutsuGame.cpp |
| Genjutsu | at the swap Jin is also healed to half his health | Genjutsu.h HealTo, GenjutsuGame.cpp |
| Guide | the same | - |

**The cost:** an empowered cast costs **a quarter more** (x1.25) of what the jutsu rules spend:
Hachiman 3.75, the Spirit Dog and Genjutsu 2.5, Kemuri 1.25 when Jin has no smoke bomb (one smoke
bomb pays for all three). For Ghost Host and Chi-Homura the gate checks the x1.25 cost, but they
spend their own files' cost unchanged. Two hands are slower to free in a fight, so a little more
Ki buys a lot more spell. Not built: Chi-Homura's fire burning hotter, and Genjutsu's slow lasting
longer (only the heal is more).

### 2.4 Shared rules (new, in a small pure `Jutsu.h`)

- Per spell: Resolve cost (`cost`), cooldown (`cooldown` s), and whether it may be cast in combat
  only. A spell refused logs why (Resolve, cooldown, nothing to target) and buzzes three times.
- `jutsu.txt` (game folder) holds the numbers; `hand_signs.txt` keeps the signs. Off without
  hand_signs.txt, as today.
- `infinite_resolve.txt` makes them free, as Ghost Host does.

### 2.4b The jutsu loadout (2026-12-14, `JutsuLoadout.h`)

The owner: "I do want to change that system where the jutsus are something that you can equip from
the VR menu, so you can kind of create your own samurai jutsu setup."

- The in-game VR menu's **Skills** page has it under **Loadout** (2.4c; the Equipment page's
  "Skills" row opens the page). The list shows every jutsu with its icon, name, kanji and cost, ticked when equipped; picking one shows what
  it does, its cost, its two-hand signs (from `hand_signs.txt`), its one-hand and fist tips
  (`OneHandSeal.h`), and Equip or Take off. All of it is read from `Jutsu.h`'s `kSpellTable`.
- **6 slots** (`slots <n>` in `jutsu_loadout.txt` changes it). The six jutsu every player has
  today fit, and the first-run loadout equips them all, so the update takes nothing away.
- **The first run equips only what can be cast** (2026-12-17): the arts with code, the stand-ins of the old
  spells included (2.0), in `kSpellTable`'s order, the six basics first. Until the player changes it (the
  record has a `first_run` line) it is worked out again at each start, so an art built later takes its place
  (with every slot full, the last of the six makes room). The log: `the first-run loadout, never changed by
  the player, worked out again ...: <was> -> <now>`. Equip or Unequip, or a secret that takes a slot, ends
  that. A changed loadout, and every record from before this line (v0.3.5 and earlier), is never touched.
- Only an equipped jutsu casts. The sign of one that is not equipped does nothing: the soft refusal
  buzz (three weak pulses) and `jutsu loadout: <name> REFUSED: not equipped ...`. The guide's sign
  (the VR menu) is not a jutsu and always works. A running toggle (Ghost Host, Chi-Homura, Genjutsu)
  can still be ended by its sign after it was taken off.
- **Secret jutsu** (`SpellInfo::secret`, Shuradō: Kanashibari) show as "??? — a secret sign. Find
  it" until cast once. That first cast always goes (it is how the secret is found), then it takes a
  free slot when there is one. Its sign is never shown, even once found.
- **Every slot full** (2026-12-17, the owner: "for some reason I can't equip Ghost Host"): Equip is never
  greyed. It asks which equipped jutsu gives its slot; one tap puts the new one there.
- **Saved per save slot**, never in the game's save: `<save folder>\TsushimaVR Jutsu\<slot>.jutsu`,
  written when the game writes that slot and read when it reads it, plus `current.jutsu` after each
  change. A slot with no record takes `current.jutsu`, else the first-run loadout. `current.jutsu` is never
  written before a save was read (or a new game saved).
- `jutsu_loadout.txt` ships `on`; `off` lets every jutsu cast as before (the page still shows).
- The panel's font is ASCII only, so letters past ASCII (the kanji, ō, the torii) are drawn from
  the system's fonts through GDI (`debug/WideGlyphs.cpp`), once each per size.

### 2.4c The skill tree and the Skills page (2026-12-17, `SkillTree.h`)

The owner, 2026-12-17: "start working on implmenting jutsu skill tree." The design is
[JUTSU-TREE.md](JUTSU-TREE.md) section 4; this is what is built.

- The VR menu's **Skills** page took the Jutsu page's place: four schools (Combat, Elements, Spirit,
  Stealth), **Loadout** (the slots above: equip and unequip as before) and **Respec**. With
  `skill_tree.txt` off the old Jutsu page opens there instead, and every jutsu is yours.
- **Nothing is taken away:** every jutsu a player had is known from the start, in old saves too. An
  art whose code is not in the build (`JutsuArts.h`) is shown as "locked, coming later" and cannot be
  bought or equipped; it opens by itself when its file registers it. An art's rank II or III is the
  same until its `built` word in `SkillTree.h` is true.
- **The arts play at the rank learned** (`JutsuArts.h` `RankNow`; a higher `rank` in the art's own file wins,
  for tests). To learn now: II of Urami, Onibi, Ikazuchi, Gofu, Hitodama, Tsukumo and Sumigakure, III of
  Urami and Hitodama. The log: `skills: the arts play at: ...`.
- **Tama** pays for ranks (1, 2 or 3 by tier; tier 2 once 3 are spent in all, tier 3 once 6 are spent
  in its school). A kill gives 0.02, an assassination 0.10, a standoff won 0.25, an elite 0.50 more, a
  camp freed 1, a fortress 2, a village 1, a raid held 0.50, a reward found 0.50. The game's reward
  card also comes up at the end of ordinary fights (12 of 12 in the logs of 2026-12-17), so a card
  within 30 s of a kill or a fight pays nothing.
- **The banner** never comes in a fight: what was earned is one line 4 s after it, at most every 15 s.
- **Skills** (Hara, Nukiashi, ...) set words of `ki.txt` and `sneak.txt`, after the player's own; a
  word the player's file names stays the player's.
- **Saved per save slot**, never in the game's save: `<save folder>\TsushimaVR Skills\<slot>.skills.json`,
  with the loadout's record of the same save, plus `tsushimavr_skills.json` in the game folder (the
  last state). Each write keeps the record before it as `.bak`; a damaged file is set aside as `.bad`
  and the backup is read.
- `skill_tree.txt` ships `on`. Words: `off`, `all` (everything learned), `start <tama>`, `rate <x>`,
  `gain <deed> <tama>` (kill, assassination, standoff_win, elite, camp, fortress, village, raid,
  reward), `respec anywhere`, `no_banner`.
- A rank learned plays its own chime (`SkillSynth.h`, `docs/jutsu-sounds/jutsu_learned.wav`).

### 2.5 Sign poses: Jin's hands in the stance (2026-12-11, `SignPose.h`)

The owner, 2026-12-11: the hands interlocked for the stance, then rigid, defined, symmetrical
shapes that fit into each other, each palm turning on its own with its controller.

- **The stance:** both hands CLASP: the four fingers of each wrap the back of the other hand,
  the thumbs nearly straight and side by side.
- **The palms:** each palm is held at the turn it had when the stance began, tipped by exactly
  its sign's step (+90 fingers forward, -90 back, 0 upright), not by the controller's own turn.
  It snaps to the next step in 80 ms (smoothstep) as soon as the recogniser bins the hand there,
  so a sloppy tip still shows a clean right angle. Each hand on its own.
- **The fingers:** the shape of the sign the two hands make now, changed over 80 ms. The shapes
  are bends in each hand's own joints, so the left hand's is the mirror image of the right's, and
  a sign made by both hands gives both the same shape.
- **After:** the stance over (a cast or a cancel), palms and fingers ease back in 80 ms.
- `poses off` in hand_signs.txt keeps the hands as they were (the default is `poses on`).

| Sign | Spell | Left hand | Right hand |
|---|---|---|---|
| (stance, no sign) | - | Clasp | Clasp |
| R+90 | Ghost Host | Wall | Blade |
| L+90 | Chi-Homura | Ring | Wall |
| R-90 | Kemuri | Wall | Veil |
| L-90 | the guide | Lantern | Wall |
| L-90R-90 | Hachiman's Fury, 1st | Fang | Fang |
| L+90R+90 | Genjutsu; Hachiman's 2nd | Hook | Hook |
| L-90R+90 | Spirit Dog | Muzzle | Muzzle |
| L+90R-90 | (none) | Muzzle | Muzzle |

| Shape | Fingers (bends in degrees: knuckle, middle, last) |
|---|---|
| Clasp | four wrapped round the other hand (50-56, 40-46, 20-24), thumb nearly straight |
| Wall | flat (2, 4, 2), for the other hand to press on |
| Blade | index and middle straight together, ring and little closed, thumb over them |
| Ring | index curled to the thumb's tip (45, 60, 35), the other three straight |
| Veil | four straight and together, slightly cupped (12, 10, 6), thumb folded into the palm |
| Lantern | index straight, the other three closed, thumb straight up |
| Fang | index and little straight, middle and ring closed under the thumb |
| Hook | four hooked at the middle joints (0, 90, 55): the two hands lock into each other |
| Muzzle | four bent square at the knuckles (70, 5, 3), straight after, thumb straight |

**The character poses (2026-12-18).** The owner: "The other jutsu hand poses need as much
character as the up and down hand pose we need unique poses for clap, nuetral, out/in". The
forward and back shapes above stay; the rest get their own:

| When | Shape | Fingers (bends in degrees: knuckle, middle, last) |
|---|---|---|
| The clap forming, and the stance's first 0.35 s before any sign | Gassho | pressed flat, arched back a little (-6, 0, -6), thumbs crossed (28, 20, 12) |
| The stance held, no sign (after that, and between signs) | Spire | index straight up, pressed to the other's; the rest interlaced (55-60, 45-50, 22-26); thumbs side by side |
| Out (the clap's both-hands tip, the one-hand seal's) | Wing | flung open and fanned: index bent back (-15), each next finger curled more, the little most (40, 46, 24); thumb bent back |
| In | Talon | a claw: every joint about half curled (38-44, 52-60, 42-48), thumb opposed |
| The one-hand or fist seal held, no tip | Candle | the fist with the index straight up out of it, thumb over the middle |
| The one-hand seal forward / back | Blade / Veil | the clap's right hand's |

While the clap's stance waits for a tip (out or in), each palm follows its controller (in 80 ms),
since the tip is the hands' own sideways turn; it is held to its baseline again after. The fist
seal shows the same shape on both hands. The game's fist shows while a one-hand seal forms.
`poses classic` in hand_signs.txt turns the character poses off (a test): the 12-11 table above
only, the clasp throughout, nothing on the one-hand seal, the palms held during tips. Logs:
`hand signs: poses: a character pose, its first time this session: ...` (once per shape per
session), `one-hand seal: poses: the right hand CANDLE ...`.

Where: palms on the XR thread (`xr/HeadTracking.cpp` UpdateSignPoses, PublishSignPoses, then the
hands' poses), the fingers on the game's (`CameraProbe.cpp` PoseFingers, over every other finger pose; the bends at
surfaces leave them alone). Log: `hand signs: poses: left palm +0 deg, CLASP ...`. Tests:
`tests/sign_pose_selftest.cpp` (the table, its mirroring, the snaps, the palm math, `poses`).

### 2.8 ⛩ Shuradō: Kanashibari (修羅道・金縛り), the secret jutsu (2026-12-14, a beta preview)

The design was agreed with the owner on 2026-12-12 (`build/housekeeping/captures/JUTSU-SHURADO-KANASHIBARI.md`);
the code is `Kanashibari.h` (pure, `kanashibari_selftest`) and `KanashibariGame.cpp`. Not tested in the
headset yet.

**Lore.** The onryō has already cast this life away, and Buddhism sends the wrathful to Shuradō, the Asura
realm of endless battle: where the invaders sent the onryō. The jutsu opens a kekkai (結界), a sacred
boundary, and drags the onryō's enemies into that realm. There they suffer kanashibari (金縛り), the
"golden binding": they cannot move, and only their eyes follow the ghost. The in-game words are "opens the
Shura kekkai", never "Domain Expansion".

**The sign** (secret: players see only the torii ⛩ and the line "Find the sign"; two hands only, the
clap's seal stance; no one-hand or fist seal form):

1. `L+90R-90`: the left hand tipped forward, the right back.
2. `out`: both hands tipped about 90° out from the middle (the left hand's fingertips to the left, the
   right's to the right), held 0.2 s.
3. `in`: both hands tipped about 90° into the middle (the left's fingertips to the right, the right's to
   the left), held 0.2 s. It casts here.

`out` and `in` are the jutsu's standard tips (the owner, 2026-12-14: "out is 90 degrees to the left and
in is 90 degrees to the right, like pointing into the center or pointing out from the center"), the
one-hand seal's (2.3b), here made by both hands at once. They are measured the same way
(`HandSigns.h` WorldTip, which `OneHandSeal.h` now shares): in the world, against the head's level frame
taken when the stance began; the side part within 45° of 90 (40° before 2026-12-15) and the forward part under 60°. The clap's
recogniser looks for them only when the chain so far is the start of a spell whose next sign is one, so
no other spell changes. While one is wanted no angle sign is taken, the hands may part up to 60 cm
(tipped hands move the controllers apart; otherwise 20 cm cancels as before), and the triggers let go do
not fizzle the chain. The first sign, `L+90R-90`, starts no other spell and casts nothing by itself;
after it only the tips go on with the chain (no angle sign is taken, so Kemuri, Genjutsu or Chi-Homura
cannot be cast on the way). No spell's chain is another's or the start of another's
(`HandSigns.h` Collisions, logged at load: `hand signs: no spell chain collides with another`, and
selftested on the shipped table).

**How it plays.**

| | |
|---|---|
| Cost | A toggle: nothing is spent to open it (the gate asks for one kill's Ki); the sign again closes it |
| The pull | (2026-12-16) Every enemy in the fight with the onryō within 40 m, seen or not (archers of the fight too; the unaware are left), up to 16, nearest first (`kana_targets near`: every living enemy within `reach`, 15 m), slides over 1 s to a ring 3 m round the spot of the cast, each keeping its side, spread at least 40° apart, facing the middle (the game's own warp, `PlaceJinGame.h` PlaceNow, the one Genjutsu's swap uses) |
| Bound | Each plays the game's own Blocked reaction (the parry pose); 0.35 s later the mod takes his whole pose and writes it back every pose job (a statue), and pins him to his spot every camera update. His hits on the onryō do nothing (the damage step's harm guard, `JinBuffsGame.h` SetHarmGuard). The game's head turn comes after the mod's write, so his head and eyes should still follow (to check) |
| One strike (2026-12-16 12:20) | The owner: "don't let enemies block it - it reads as confusing. Just make it a one-hit kill." A bound enemy never guards (his guard window, `enemy_guards.txt`'s ai, his weapon in the way: refused in RealHit) or dodges (`EnemyDodge.cpp`), and any damaging hit of the onryō's (blade, tanto, kunai, arrow, bash) kills him in the game's damage function (`HitLog.cpp` -> `KanashibariGame.cpp` OnDamage); a boss takes two (the first halves him). A bound enemy's hit on the onryō does nothing, his arrows too (the damage function: by the hit's attacker, or an arrow loosed along his pull to the ring). The old frontal parry: `parry yes` |
| In the sky, 10 times bigger (2026-12-16 16:00) | The owner: "Kanashibari effects should be in the sky, and the small dome should be like 10 times bigger." The crows circle 50 to 150 m out round 40 m up (25 to 60 m), the leaves fall from 30 m through a 120 m disc, the smoke drifts as wisps 21 to 42 m up (only the wisps at the bound's feet stay on the ground), and the look's red fog wall (VOLFOG_SCATTERING's add) is 10 times thinner, so it is no longer a small dome. Far sprites are drawn larger (scale^0.6). Live words in kanashibari.txt: `kana_radius_scale` (1 to 30, 10), `kana_sky_height` (5 to 200 m, 30), `kana_crow_height` (5 to 200 m, 40); `kana_leaves` now up to 96 (64) |
| Frozen in time (2026-12-16 12:48) | The owner: "archers can still attack - they're not frozen in time." The statue's pose write held how they looked, not what they did. Now, once the parry pose is taken (0.35 s after the bind: the game's Blocked reaction has cut whatever attack he was in, an archer's draw too), the game's own time dilation per character (the one its hit-stop uses; `MushinGame.h` HoldTime) holds his own time at x0.01 (`kana_frozen_time`): his animation, moves and attacks all but stop. Held again every second (each lapses after 2 s by itself), taken away when he is let go or killed |
| Archers | An archer who shot at the onryō in the 6 s before the cast is bound even when the census does not have him (`ArrowDeflect.cpp` RecentLaunches: where each arrow at the onryō was loosed). In the 12:12 session a bound BanditArcher pulled from 13 m loosed an arrow 1.2 s into the realm that hit for 45 (75 -> 30): the harm guard only knew melee attackers then |
| Ki per kill | Each bound enemy killed costs 1 Ki (`ki.txt` `cost kanashibari`). When Ki reaches 0 the realm closes (5 kills from a full bar, more with the kills' own Ki), and the living are let go with the game's Stun reaction |
| Ibuki | Fills Ki inside the realm: it stays open longer |
| It closes | The sign again, Ki at 0, every bound enemy dead or gone, the onryō down, a cutscene, a menu, a load, or the onryō 30 m from the middle |
| The look | The blended environment (as `legends_world.txt`'s red, after Genjutsu's black sky): a dark red sky and sun, red haze thickened (the wall of fog), colours drained, weather particles ash grey. In over 1 s, out over 1.5 s, at once for a cutscene, a menu or a load |
| The realm (2026-12-16) | Over that, in each eye after frame generation (`render/RealmMath.h`, `render/Realm.cpp`, `shaders/realm.hlsl`): the world goes dark toward a red-black (55%, a red-grey grade, darker where the ink bleeds in at the edges; 11:45 the owner: "too black, maybe just make the SUN black instead", it was 92% black), the sun (or the moon) becomes a black disc with a thin red corona (an eclipse, over the sky only), and the bound enemies stay, pushed to glowing red (each marked by capsules round his joints, cut to his own pixels by the game's depth); the onryō's own hands and blade are dimmed, not inked; red crows circle 5 to 15 m out, red leaves fall through the ring, red smoke drifts at the bound's feet and the edges. In over 200 ms, out over 400 ms (the crows scatter), at once for a load; a killed enemy's red fades over 0.7 s. Held over made frames as the other overlays; also in the window for recordings (`window_sparks.txt`) |

`kanashibari.txt` (shipped empty, the defaults): `reach <m>`, `ring <m>`, `pull <s>`, `most <n>` (16),
`leave <m>`, `pose <s>`, `freeze no`, `parry no`, `sky none`, `sky strength <0..1>`, `off`; and (2026-12-16)
`kana_targets engaged|near`, `kana_radius <m>` (40), `kana_realm on|off`, `kana_realm_dark <0.3..1>` (0.55),
`kana_enemy_red <r> <g> <b>` (1 0.08 0.05), `kana_crows <n>` (24), `kana_leaves <n>` (48), `kana_smoke on|off`.

The crows, leaves and smoke are the mod's own sprites, not the game's effects: the probe for the
game's own effect ids (a crow flock, falling leaves, a smoke column) has not run yet. When it has,
they can be spawned and tinted by the realm's pass instead (`RealmMath.h` Kind is the hook; a low
drone for the realm's sound is the next hook, not made).

**The jutsu's sounds (2026-12-16).** The owner: "Synthesize a jutsu noise so there is audio feedback for
the player." Every jutsu's signs now sound, synthesized at start from sines, noise, filters and envelopes
(`game/JutsuSynth.h`; no recorded audio, nothing of another game's or mod's) and played through XAudio2
inside the game's process (`game/JutsuSound.cpp`), so the game-only recording has them:
- each sign made: an air slice, the swish a fast hand makes (band-passed noise sweeping up to 2.6, 3.2
  and 3.8 kHz and back, 130 to 180 ms, each sign a little higher and longer), panned lightly toward the
  hand that made it (the owner, 11:45: "they should just sound like AIR SLICES"; it was a woodblock, then a
  crystal chime);
- the cast: a breath's whoosh, a low taiko thump and a shimmering bell tail (1 s);
- a broken or wrong chain (the fizzle): a dull, muted click;
- Kanashibari's realm: a sub-bass drone (55 Hz beating against 55.75 Hz) that swells in with the realm
  and fades with it.
Nothing starts while the game is paused, in a menu or a cutscene (the drone goes quiet). The game's own
volume is not read (no field known): `hand_signs.txt` `jutsu_volume <0..1>` (0.6), `jutsu_sounds off`.
Hear them without the headset: `docs/jutsu-sounds/` (written by `jutsu_synth_selftest --write-wavs`).

**Fixes of 2026-12-15 (before its first headset test).**
- *It could not be cast on a tuned install.* `hand_signs.txt` was migrated to the new table only when it
  matched an older shipped table exactly; the owner's had `menutap 0.2`, so it kept seven spells and the
  sign did nothing (`hand signs: no spell chain collides with another (7 spells; ...`). Now a shipped
  table whose spells are as shipped but whose settings were tuned gets today's spells and keeps its
  settings (`HandSigns.h` Migrated; a table with the player's own spells is still left alone).
- *The sign was too hard* (the owner's first headset test, 13:25-13:27): `L+90R-90` was made every
  time (`chain 1 of kanashibari's 4; next: L-90R+90`), but the second sign, both hands rolled 180° to
  `L-90R+90`, never came: the grips let go, the chain fizzled, or Kemuri, Genjutsu or Chi-Homura was made
  on the way. That step is dropped: the sign is now `L+90R-90`, `out`, `in` (three signs). A
  `hand_signs.txt` with the four-sign table (as shipped, or with its settings tuned) is migrated to the
  three-sign one (`HandSigns.h` kBetaNine, Migrated).
- *Still too hard* (the owner's second test, 13:45-13:47, "up/down, out, in but it's not working"):
  - *The stance kept ending* (`the stance ends: a grip let go` ten times a minute). Now one grip let go
    never ends it, and both grips let go end it only after 0.4 s; the triggers let go (a cast or fizzle
    without auto-cast) count only after 0.4 s too; a flicker of the clap while it forms does not start
    its 0.3 s hold again (`HandSigns.h` kLetGoGraceS, kClapGraceS; `hand signs: grips or triggers let
    go: the stance waits 0.4 s`).
  - *The opposite pair.* The owner's "up/down" reached only left +33° and right -72° (with 50° of swing,
    UNCLEAR). Now when both hands tip opposite ways at once, each at least 30°, 95° apart in all, each
    swing under 80°, the pair sign (`L+90R-90` or `L-90R+90`) is taken when a spell goes on with it,
    before either hand's own sign (Kemuri, Ghost Host, Chi-Homura, the guide); while such a pair is on
    its way no one-hand sign is taken. A hand's tip here is its whole fingertip tip forward or back in
    the world (`FingerPitch`: the twist and the swing that goes the same way), or the twist when that
    is bigger (`HandSigns.h` OppositePair, WholeTip; `hand signs: the opposite pair, by the whole
    fingertip tips: ...`). The Spirit Dog's `L-90R+90` is an opposite pair too. Replayed from the log in
    `hand_signs_selftest` (TestOwnerKanashibari).
  - *Out and in* count from 45° to the side (40° before; a right hand at +46° missed `out` at 13:30).
- *The chain is locked on a longer spell.* Between `L+90R-90` and `L-90R+90` (the old second sign) each
  hand swept 180°; a hand that arrives first makes `R-90` or `L+90` for a moment, which was added to the
  chain and spoiled it.
  Once the chain is the start of a longer spell, a sign that goes on with no spell is passed over
  (`HandSigns.h` PassedOver; `hand signs: <sign> passed over ...`). A single sign is never locked: Kemuri
  and the rest cast as before.
- *Never stuck.* The statue's pose writes stop by themselves when the camera update is over 0.5 s old
  (a load screen, a pause), and the first update after 2 s without one, or 0.5 s without the onryō,
  closes the realm and lets everyone go (`Kanashibari.h` PoseFresh, Stale, `Close::Lost`). Death, downs,
  cutscenes, menus and loads closed it before. Mushin does not close it (kills inside pay Ki; Mushin's
  own drain closes it when Ki runs out).
- *Dev lines (with `probe`):* after each sign `hand signs: chain N of <spell>'s M; next: <sign>`, and while
  a tip is wanted, 10 a second, `hand signs tip: want out; left side .. fwd .. match 0..1, right ...; both
  held .. of .. s` (`HandSigns.h` TipScore: 1 at 90° to the side with no forward part).

**Not built yet:** falling ash as particles of its own (only the weather's particles are tinted), the eye
joints aimed by the mod (the game's head turn is relied on), and a ring of fog drawn at the ring itself
(the haze is thickened everywhere).

**Log lines:** `kanashibari: OPENED: the Shura kekkai at ...`, `kanashibari: bound <who>: from ... to ...`,
`guard: swing N at <who> ... (kanashibari: bound, he parries from the front)`, `kanashibari: KILL N in the
realm ...`, `kanashibari: open N s: ... frozen ... pose writes ...` every 10 s, `kanashibari: sky: the Shura
realm's red ...`, `kanashibari: CLOSED (<why>) ...`; refused: `kanashibari: NOT opened: ...`.

### 2.9 Onibi and Tsukumo, the thrown arts (2026-12-17, wave A3 of [JUTSU-TREE.md](JUTSU-TREE.md))

The code: `Onibi.h`, `Tsukumo.h`, `ArtHelp.h` (pure: `onibi_selftest`, `tsukumo_selftest`),
`OnibiGame.cpp`, `TsukumoGame.cpp`, and `ArtFlightGame.cpp` (the flight both share). Not tested in the
headset yet. The words of `onibi.txt` and `tsukumo.txt` (shipped empty, read live) are at the top of the
two headers; the costs are `ki.txt`'s (`cost onibi`, `cost tsukumo`).

- **Onibi.** The fire burns 9 cm out of the open palm that made the last sign, 10 s of the world's time
  (a slow motion does not burn it away). While it is there that hand's grip takes nothing else. Close the
  grip and let go in a throw (2 m/s), or flick the open hand forward (3.2 m/s). A menu, a seal being made
  or a jump of the tracking is no throw.
- **Tsukumo.** One kunai at a time, at the enemy within 15 degrees of the middle of your view, else the
  nearest one who fights you; never with something solid between. A kunai of the ring thins out near a
  hand (32 to 16 cm) and toward the middle of the view (34 to 22 degrees).
- **What it flies on.** The game's own ammo where its template is loaded (fire kunai, fire arrow, fire
  bomb; spirit kunai, plain kunai), else the mod's own: drawn, moved, stopped by walls, and hitting by
  `realhit::SpellHit`. The mod's own hit does not burn and goes through a guard. `carrier own` forces it.

**Log lines:** `arts: the ammo probe: ...`, `onibi: LIT`, `onibi: THROWN by ... on the game's ...` or
`on the MOD'S OWN fire: <why>`, `onibi: ENDED after ...`, `tsukumo: UP`, `tsukumo: kunai 2 of 9 at ...
sent on ...`, `tsukumo: kunai 2 of 9 ... HIT`, `... has something solid between ...: not struck`, and
0.4 s after each hit `<art>: <who>'s health 50.0 -> 33.3 ...: it counted` (or `NO damage`).

### 2.10 Ikazuchi, the lightning (2026-12-17, wave A4 of [JUTSU-TREE.md](JUTSU-TREE.md))

The code: `Ikazuchi.h`, `render/BoltMath.h` (pure: `ikazuchi_selftest`), `IkazuchiGame.cpp`,
`render/Bolt.cpp` with `shaders/bolt.hlsl`. Not tested in the headset yet. The words of `ikazuchi.txt`
(shipped empty, read live) are at the top of `Ikazuchi.h`; the cost is `ki.txt`'s (`cost ikazuchi`).

- **The aim.** After the sign a thin line runs from a hand to the nearest enemy within 30 m and 20 degrees
  of where it points, else to the one you look at. A pull of either trigger, the sign again or 2 s lets the
  bolt fall. Those triggers stay off the game's pad.
- **The strike.** Two strikes' damage through a guard (two hands: twice that) and the game's Stun;
  enemies within 2 m of the struck are stunned too. Bosses and duelists are struck, never stunned. Ki is
  paid once, when a hit was made; with no enemy, a cancel or a failure nothing is paid.
- **The bolt** comes from the sky, or from the hand under a roof. It is made once a stereo pair, so both
  eyes see the same one, and it is held on made frames. It has no depth test: it shows over what is in front.
- **II** (`rank 2`): it jumps to 2 more enemies within 6 m, each for half. **III** is not built (after the beta).

**Log lines:** `ikazuchi: CAST`, `ikazuchi: aim: ... chooses`, `ikazuchi: RELEASED by`, `ikazuchi: STRUCK`,
`ikazuchi: the bolt fell from the sky|the hand on ...; the cost: 2.00 Ki spent`, `ikazuchi: REFUSED`,
`ikazuchi 10 s: ... the bolt drawn in N scene(s)`.

### 2.11 Urami and Sumigakure (2026-12-17, wave A5 of [JUTSU-TREE.md](JUTSU-TREE.md))

The code: `Urami.h`, `Sumigakure.h` (pure: `urami_selftest`, `sumigakure_selftest`), `UramiGame.cpp`,
`SumigakureGame.cpp`. Not tested in the headset yet. The words of `urami.txt` and `sumigakure.txt` (shipped
empty, read live) are at the top of the two headers; without its file each is the old jutsu again
(Chi-Homura's healing fire, Kemuri's smoke alone). The costs are `ki.txt`'s.

- **Urami** is Chi-Homura's fire and toggle, lit by its hand sign alone (the owner, 2026-12-17: "Remove chi
  homura from RT with kantana"; `gesture trigger` in `chi_homura.txt` brings the hold back), with no healing
  and no fire round the body. A blade's cut that
  does damage marks the enemy (a small fire on the chest, bigger with the second
  mark); the third (the second with two hands) bursts: one strike more, the game's Stun (no boss or duelist)
  and 0.1 Ki. While it is lit every enemy falls one strike sooner. No Ki for a burst: it goes out.
  - The burst's extra strike is given as RealHit makes the cut (`StrikeFloor`, `GrudgeCut`), so that the kill,
    the finisher and the cut limbs are judged with it; the damage step (`HitLog.cpp`) counts the mark. Kicks,
    fists, arrows, kunai, the echoes of Ghost Host and the game's own finishers mark nothing.
  - II (Tatari) and III (Onryō-giri) are the skill tree's, or `rank` in the file.
- **Sumigakure** sets off the game's smoke bomb (Kemuri's), then for 8 s (12 with two hands) the enemies'
  meters for you fill at x0.05 past 2 m (`SneakNotice.h SuppressNoticeUntil`). A strike, another art or a
  sprint ends it. In the ink the tanto's assassination is armed standing too.
  - The look is the Shura realm's painter (`render/Realm.cpp`): the view's edges, the hands and the blade as
    ink (`shaders/realm.hlsl` `extra.z`; only with the game's depth), black wisps round the feet. One scene a
    pair, held on made frames as the realm is. While the realm is open it is drawn instead.
  - II is the skill tree's, or `rank` in the file; III (Sumi-uchi) is not built.

**Log lines:** `Urami: LIT x1.0: ...`, `Urami: <who> marked 1 of 3`, `hits to kill: <who>: Urami's burst: the
strike ...`, `Urami: BURST on <who>`, `Urami: the burst on <who>: paid 0.10 Ki; STUNNED`, `Urami: OUT: ...`;
`Sumigakure: 1 of 1 of the game's smoke bombs set off ...`, `Sumigakure: the ink for 8.0 s ...`, `Sumigakure:
the ink drawn in the eyes ...`, `sneak: noticing x0.05 (... Sumigakure's ink)`, `Sumigakure: the ink lifts after
... (<why>)`.

### 2.12 Gofu and Hitodama (2026-12-17, wave A2 of [JUTSU-TREE.md](JUTSU-TREE.md))

The code: `jutsu/Gofu.h`, `jutsu/Hitodama.h` (pure: `gofu_selftest`, `hitodama_selftest`), `jutsu/GofuGame.cpp`,
`jutsu/HitodamaGame.cpp`, `render/Paper.cpp` with `shaders/paper.hlsl`. Not tested in the headset yet. The words
of `gofu.txt` and `hitodama.txt` (shipped empty, read live) are at the top of the two headers; without its file
an art is not cast.

- **Gofu:** 3 paper talismans (two hands 5) for 20 s; each takes one blow that lands, a heavy one burns two.
  It answers the game's damage step before Genjutsu's swap. II (Kaeshi) staggers the striker; III is not built.
- **Hitodama:** a quarter of your most health over 1.5 s (two hands 37%); refused at full health. II (Shiryō)
  +8% for each enemy slain near you in the last 30 s, III (Nagori) 1% a second for 15 s after.

**Log lines:** `gofu: UP: 3 talismans ...`, `gofu: ABSORBED a blow of ...`, `gofu: the ward FADES`, `hitodama:
CAST: 25% ...`, `hitodama: healed ... -> ...`, `hitodama: REFUSED: full health`.

## 3. Ghost Host clones as real fighters on Jin's side

What exists [repo, GhostClones.cpp, untested live]: on the cast, one clone per ghosted enemy (at
most 6, 15 m), made as a roster member (MoreEnemies MakeClone), turned when it appears (faction
Japanese written to +0x3670, hero relationship Buddy through the game's setter +0x69F4B0), led to
its anchor in front of its enemy (RoomMove Lead), and asked one of its own attacks at that enemy on
each echoed swing (ability ask +0x873320, reason 123, a kind-0 person target spec +0x87E490). Freed
by ReleaseClone, the take-out that crashed bout 241.

What is needed, in order:

1. **Spawn through the SpawnSystem** (feat/spawn-system; this branch does not touch spawn code).
   `spawnsys::Spawn(Request{caller = Caller::Clones, faction = Mongol (the donor's), roster,
   entry})`; the Clones caller's policy is event-driven (counted against the cap, never refused
   by it). Keep the returned member per ghost; read `TakeNotes(Caller::Clones)` for appeared /
   died / never; `IsOurs` / `Record` for its person. At the spell's end, `spawnsys::Release(member,
   "ghost host")` (defeat through the game's own +0x9455A0, never freed): this replaces
   ReleaseClone and removes bout 241's crash path. A **`Faction::Ally`** (or `Clone`) value in the
   registry would let the census, the death feed and the Oni logic skip the clones: one enum value
   for the spawn-system owner to add.
2. **The side.** (Corrected 2026-12-28, [FOLLOWERS.md](FOLLOWERS.md) "Where a follower can be copied from": the clones of
   bout 384 were judged in the image they were turned in, from the game's kept answer, so nothing below about the team id
   was ever shown; by the code, different team ids mean no relation at all, and within one team the faction decides.)
   Faction 0 and Buddy make the relationship table call the clone allied to Jin at its
   next rebuild [static]. The open risk is the **team id**: a clone made in a Mongol roster shares
   that roster's team (`[[+0x3E90]+0x28]+0x24C`), and same-team pairs are decided by +0x9553A0, which
   may keep the clone friendly to the Mongols. Mitigations, in order: (a) donors from an ally
   roster near Jin when there is one (samurai, archetype 13); (b) the roster override at `+0xF0+0x70`
   (faction) and `+0xF0+0x68` (relationship) are shared roster data, so the SpawnSystem's own
   copied entry (the Oni path already copies an entry to change its kind) could carry a copied
   member-data block with its own team id and faction: a request for the spawn-system owner, not
   done here; (c) the log line a second after the turn (`RELATIONSHIP_TOWARDS` to Jin and to its
   enemy) decides: a clone still hostile to Jin is released at once.
3. **Damage both ways.** Jin's blade already treats clones as allies (RealHit's ally check,
   `IsClone`). Whether a Mongol's hit lands on a clone, and a clone's on a Mongol, is the team
   component `[person+0xB8]` byte +4 [repo, Sides.h]; who writes it is not known. Probe: the
   clone's byte and its enemy's, logged with the relationship answer.
4. **Its AI target.** No AI target setter was found [static]. The clone's own AI picks whoever its
   relationships make hostile; the attack ask carries an explicit target spec each swing, so on
   every swing the clone attacks its own enemy. Between swings, RoomMove's lead keeps it at its
   anchor in front of that enemy, which is where its AI's nearest hostile is. Good enough for the
   beta; a real target setter stays research.
5. **Attack on each sword swing** (the owner's design): built (`ghostclones::Swing`, each echoed
   swing of 700 cm/s or more). Keys: `attack <hex>`, else the learned keys per archetype (the logs
   show them being learned: archetypes 31, 41, 51, 52, 64), else any row of its weapon that hits.
6. **Looks (nice to have):** a ghost tint via the Legends looks path (LEGENDS-LOOKS.md) or a psys
   on each clone (`drainaura`), later.

Headset checks, in order: the clone appears (SpawnSystem note "appeared"); its relationship to Jin
is allied and to its enemy hostile; it moves to its anchor; an asked attack plays; a Mongol hits it
and it hits back; Release removes it without a crash; frame rate with 6.

## 4. Build plan for the beta (Fri 2026-12-18)

| Day | Step | Done when | Risk |
|---|---|---|---|
| Wed 12-09 | This branch: noSign log, `menutap`; the suggested hand_signs.txt | the owner makes one sign in the headset and Ghost Host casts | the owner's grip slips when tipping: try `hold 0.2`; widen `tolerance`'s range |
| Thu 12-10 | Feedback: stance hum, half-step tick, refusal buzz (HeadTracking only) | felt in the headset | none (haptics only) |
| Thu 12-10 | `Jutsu.h` (pure): costs, cooldowns, refusals, `jutsu.txt`; CastSpell goes through it; selftest | selftest | low |
| Fri 12-11 | Kemuri: `kemuri` effect on SmokeAtPoint's path (via the existing Kage-Kubi call) | smoke at Jin's feet, enemies lose him | SmokeAtPoint is itself untested live; fallback: the quick-fire tool + RB as Kage-Kubi's old way |
| Fri 12-11 | Chi-Homura from a sign: `chihomura::CastFromSign()` | the drain runs from the sign | the psys show only if fix/chi-homura-fx-2 finds them |
| Mon 12-14 | Ghost Host clones on the SpawnSystem (after feat/spawn-system merges): Spawn/Release/TakeNotes; request `Faction::Ally` | clones appear and leave without a crash | the team id keeps them friendly with Mongols (section 3.2); fallback: the invisible echo, which works without clones |
| Tue 12-15 | Hachiman's Fury A (Mushin dash chain); `hachiman probe` for B | 3 cuts on 3 enemies for 3 Resolve | Mushin's dive at a moving target; chained asks while one plays |
| Wed 12-16 | Spirit Dog (stretch), only if the clones are solid | a dog fights at Jin's side | no dog roster near; drop it from the beta |
| Thu 12-17 | Test sheet pass of all spells, control clips, defaults: `hand_signs.txt` shipped on with the 5 spells | every spell cast in one bout | — |

Cross-branch: feat/spawn-system owns spawning (clones use its API only); feat/settings-reader may
take over the `.txt` reading (jutsu.txt should use it once merged); feat/debug-panel could show the
stance, the hands' angles and the cooldowns.

## 5. Clean room and sources

Facts about other games come from public pages only, cited below; no code, assets or data of
theirs. The game's own facts come from our static reading of the pinned exe and its packages,
recorded in the research notes named above.

- Fextralife, Ghost of Tsushima wiki: [Samurai](https://ghostoftsushima.wiki.fextralife.com/Samurai),
  [Hunter](https://ghostoftsushima.wiki.fextralife.com/Hunter),
  [Assassin](https://ghostoftsushima.wiki.fextralife.com/Assassin),
  [Ronin](https://ghostoftsushima.wiki.fextralife.com/Ronin).
- PlayStation Blog, [7 essential gameplay tips for Ghost of Tsushima: Legends](https://blog.playstation.com/2020/10/16/7-essential-gameplay-tips-for-ghost-of-tsushima-legends-out-today/).
- The Wizards (Carbon Studio): [Unreal Engine developer interview](https://www.unrealengine.com/developer-interviews/how-the-wizards-perfected-the-art-of-throwing-fireballs),
  [UploadVR review](https://uploadvr.com/the-wizards-review/),
  [Skarred Ghost review](https://skarredghost.com/2017/08/03/wizards-review-entertaining-vr-spellcaster-game-early-access/).
