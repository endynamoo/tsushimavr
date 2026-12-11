# Arm-swing sprint

> **Status (2026-12-10):** ✅ arm-swing walk, run and sprint confirmed in the headset (README). 🟡 The faster step past a sprint (up to 3x his run) and the dash are built and on, not confirmed yet.

The owner, 2026-12-09: "Do a clean-room design doc on how Blade and Sorcery does its sprint
mechanic, and let's adapt it for our game. That way we can free the left stick a little bit: if
the player wants to sprint, they just move their arms in a sprinting motion, and the faster they
do it, the faster Jin moves. They can go a little faster than the default sprint, to encourage
people to move their arms."

Switch: `arm_sprint.txt` (on with no file). Code: `src/game/ArmSprint.h` (pure logic, tested by
`arm_sprint_selftest`), `src/xr/HeadTracking.cpp` `PlayArmSprint` (the pad), `src/game/RoomMove.cpp`
`ArmSprintStep` (the step past the sprint). Status (2026-12-10): the boost of 3.6 (x2.5 firm, x3 all-out, of his run when the game's sprint
is not read; the dash burst) is built and selftested, **not headset-tested**. Before: headset-tested by the owner at the old 1.25x
cap (2026-12-09, "works"); the 2x arm-speed mapping (3.3) is built and selftested, **not
headset-tested**.

The owner, 2026-12-09, after that test: "When you use your arms you should sprint even faster
than Jin's sprint. Arms really fast = much faster. It's in line with how fast your arms are
moving - not additive, a threshold thing."

## 1. Clean room

Everything in section 2 comes from public pages: forum posts, store and mod descriptions, a
README's prose, press articles and papers. No Blade & Sorcery (or other game or mod) code, asset
or binary was opened, decompiled or copied. Facts and ideas only; the code here is our own.

## 2. What is public

### 2.1 Blade & Sorcery (WarpFrog)

- **Trigger: stick plus arms, no button.** A WarpFrog developer ("The Baron") answered a player who
  could not run: "You still need to push the thumbstick when you move as well as swing your arms
  to run." ([Steam discussion, 2019-2020](https://steamcommunity.com/app/629730/discussions/1/1813171008055961799);
  the answer marked there before it: "swing your arms, like you were running ... while pressing
  the walk button".)
- **Small motions count.** The same developer: "You can even just wriggle your wrists and it will
  work", i.e. it is not a full-swing gesture recogniser; small, quick hand motion is enough.
  Marching-style arms ("move your arms like you're marching") gave the poster only a slow walk.
