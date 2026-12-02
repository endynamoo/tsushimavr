# Combat and game design (VR-first)

This is not "Ghost of Tsushima with a VR camera". The premise is that **you are the
swordsman**: your hands hold the blade, your feet hold the ground, and the fight is
decided by where the steel is. The original game supplies the world, the story, the
enemies and the animation language; we supply the body, the contact model, and a
redesigned set of styles that make sense when the player is standing in the fight.

Numbers below are **starting points for playtesting**, not final values.

## 1. Design pillars

1. **The blade is the interface.** No attack button. Every cut is a motion; every
   defence is a position. If the game can be won by mashing a trigger, the design failed.
2. **Readable lethality.** Enemies telegraph like fencers, not like hit-stun sponges.
   In first person, an attack you cannot read is not difficulty — it is unfairness.
3. **Body honesty.** Reach, stance, height and footing matter. No teleport-dodges, no
   magnetised parries, no attacks that rotate the character 180° for you.
4. **The world reacts physically.** Sparks, blade bind, hitstop, haptics, recoil.
   Feedback is the reward loop.
5. **Comfort is a feature, not a mode.** Every physical mechanic has a seated/short-arm
   variant that preserves the decision, not the sweat.

## 2. The physical model

### 2.1 Tracing

- Controllers sampled at 120 Hz; weapon transform derived from the grip pose and the
  weapon's local offset (hilt in the hand, not the controller centre).
- Katana represented as a swept capsule: segment hilt→tip, radius 2.5 cm, plus a
  thinner "edge" test for parry alignment.
- Sweep substeps: at 120 Hz, subdivide each frame's motion so a fast cut cannot tunnel
  through a guard. Max 8 substeps per frame.
- Enemy weapons: segment(s) from skeleton bone transforms, updated at the game's
  animation rate; interpolate between animation frames for the physics test.

### 2.2 Swing classification

| Input pattern | Class | Game attack |
|---|---|---|
| Horizontal arc, wrist leads, tip travels > 1.2 m | **Cut (horizontal)** | light slash, wide |
| Diagonal down/up, shoulder drives | **Cut (diagonal)** | light/heavy diagonal |
| Overhead, both hands, high windup | **Overhead** | heavy overhead (guard break) |
| Forward thrust, low arc, high linear speed | **Thrust** | pierce (armour/shield) |
| Short, fast, low-amplitude | **Flick** | ignored below threshold (anti-wiggle) |
| Grip + pull toward body | **Draw/sheath** | equip/unequip |

Thresholds (initial): swing registered when tip speed > 2.5 m/s and arc length > 0.4 m;
thrust when forward speed > 1.8 m/s with arc < 0.2 m; cooldown 180 ms per attack; one
intent per swing edge.

### 2.3 Contact and arbitration

Contact is evaluated every physics tick between our blade capsule and enemy weapon
capsules (and optionally enemy body capsules for hit confirmation).

| Situation | Rule | Outcome |
|---|---|---|
| Blade meets incoming blade, low relative speed, angle < 60° | **Block** | stamina −15, spark, haptic "thud", push-back 10 cm |
| Blade meets incoming blade with opposing motion, angle < 35°, inside window | **Parry** | window 120 ms (Stone 160), enemy stagger, riposte opening, haptic "ring" |
| Blade strikes the incoming blade off-line (lateral impulse) | **Intercept** | enemy blade deflected aside, 300 ms riposte window, heavy spark |
| Blade meets nothing; enemy blade reaches body | **Hit** | game damage plays; no veto |
| Blade behind the body / angle > 100° | **No guard** | cannot block; the guard volume does not extend behind |
| Two-hand grip released during a heavy | **Weak guard** | block costs ×1.5, no parry |

Hitstop: 40 ms clash, 70 ms perfect parry, 25 ms normal hit; time-scale dip rather than
a hard freeze feels better in VR.

### 2.4 Stamina / resolve

- Guard has a stamina pool (reuse the game's resolve where possible).
- Block: −15; perfect parry: +20; intercept: +10; guard break at 0 → stagger 900 ms.
- Regeneration: 8/s after 1.2 s without contact; Stone +25 % regen.
- Heavy attacks drain 25 on block; a guard break is the punish window.

### 2.5 Dodge

- **Physical dodge**: a real step/lean of > 25 cm within 250 ms, tracked from the HMD
  or feet; grants 300 ms i-frames and a short slow-mo (optional).
- **Stick dodge**: allowed for seated play; 200 ms i-frames (shorter).
- Direction matters: dodging *into* the arc is punished; dodging away from the blade
  line is rewarded with a counter window.
- No auto-rotation: the player's body faces where it faces.

## 3. Styles (the four stances, rebuilt)

The original stances counter enemy types. In VR they become **physical styles** with
different weight, arcs, guards and perks. Switching is a deliberate act — blade pose +
grip button, or a quick radial — not a menu.

| Style | Weapon idea | Physical identity | Counters | Signature mechanic | Perks (examples) |
|---|---|---|---|---|---|
| **Stone** | Katana, one hand or two | Balanced, fast recovery, precise | Swordsmen | **Blade Catch**: parry window 160 ms; perfect parry opens a 700 ms riposte | Riposte damage +25 %; parry refunds 25 stamina; counter-cut after block |
| **Water** | Katana, flowing | Wide, continuous arcs, shield work | Shields, armour | **Shield Split**: charged thrust pierces shields; consecutive blocks build Flow (3 stacks → free heavy) | Flow decays slower; thrust reach +15 %; block cost −20 % |
| **Wind** | Long blade / spear-like reach | Distance control, sweeps, vaults | Spears, groups | **Long Arc**: reach +40 %, sweep hits up to 3 enemies; backstep attack | Enemies at > 2 m take +20 %; vault over low obstacles; sweep stagger |
| **Moon** | Two-handed heavy grip | Slow, enormous, guard-breaking | Brutes, crowds | **Earthbreaker**: overhead creates a shockwave; heavy swings stagger all in arc | Two-hand required; +30 % stagger; armour ignore on heavy; slow walk |
| **Ghost** (tools) | Unarmed / throwables | Stealth, misdirection | Any, from behind | Physical kunai, smoke, grapple; silent takedown by hand | Throwing accuracy, smoke radius, grapple speed |

Design rules:

- Each style must be **readable from the hands**: the guard pose, the blade angle and
  the idle animation differ enough that the player knows the style without a HUD icon.
- Each style must have one **defensive** and one **offensive** verb that only it does.
- No style may be strictly best: Stone wins duels, Water breaks shields, Wind controls
  space, Moon breaks crowds, Ghost avoids fights.
- Unlock pacing follows the story: Stone from the start; Water after the first shield
  encounter; Wind after the spear duel; Moon after the brute; Ghost tools throughout.

### 3.1 Style switching

- Hold grip + rotate the blade to a named pose (up = Wind, down = Moon, left = Water,
  right = Stone); a subtle haptic tick and a sheath-sound confirm.
- Alternative: radial on the off-hand stick for accessibility.
- Switching mid-swing is not allowed; switching during a block costs 100 ms.

## 4. The bow

- **Nock**: off-hand reaches to the quiver (shoulder/hip anchor) and grips an arrow;
  optional auto-nock for comfort. Arrow visible in hand.
- **Draw**: bow hand forward, string hand to anchor near the cheek/jaw; draw length
  0.30–0.80 m maps to power on a curve `power = 0.35 + 0.65 * ((d-0.30)/0.50)^1.4`.
- **Aim**: bow's orientation defines the shot; no crosshair. The arrow shaft is the
  sight. Optional laser only in tutorial.
- **Release**: string snap haptic, arrow leaves at 45–80 m/s scaled by power, gravity
  and wind drift applied; headshot zones.
- **Focus**: drawing past 0.65 m and holding > 400 ms triggers the game's focus slow-mo
  (comfort: max 3 s, vignette).
- **Fatigue**: no real fatigue; a soft "hold breath" meter limits infinite aim.
- **Damage**: use the game's arrow damage where possible; our arrow applies the hit to
  the bone it strikes. If the game's projectile must be used, override spawn direction
  and speed at the muzzle/aim hook.

### As built for the alpha (`vr_bow.txt`, `VrBow.h`)

The game's own bow, arrows and damage. The left trigger raises the bow (the game's LT).
The right trigger near the left hand (20 cm) nocks, pulling past 28 cm holds RT (the
game's draw), 60 cm is full, and letting go of the trigger lets go of RT (the shot). The
arrow is the line from the right hand through the left, and the arrow is launched along
it.

**What bout 17 (2026-12-02) showed.** The draw worked: nocked at 14 cm, RT down at 29 cm,
full at 61 cm, loosed after 4.1 s. The right stick did turn the game's camera onto the
line (from 91 degrees off to 0.6 in 2.2 s, at 38 degrees a second for a full stick), and
the game turned Jin's upper body with it. But the arrow went to the game's crosshair, the
middle of the view that the mod gives the game, which follows the head: the game aims its
arrows along that view, not along its camera. And the bow showed where the game's own left
hand was, although joint 639, which the bow hangs on while it is out (type 10 in Jin's
things, on joint 5 on his back when put away), was kept 9 cm from his drawn left hand as
the game had it.

**What bout 19 showed.** Turning the view's pose between images never ran: the image is
shown on another thread than the one that poses the camera, so it is gone. The stick did
bring the game's camera onto the line, and is the likely cause of the view shaking while
drawn. The bow's object sat on joint 639, and 639 was 25 to 68 cm from the left hand:
the sword's code (`PlaceSword`, `PullItems`) put 639 where the scabbard is, since 639 is
also where the game puts the scabbard during a draw.

**Since then.** While the bow is out (type 10 on joint 639, read on each pose), the
sword's code leaves 639 (the bow) and 637 (the arrow in the right hand) alone, and
`HoldProps` keeps both in the hands as the game holds them. The arrow is aimed where the
game launches it, as the Cyberpunk 2077 VR port aims its bullets at the one place the shot's
ray is made: the launch `+0x873070` reads the main view's final pose (`+0x140` forward,
`+0x170` place) to turn the new arrow, then asks the aim (`+0x8726F0`) for its velocity.
The mod gives the turn the bow's line from the arrow itself (`+0x873209`), and the velocity
the bow's line at the game's speed (`+0x873335`). Only Jin's arrows, within 0.4 s of a
drawn image. The stick is off unless the mode is 2 or 3.