- **No calibration step.** "calibration is automatic, yeah" (same thread).
- **Direction is the stick's.** Every description has the stick steering and the arms adding
  speed. An H3VR mod that imitates it says so directly: arm swings set speed, the stick sets the
  way, and "It's similar to movement in Blade & Sorcery"
  ([TwinStick Arm Sprint on Thunderstore](https://thunderstore.io/c/h3vr/p/ODekaK/TwinStickArmSprint/)).
- **Speed scales with the swing.** Fan descriptions and imitations agree the harder the arms
  move, the faster the run (the Vivecraft "VR Swing Sprint" mod, "inspired by ... Blade and
  Sorcery": a dynamic sprint "from a 15% boost up to a 60% boost at an all-out sprint" when its
  server part is present, a flat 30% vanilla sprint otherwise —
  [Modrinth](https://modrinth.com/project/jAEjiIKx)). The exact B&S curve is not public.
- **Players mod it, which tells us the defaults.** A B&S Nexus mod offers "9 different ways of
  sprinting", one of which ("defaultPlus", as its listing is indexed by search) runs "by swinging
  arms in opposing directions", plus a button sprint and double-tap forward
  ([Nexus Mods 4657](https://www.nexusmods.com/bladeandsorcery/mods/4657/), page refuses
  automated fetches; described from the search index). That the opposite-phase requirement is a
  *mod's* option suggests the base game does not insist on it (consistent with "wriggle your
  wrists").
- Not found publicly: the base game's thresholds, smoothing, whether one hand alone counts, and
  the top speed. We do not guess them; our own numbers follow in section 3.

### 2.2 Other arm-swing designs

- **ArmSwinger** (Electric Night Owl, Unity, 2016). From its README's prose: hold a button
  (grip by default) on one or both controllers and swing; a *curve* maps controller speed to
  travel speed ("Controller Speed For Max Speed", "Max Speed"); separate coefficients for one
  hand and both; **direction from the controllers**, so "You can move your headset freely while
  walking without affecting your direction"; smoothing of controller speed over a small cache
  ("Lowest", "Average", "Average Minus Highest") trading jitter against lag; moving and stopping
  inertia; wall and slope guards with rewind
  ([fork's README](https://github.com/Keron320/ArmSwinger),
  [UploadVR, 2016-08-02](https://uploadvr.com/armswinger-locomotion-system-vr/): "swinging your
  arms and pointing your controllers in the direction you'd like to go"; testers reported no
  nausea).
- **TwinStick Arm Sprint** (H3VR mod): arms give speed whichever way they swing ("It doesn't
  matter which way you swing them"), the stick gives the way, a top speed setting caps it
  ([Thunderstore](https://thunderstore.io/c/h3vr/p/ODekaK/TwinStickArmSprint/)).
- **VR Swing Sprint** (Vivecraft): a running motion of the arms replaces "autosprint" (full
  forward push); speed scales with arm speed, +15% to +60% over walking
  ([Modrinth](https://modrinth.com/project/jAEjiIKx)).
- **Research.** Arm swinging has been compared with walking in place, treadmills and joysticks:
  Wilson's thesis (Rhodes College, 2016) builds on a Myo-armband arm-swinging study where arm
  swinging beat a joystick and kept spatial orientation close to real walking
  ([Rhodes College](https://dlynx.rhodes.edu/entities/publication/01b2792e-eed4-46f4-b6f2-843f369f9c53));
  Calandra et al., "Arm Swinging vs Treadmill" (Eurographics 2018 short paper) and its 2019
  follow-up kept arm swinging as the reference technique
  ([EG digital library](https://diglib.eg.org/handle/10.2312/egs20181043),
  [Politecnico di Torino](https://iris.polito.it/handle/11583/2701552)). The common thread:
  arm swinging gives a body cue for self-motion, which helps comfort.

### 2.3 What we take

| Idea | From | Ours |
|---|---|---|
| Arms add speed, no button | B&S | yes: no button; the game's sprint click is pressed for the player |
| Stick still steers | B&S, TwinStick | yes when pushed; also arms alone (the owner: free the stick) |
| Speed by arm speed, curve to a cap | ArmSwinger, VR Swing Sprint | effort 0..1 -> walk, run, sprint, then the arms set the speed up to 2x sprint |
| Smoothing vs lag | ArmSwinger | eased energy (0.3 s) and phase (0.45 s); ease in 0.35 s, out 0.25 s |
| Head free to look around | ArmSwinger | the head's yaw sets "ahead" only when the stick is idle; `direction hands` for ArmSwinger's way |
| Opposite-phase arms | B&S mods | required: our arms also swing swords (section 3.4) |

## 3. Our design

### 3.1 How Jin's sprint works today

The game sprints on **L3** (the left stick's click) while moving; the reins' gallop uses the
same click (bout 134). In VR, L3 is the left stick click, which the mod sends through its pad:
ViGEm's virtual pad or, with `vr_input.txt direct` / no ViGEmBus, straight into the game's own pad
object (`PadInject.h`, the OpenXR-only path). The arm sprint writes its press into the same
`GamepadState` the controllers fill, after the player's own L3 was read (so the draw's thumb
slide-up and Mushin's kick, which read the *player's* L3, never see it). That works on both
backends; no new game call is needed. A direct call into the walk/run skill's sprint state would
avoid the click (the skill's sub-mode at +0x60 is logged by `MushinLoco.h` but not understood yet):
noted for the OpenXR-only plan, not done.

The game's speeds (cm/s) are read from his walk/run skill (`MushinLoco.h` Snapshot: run +0x8C,
walk +0x90, sprint +0x94); `mushinloco::WantGait` now reads them outside Mushin's focus too while
the arm sprint runs.

### 3.2 Detection (`ArmSprint.h` Detector, every headset frame)

1. Each hand's position **relative to the head** (so walking in the room, a head bob or a turn
   moves hand and head together and cancels), its velocity, and that velocity along the **pump
   axis**: forward + up in the head's yaw, over sqrt 2. A running arm pumps forward-up and
   back-down.
2. **Energy**: the mean of both hands' |pump speed|, eased over 0.3 s, times `sensitivity`. For a
   sinusoidal swing of amplitude A at f Hz it is 4 A f: a jog's arms (0.15 m, 1 Hz) ~0.6 m/s, a
   hard sprint's (0.25-0.3 m, 2-2.6 Hz) 2-3 m/s. Starts over 0.45, ends under 0.32 (hysteresis).
3. **Opposite phase**: the eased correlation -L*R / mean(L^2, R^2), in -1..1. Running arms ~+1, one
   hand alone ~0, two hands cutting together ~-1. Starts over 0.45, stays over 0.25.
4. **Both hands**: the quieter hand's eased RMS at least 0.3 of the louder one's.
5. **Cadence**: the difference L - R crossing a +/-0.18 m/s band (divided by `sensitivity`); each
   half cycle between 0.11 s (faster is a tremor) and 1 / (2 x `min_cadence`) s (0.8 Hz default:
   0.625 s). Three good half cycles in a row start it (~0.6-1.3 s at 1-2.6 Hz in the selftest);
   no crossing for 1.25 x the longest half cycle ends it.

### 3.3 Speed (`Map`)

Effort = (energy - 0.45) / (2.2 - 0.45), clamped 0..1, eased in over 0.35 s and out over 0.25 s.

| Effort | Stick the arms give | Game | Step |
|---|---|---|---|
| 0 (just on) | 0.45 | walk | x1 |
| 0 .. 0.3 | 0.45 -> 1.0 | walk -> run | x1 |
| >= 0.3 (off under 0.2) | 1.0 | sprint (one L3 click) | x1 |
| 0.3 .. 1.0 | 1.0 | sprint | ground speed x1 -> x`max` (2) the game's sprint |

Past the sprint's threshold (effort 0.3, arms ~0.98 m/s) the arms **set** Jin's ground speed
(`SprintMultiple`, the owner's "in line with how fast your arms are moving - not additive, a
threshold thing"): x the game's sprint = 1 + (`max` - 1) x u^`curve`, u = (effort - 0.3) / 0.7.
Effort is linear in the arms' speed, so the default `curve 1` is linear in it too:

| Arms (m/s, x sensitivity) | 0.98 | 1.28 | 1.59 | 1.89 | 2.2+ |
|---|---|---|---|---|---|
| Ground speed, x the game's sprint (max 2, curve 1) | 1.0 | 1.25 | 1.5 | 1.75 | 2.0 |

Below the threshold nothing changes (the stick's walk and run, then the game's own sprint). Not
additive: the move hook scales his step by the speed wanted (x the sprint speed read from his
walk/run skill) over the speed the game moves him at (judged over 0.1 s), so a sprint still
speeding up or slowed by a slope is made up to the arms' speed, not given a bonus on top. The
step's scale is at most 3.5. Smoothing: the arms' energy over 0.3 s, the effort in 0.35 s / out
0.25 s, the step's scale over 0.3 s; it drops back as the arms slow.

The step past the sprint is made in Jin's move hook (`RoomMove.cpp`, as Mushin's speed is): his
X/Y step scaled, eased in over 0.3 s, **only** when every move solve since the last update
was his walk/run's and none fell (`movesolve::TakeWalkGround`), on foot, no pair, no finisher, no
dash, not in Mushin's focus (Mushin has its own x2 speed: never both), and only once he really
moves at >= 80% of the game's sprint speed (so a run is never stretched into a fake sprint, and
a jump, vault, dodge or roll is the game's alone). Out at once on any of those.

The L3 click (`Clicker`): once as the sprint is asked; again only if Jin then moves for 1.5 s in
a row slower than 80% of the sprint but faster than half the run (a jump or a stop let the
sprint go). Not while standing. When the arms stop, the stick the arms gave fades out over
~0.25 s and Jin stops as at a let-go stick.

### 3.6 The boost, 2026-12-10 (supersedes the multiples in 3.3)

The owner, 2026-12-10: "I just tried to swing my arms to sprint, and it looks like it wasn't
triggering, or if it was, the effect wasn't coming through. Same speed as the sprint speed. I'm
envisioning that you should be able to go 2.5 times faster, up to 3 times faster if you swing your
arms, but you have to swing them pretty fast to get up to that 3. Just to make it more like fun,
if you want to do a quick manual dash, you can sprint your arms real quick, and it'll keep you
active."

**Why nothing happened.** The swings were detected (`armsprint: arms; ... effort 0.44 (most 0.58)
-> stick 1.00 (sent), sprint asked, x1.20 ... clicks 29; run 599 / sprint 0 cm/s, Jin 599 cm/s`),
but every step was left as the game's (`step x1.64 asked: 0 updates scaled ..., 101 no gait
speeds; 599 -> 599 cm/s (sprint 0 cm/s)`). Three causes:
1. The multiple was of the game's **sprint** speed, read from the walk/run skill (+0x94). Those
   slots read as the live gait's speed, one at a time (`run 599 / sprint 0` running, `run 0 /
   sprint 425`, `run 193 / sprint 193` walking), so the sprint was never known and the step's
   `NoGait` gate stopped everything.
2. The step was only stretched once Jin moved at 80% of that sprint; the game never sprinted, so
   his run (599 cm/s) never qualified.
3. With the player's own stick pushed fully, `Merge` reported "not moved", so the multiple and the
   L3 ask flickered off and on (`69 of 72 frames pushed the stick ... clicks 29`), and each flicker
   clicked L3 again, so a toggling click never held the game's sprint.

**The base** (`StepBase`): the game's sprint when read **and** at least 1.05 x the run read; else
the run read (>= 300 cm/s); else his own ground speed (taken while his steps are the game's, held
while stretched, so it cannot run away); else 599 cm/s (his full-stick run, measured 2026-12-10).
It is never unknown; the move hook logs which base it uses each time it changes (`armsprint: the
multiple is of his run, 599 cm/s ...`). The step is stretched from his run up (>= 60% of the run).

**The curve** (`SprintMultiple`, defaults `max 3`, `curve 1.6`, the live file's own words):

| Effort | 0.3 | 0.425 | 0.55 (firm) | 0.7 | 0.8 | 0.9 | 1.0 |
|---|---|---|---|---|---|---|---|
| Arms (m/s x sensitivity) | 0.98 | 1.19 | 1.41 | 1.68 | 1.85 | 2.03 | 2.2 |
| x the base | 1.0 | 1.75 | 2.5 | 2.59 | 2.70 | 2.83 | 3.0 |

At 599 cm/s: x2.5 is 1500 cm/s, x3 is 1800 cm/s. The owner's swings on 2026-12-10 read effort
0.44-0.61 ordinary, 0.75-0.96 hard (sensitivity 1 and 1.3).

**The dash** (`Boost`): the multiple follows what the arms' speed asks now (not the eased effort),
rising with a 0.12 s time constant, falling with 0.5 s while the arms still run. When the arms stop
it runs down linearly to x1 over 1 s, and while it is above x1.05 the stick stays pushed, so a
short burst of fast swings is a dash that carries on for about a second (`armsprint: dash burst:
x2.43 as the arms stopped ...`). A hard gate (riding, Mushin, a menu, the fists, the bow, a blade
in a fight, a strike, tracking lost) ends it at once. The step's own ease is 0.15 s (was 0.3).

**The game's sprint** (L3): asked once per run of the arms; a new click only after the ask was gone
for 0.6 s (`kRewantAfter`). The stretch no longer depends on it. Untested: whether the game's
on-foot sprint starts from that click at all (no on-foot speed over ~604 cm/s was seen in the
2026-12-10 log with 29 clicks).

### 3.4 Direction (`Merge`) and the left stick

- **Stick pushed** (past 0.2): its way is kept; the arms only ever *raise* its push (a light push
  plus running arms is a sprint that way; a full push is never lowered). In every mode.
- **Stick idle**, `direction head` (**the default**): straight ahead. The game moves Jin relative
  to the view, and the view is the head (measured 2026-11-29), so "ahead" is where the player
  looks: the most predictable choice, and it frees the stick as the owner asked. Looking around
  while sprinting turns him, as the stick does today.
- `direction hands`: the swing's own way (the principal axis of L - R's horizontal motion in the
  head's yaw, within 60 degrees): ArmSwinger's "look around while walking". Noisier (a sword hand
  pumps differently), so not the default.
- `direction stick`: B&S's own rule: the arms only add to a pushed stick, never move him alone.

### 3.5 False positives and comfort

Held off whatever the arms do (the detector's gates, each named in the log):
- **Riding** (the reins' own mushing/gallop gesture is theirs) and **climbing**: not on foot.
- **Mushin's focus**: its own speed and slowed world.
- **Menus, cutscenes, no gameplay, a tutorial's freeze, the stick held as the D-pad**.
- **The fist stance**: a one-two punch *is* opposite phase.
- **The bow held**: drawing is a two-hand pull.
- **A blade in hand in a fight**: sword work there is never running arms. Out of a fight, running
  with the katana out still works (the pump test and the strike guard below).
- **A strike**: any hand faster than 4.5 m/s with a blade in hand holds it off for 0.6 s.
- **One-hand swings** fail the balance test; **two-hand cuts** fail the phase test; **walking in
  the room** cancels against the head; **idle hands / tracking noise** stay under the energy
  floor; a hand tracking jump (> 12 m/s) skips the frame; a hand not tracked ends it.

Comfort: the speed eases in and out (no step changes); a light buzz in both hands as the sprint
starts tells the player the arms took over. The comfort vignette (`comfort_vignette.txt`) still
follows only the player's own stick, read before the arms add theirs: a follow-up if players who
use the vignette want it on arm sprints too. Fast running is the strongest vection cue;
the cap is 2x by default (1 to 3 in the file); `max 1.25` is the first headset-tested feel.

## 4. The switch: `arm_sprint.txt`

No file or an empty file: **on** with the defaults. Words (lines or one line, any case):

| Word | Default | Range | |
|---|---|---|---|
| `on` / `off` / `probe` | on | | `probe` runs the detector and logs; nothing reaches the pad or Jin |
| `max <x>` | 3 | 1 - 3 | Jin's ground speed at full effort, x the base (3.6); firm swings get 1 + 0.75 x (max - 1) |
| `curve <x>` | 1.6 | 0.5 - 3 | the last stretch, firm swings -> `max`: 1 in line, 2 the top end later, 0.5 sooner |
| `min_cadence <hz>` | 0.8 | 0.4 - 2.5 | the slowest arm cycle (forward + back) that counts |
| `sensitivity <x>` | 1 | 0.25 - 4 | scales the arms' measured speed (and the cadence band) |
| `direction head\|stick\|hands` | head | | the way when the stick is idle (3.4) |

The launcher's Movement tab: On / Only with the stick pushed / Probe / Off. The uninstall script
removes the file.

## 5. Log lines (`armsprint:`)

- At start and when the file changes: the words as read.
- Each start and end: `the arms run: START` / `END: <gate>` with energy, phase, balance,
  cadence, effort, the stick sent, the game's run/sprint speeds and Jin's speed.
- Once a second while the arms move (always in `probe`): the gate, energy, phase, balance,
  cadence, way, effort -> stick, sprint asked, stretch, frames that pushed the stick or held
  L3, clicks, speeds, and a count of each gate's frames.
- From the move hook, once a second while the arms sprint (from the threshold up), the mapping:
  `arms <m/s> -> x<multiple> the sprint = <cm/s> wanted (sprint <cm/s>); ground <cm/s> (the
  game's <cm/s>)`, the second's means.
- From the move hook, once a second while a stretch is asked: updates scaled, why the rest were
  left (not sprinting yet, not his walk/run, a game move, pair, dash, Mushin, not on foot, no gait
  speeds), and his speed before -> after.

## 6. How the owner tests it

1. Launch from TsushimaVR.exe (Movement tab: Arm-swing sprint = On, the default). On foot, out of
   a fight, sword sheathed: stand still, stick untouched, pump both arms like running, gently.
   Jin should walk, then run as the arms speed up, then sprint (a light buzz), then go faster
   still the faster the arms pump, up to twice his sprint at all-out arms. Stop the arms: he slows and stops within ~1 s.
2. Push the stick lightly to the side and pump: he sprints that way.
3. False positives, each should **not** move him: one-hand sword swings (out of a fight, katana
   drawn), two-hand cuts, the fist stance's punches, drawing the bow, in a fight with the katana
   out, on the horse (the reins' gestures stay theirs), climbing, in Mushin, in the VR menu.
4. If something is off, set `probe` and repeat 1 and 3: the log's `armsprint:` lines say which
   test failed (energy, phase, balance, cadence, a gate) and the numbers to tune.
5. Check in the log: `run %.0f / sprint %.0f cm/s` is not 0 (the speeds are read outside Mushin);
   the move hook's `updates scaled` rises only while sprinting.

Open questions for the headset: whether the game ends its sprint when the arms stop while the
player's own stick is still pushed (today the game decides, as with a pad sprint); whether the
0.45 walk push really walks; how a sprint's L3 interacts with a crouch (the game stands him up,
as on a pad).