Steps for the next test:

1. `vr_bow.txt` empty (mode 1), or tick "VR archery" on the launcher's Combat tab. Expect
   `bow: the arrow's launch hooked (+0x873209, +0x873335)` once, and
   `bow: vr_bow.txt ON: mode 1 (arrows launched along the hands yes, stick on the game
   camera no), ... bow in the left hand yes; launch hooks in`.
2. **The bow in the hand.** Raise the bow (LT) and move the left hand around: the bow should
   stay in it. Draw: the arrow should be in the right hand. `bow: object ... on joint 639:
   ... 639 is N cm from the hand (the game holds it about 9)` twice a second: N should now
   be about 9, not 25 to 68. The sword should still be on the hip, and come back to the
   hand as before when the bow is put away and the sword drawn.
3. **The aim.** Face a clear mark 15 to 30 m away. Look at the mark, point the bow about 30
   degrees to its right, draw, hold a second, shoot. Then point the bow at the mark while
   looking 30 degrees away, and shoot. Then high and low. Note where each arrow lands.
   - Each shot: `bow: ARROW ... launched along the hands: H/P, the game's aim H/P (N deg
     apart), S cm/s, turned yes/no; from (...), D cm from the bow hand; aim kind K, target
     T, point (...); ...`. N is how far the game would have sent it from where the bow
     points; D how far from the bow hand the game started it.
   - If no `ARROW` line comes after a shot: look for `bow: an arrow ... was launched while
     the bow is drawn, not seen as Jin's` (the shooter test is wrong: send the log), or
     for nothing at all (the launch is not this function for the player's bow: send the
     log).
4. **The view.** Say whether it still shakes while drawing (it should not, with the stick
   off). Then write `2` in `vr_bow.txt` (the stick as well), draw again, and say whether
   Jin's upper body follows the aim and whether the view shakes.
5. Report where the arrows landed, where the bow and arrow were, and how the view behaved,
   with the log and a clip.

Reading it: arrows where the bow points confirm the aim. Arrows that leave along the bow
and then bend toward the crosshair would mean that the game steers them in flight toward
its target (the `target` and `point` of the `ARROW` line): that is the next place to change.
Arrows that start well away from the bow (D above 30 cm) would mean that the game launches
them from its own hand: the line is still right, only the start is off. The game's own
crosshair is drawn in the middle of the image, where the head looks, so it can be ignored.

## 5. Ghost tools and traversal

- **Kunai**: physical throw; arc and spin; sticks where it lands.
- **Smoke bomb**: throw to ground; radius from impact; wind affects drift.
- **Grappling hook**: aim and throw with the off-hand; reel with a pull gesture; the
  game's grapple state is triggered natively.
- **Climb**: hand-over-hand on ledges; grip strength acts as a stamina bar for long
  climbs (optional).
- **Horse**: seated mode; reins in the off-hand; lean to steer; comfort-first.
- **Photo mode**: a 2D panel or a free camera in VR — decide after G1; it is a great
  body-validation tool either way.

## 6. Enemies and encounters

- **Attack tokens**: at most two enemies may attack within a 3 s window; others circle
  and feint. Prevents unreadable surround spam in first person.
- **Telegraph contract**: every reactable attack has ≥ 600 ms windup, a distinct guard
  pose, a blade-line the player can see, and an audio cue. Unblockable attacks are
  marked by a red glint + unique sound, never by an unreadable instant hit.
- **Enemy archetypes** (per style counter): swordsman (Stone), shield (Water), spearman
  (Wind), brute (Moon), archer (dodge/cover), assassin (Ghost).
- **Reactions**: stagger, guard break, disarm (intercept), knockdown (Moon heavy).
  Reaction choice follows the physical outcome, not a random roll.
- **Crowd readability**: enemies announce themselves (voice line, footstep, shadow);
  the player gets a directional audio/haptic cue for off-screen attacks.
- **Difficulty**: scales windup speed, feint frequency, token count and damage; never
  scales the player's ability to parry by removing information.

## 7. HUD and feedback

- Health: breathing, blood vignette, controller of the wounded side; a small diegetic
  indicator when resting.
- Resolve/stamina: haptic pulse and blade-hand shake; optional wrist band.
- Style: hand pose + blade tint (subtle); no floating icon by default.
- Compass/wind: the game's guiding wind is already diegetic; use it. Wrist compass
  optional.
- Prompts: minimal, on the object; no screen-centre text unless the game requires it.
- Damage numbers: off by default; accessibility option.

## 8. Progression and economy (draft)

- Technique points unlock style verbs (Blade Catch, Shield Split, Long Arc,
  Earthbreaker) and passive perks.
- Charms modify physical parameters (parry window, stamina, draw speed) with visible
  trade-offs, not flat +% stacking.
- Equipment: armour changes protection and weight (weight affects dodge distance and
  block stability); cosmetics remain the game's.
- No crafting grind added; respect the original pacing.

## 9. Comfort and accessibility

- Modes: standing/roomscale, seated, short-arm (elbows bent), one-handed.
- Locomotion: smooth + snap turn (30/45/90), vignette strength, teleport option for
  traversal-only, horizon lock.
- Combat assists: parry window multiplier, guard volume enlargement, slow-mo on
  incoming (accessibility, not default), auto-nock, one-hand bow.
- Height/reach calibration persisted; recenter on demand; "pause VR" panic button.
- Subtitles in the theater panel, sized for VR.

## 10. Playtest metrics (what we measure)

- Parry success rate per enemy type (target 35–60 % for average players, 80 %+ expert).
- Phantom hits per 10 duels (target 0).
- Time-to-first-blood in the tutorial (target < 2 min).
- Swing-to-attack latency (target < 80 ms perceived).
- Session length without discomfort (target 45 min).
- Frame time p95 in duels (target < 13.8 ms at 72 Hz).
- Motion-controller fatigue after 10 min (survey).

## 11. Open design questions

1. Do we keep the original **third-person camera** as an optional "cinematic" mode, or
   commit fully to first person?
2. How much of the original **stance-counter** design survives when the player's
   physical style is the counter? (Proposal: styles counter by *mechanic*, not by
   enemy type; enemy type still rewards the matching style.)
3. **Dismemberment/limbs**: off by default for rating consistency, or on?
4. **Horse combat**: full physical archery from horseback is a stretch goal.
5. **Legends mode**: co-op is out of scope; do not promise it.
6. **Difficulty of the original**: the game becomes easier when you can actually block;
   rebalance enemy aggression upward.
7. **Death**: first-person death is intense; use a fade and a "kneel" transition.
8. **Save compatibility**: mod must not corrupt saves; test flat↔VR save round-trips.
