# Our own kills: more deaths than the game's list (research, 2026-12-22)

> **Status (2026-12-22):** 🧪 **stage 1 is wired in and on by default** (`ragdoll.txt` `acts`): a man killed by the
> player's own blade dies one of eight acts. Tested offline (`kill_shape_selftest`). **Not yet seen in the headset.**

The owner, 2026-12-17: perfect parry and perfect dodge kills should vary, "alot of different ones". The beta
shuffles the game's own paired kills ([KATANA-FINISHERS.md](KATANA-FINISHERS.md)). "After beta we have to
research how to make more", with no game-derived file shipped.

Tags: **[code]** read in this repository; **[log]** bouts 400, 401, 403, 405, 406, 407 and 409 (2026-12-18)
unless said; **[test]** `kill_shape_selftest`, offline; **[guess]** not checked.

## The answer

**Let the player's own swing be the kill, and author how the enemy dies.** The corpse is already ours: the
mod's ragdoll writes a dead man's whole pose for as long as he lies there. Today its muscles follow the game's
death clip for under a second. Give them short poses of our own instead, chosen from where and how the blade
met him: he sinks to his knees, folds over the blade, goes over stiff, turns with the cut. The physics does
the falling. This is method (a) with a small piece of (b), and the game's paired kills stay beside it.

Why this one:

1. It is the only method whose hard part is already proven in the headset logs.
2. The player keeps hands, body and view. The game's kills hold them for 1.6 s (median) [log].
3. Nothing in it comes from the game: a few joint angles we typed.
4. It fits every swing, from any side, so it varies without a library.

It does not give a true two-body kill (a grab, a throw, a blade pulled out of him). Those stay the game's.

## 1. What the mod can drive today

### The enemy

| What | Where | Poses him from our data? | For how long | State |
|---|---|---|---|---|
| **The corpse's ragdoll** | `RagdollGame.cpp` `RunJob` (writes at the pose hook `+0xB2E6AC`), `Ragdoll.h`, `RagdollAlive.h` | **Yes, the whole body.** Its drives take any pose (`Ragdoll::SetTargets`); the game's clip is what they are given now | From life state 3 until he is 20 m away or his slot is needed (6 slots) | **[log]** 80 corpses taken, 73 released: 20 s and 636 writes at the middle one, 71 s and 2,874 at the longest. Two failed: one write did not stick, one pose was not sane; both went back to the game with no crash |
| The give at a blow | `BoneGive.h`, `HitReactBodyGame.cpp` | Partly: a push of up to 16 cm on top of the game's animation, by 17 bones found by name | About 0.4 s | [log] writes stick. Good for "I hit him", too small for a death |
| The live ragdoll | `LiveRagdoll.h`, `RagdollGame.cpp` `StartLive` | The upper body, over the game's clip | About 1 s | [log] it ran and handed back. He must end where the game's clip has him, so he cannot fall |
| The game's reactions, on him alone | `EnemyReaction.h`, `EnemyReactionGame.cpp` `OnAsked` | No: the game's own clips (Blocked 9, Break 1, Reversed 10) | The clip | [log] 57 started, 9 refused. Kill (2) is built, off, never tried |
| Stumble, throw, knock-down | `HurtReact.h`, `KnockDownGame.cpp` | No: we choose the direction | The clip | Built |
| Heads and limbs off, gashes, blood | `DismemberGame.cpp`, `DecapFragmentGame.cpp`, `GashGame.cpp`, `BloodGame.cpp` | They change what is drawn, not his pose | For good | In use; they work beside the ragdoll |
| Slicing the body | [MESH-SLICING.md](MESH-SLICING.md) | A second copy of a part, moved | | Built as a probe, untested |
| The head punch | `HeadKnock.h`, `HeadLaunch.h` | Through the rows above | | Built |

**What decides everything is whether he is dead.** A living man's AI, collision and place go on under any
pose we write, so he may only be moved a little and briefly. A downed man (life state 2) counts as living:
the ragdoll once took one, and his body was drawn up to 5 m from where the game had him (`Suffering.h`). At
life state 3 nothing competes for the pose.

### The player, and the world

- **The player's body** (arms, spine, legs, IK) is the mod's whenever no game move runs. During one it is the
  game's; `finishers.txt release` gives it back 0.7 s after the kill lands.
- `BodyBridge.h` is not part of this, despite its name: it swaps the man's and the woman's bodies by a load.
- **Slow motion:** `PerfectSlow.h` slows the world to x0.1 for 1 s while the player keeps full speed. The
  ragdoll runs on the world's clock, so a death slows with it [log].
- **Camera:** nothing is needed. **Sounds:** the game's cues by name (`chihomura::SoundPlayOnce`) and the mod's
  own synthesized ones.

### What the logs say about variety now

- **29 of the 35 deaths by the mod's own hit were the Iai Flash's dash, and 30 of the 35 were thrown at the same
  3.6 m/s** [log]. The dash gives every kill the same blade speed and power, so every one is the same event: he is
  knocked away. The six by a real swing were thrown at 2.7 to 5.4 m/s: more or less of the same.
- 0.5 to 1.5 s after any death his hips were 84 cm from the game's clip at the middle reading, 3.1 m at the most.
- The flash's kills are logged "(the perfect counter)", which misleads: all 32 of those lines are its own
  (17:56:18.785, `Iai: the dash-kill on 5119D306000`). Only **two** true counters came up, both given to the
  game's finishers, and one never landed. So these bouts say little about how counters feel.
- `standoff_attack_1` has **never landed in 4 asks** (14:59:53, 17:20:07, 18:15:29, 19:19:00): he lives. The
  picker puts a kill last only after two misses in one session, so each session pays again. Worth a small fix now.

## 2. The four methods

| | (a) His death shaped from the blow | (b) Keyframed clips of ours | (c) The game's kills, re-timed or halved | (d) Our clips in the game's system |
|---|---|---|---|---|
| **In VR** | Your swing kills; he answers that swing | Better acting, but the same each time; the clip must fit where you stand | A paired kill, slower or faster; or his half alone while you stay free | As a paired kill |
| **Comfort** | Best: view and body untouched | The same, if the player is left out | As now: the body is taken, 0.4 to 3.0 s | As now |
| **Proven** | Writing the corpse, the solver, the blow's data, slow motion | The same writer | Starting a reaction on him alone | Nothing |
| **Not proven** | How it looks on a real body; the first 0.15 s of blending | The same, and feet and ground contact, which clips do not solve | A rate other than 1 (`EnemyReaction.h kSegRate`), a kill's half alone, sync without the pair | The clip format, and making the resource, its states, sync tags and pair rows |
| **Risk** | Low: it goes back to the game's death on any doubt | Low to medium | Medium: the game's objects, and an enemy who may live | High: memory the game owns and trusts |
| **Ships anything of the game's?** | No | No, **if** the rig is our own | No | A clip has to be written for the game's exact skeleton: closest to the line |
| **Effort** [guess] | 1 session to wire, 1 or 2 to tune | 2 to 3 sessions for the tools, then each clip | 1 to 2 sessions of probing for a few variations | Many sessions; may end in nothing |

**(a) in detail.** Public work supports the mix. Zordan and Hodgins drive a simulated body toward motion data and
change its stiffness at an impact so that it reacts to that impact
([Motion Capture-Driven Simulations that Hit and React](https://publications.ri.cmu.edu/motion-capture-driven-simulations-that-hit-and-react));
Zordan and others then blend back into the best next clip, tested on martial arts
([Dynamic Response for Motion Capture Animation, 2005](https://history.siggraph.org/?p=113900)). A dead man needs
no way back, which removes the difficult half. CryEngine's shipped system is the same shape as ours: a list of
death reactions, each valid for some stances and body parts, always ending in a ragdoll
([Hit and Death Reactions](https://cryengine.com/docs/static/engines/cryengine-3/categories/1638401/pages/1933363)).
Respawn pulled a simulated hip toward the animation and dropped to a free ragdoll when it could not follow
([Jedi: Fallen Order](https://gamedeveloper.com/programming/leveraging-physical-animation-to-sell-force-powers-in-i-jedi-fallen-order-i-)).
Falls aimed at a chosen final pose are also current robotics work
([Robot Crash Course, 2025](https://arxiv.org/abs/2511.10635)).

**(b)** is (a) with more keys and less physics, through the same writer. Use Blender if hand-typed keys run out.
**The rule for it:** an armature of our own with the ragdoll's 17 roles, exported as joint angles. The
`hero_*.blend`, `hero_*.glb` and `jin_body*.obj` files in `C:/Apps/_tools` are made from the game's model, so they
must not be the rig, a reference or a source. `tools/blender` is not on this branch (only on `feat/sword-grab`).
Free motion capture is no shortcut yet: summaries of the CMU database's terms disagree, so read them at
[mocap.cs.cmu.edu](https://mocap.cs.cmu.edu/) before using any.

**(c)** makes nothing new, so it cannot answer "how to make more". One piece is worth a probe: his half of a kill,
alone, while the player keeps their hands. `EnemyReaction.h` already starts other reactions that way, and his Kill
reaction (code 2) is one word away (`kage_kill_anim.txt`).

**(d)** is rejected. No document here describes the game's clip format, and all it would add over (b) is the
game's blending.

**Motion matching** ([Clavet, GDC 2016](https://www.gdcvault.com/play/1022985/Motion-Matching-and-The-Road))
searches minutes of recorded motion every frame. We have no such recordings and may not use the game's. It solves
locomotion, not deaths. Not for us.

**Comfort.** Meta's guidance: people feel less discomfort when they can predict camera movement, and
disorientation mostly comes from a sudden large change of view
([Comfort and usability](https://developers.meta.com/horizon/design/locomotion-comfort-usability/)). A paired kill
turns and moves the body for the player. (a) moves nothing of theirs.

## 3. The variety maths

One kill is a stroke (thrust, across from either side, down, up) x a part (head, chest, belly, legs) x front or
behind x his build x his stance at that moment.

| | Kinds a player could name | How it grows |
|---|---|---|
| Today, the mod's own hit | 1: knocked away | It does not |
| Today, the game's list | 38 that need no special situation (`KatanaFinish.h`); 2 more for brutes | It does not |
| **(a)** | **8 acts**, most of them different to the left and to the right [guess: 12 to 15 feel different] | About 15 lines an act |
| (b) | One a clip, two if mirrored | A clip at a time |
| (c) | The same 38 | Speeds only |
| (d) | As (b) | As (b), at far more cost |

Measured on (a) [test], as the mean distance between two deaths' joints at five moments:

- **One blow, repeated from one stance: 1.0 kind today, 3.2 with the acts** (a kind is 30 cm or more from the
  others), over 32 blows. No blow has fewer than two. This is what the player meets: the same swing, a different death.
- One blow played with all 8 acts: 62 cm apart on average, 36 cm for the two most alike. The same act varied by the
  picker (tempo, depth, which hand goes to the wound): 18 cm.
- **Over all 128 different blows the acts add nothing clear:** 66 kinds against 64, and by posture alone 19 against 19
  (at 20 cm 42 against 52). Swings from every direction already scatter a ragdoll. The gain is a different answer to the
  *same* swing and a death that reads as something, not more end poses.
- Limits: "today" here has no game clip (it cannot be run offline), and centimetres are not how it looks.

## 4. What is built

`src/game/KillShape.h` (pure; the solver is unchanged):

- `ReadBlow`: the part, the stroke, the way he is driven, front or behind, from his pose and the blade.
- `kActDefs`: the eight acts. Each has the blows it suits, two or three poses as angles from standing straight, how
  fast each part's strength fades, and its share of the throw, the spin and the push.
- `Picker`: an act that suits, never one of the last two; tempo, depth and hand vary. A brute gets the heavy ones.
- `Player`: starts from however he stood and gives the ragdoll its targets, no joint turning faster than `MostTurn`.
  **His place is never driven, only a fading turn, so an act cannot float him.**
- `Calm`: after the blow no part of him moves faster than 3.5 m/s against his hips.

`RagdollGame.cpp` plays it:

- **Which deaths:** the player's own blade as the killing hit, on a standing man (life 0 to 3): real swings, the Iai
  Flash, and a perfect parry's or dodge's kill when no paired kill of the game's plays.
- **Never:** a paired kill's victim (taken after it, lying), a man already downed, animals, allies, punches.
- **A part cut off by the same blow:** the dismemberment runs just before, so it is known. A head off: his knees or
  stiff, the two that read as a beheading. A leg off: he drops on it, always. An arm off: nothing changes.
- **Any doubt** (no contact, no left and right, the player's place not read): he dies as before, and one line says why.
- The choice is made on the job that starts his ragdoll, under a lock; the camera update writes the line. No
  allocation in the job.

**The Iai Flash's cut is now read.** Its dash-kill took the blade's motion at the flash, when the blade had only just
left the scabbard: all 32 said "the blade not read" [log], and the cut was the dash's own line at a fixed speed. The
swing comes during the dash (bout 403: the flash at 17:56:18.785, the blade at 2,545 cm/s at 17:56:19.010), so the fastest image
until the strike is taken, with the samurai's own motion subtracted (`iai::BetterCut`, `g_tipOwn`). **This also reaches
the wound and the dismemberment**, which now judge the flash by the player's real angle. Its log lines name the flash.

![The eight acts, 0.15 s apart, from a fighting stance](own-kills/acts.png)

*The solver's own output, facing left (`kill_shape_selftest dump <file>`). "Reaches out" is struck from behind.*

| Act | Suits |
|---|---|
| Sinks to his knees, stays a moment, falls forward | anything |
| Folds over the blow | belly, chest; not a downward cut |
| Sits down and lies back | thrust or downward cut |
| Arches back, arms flung | thrust, rising, across |
| Goes over stiff | head or neck |
| Turns with the cut | across, down |
| Reaches out and falls | from behind |
| Drops on the struck leg | legs, belly |

**[test]** 1,274 checks. All 404 pairs of a blow and an act it suits end with him down: none thrown past 1.8 m, none
lifted over 7 cm, none at the solver's 9 m/s cap (2 of 128 with the kick alone). Trembling after 8 s: 31 of 404 (8 %), against
18 of 128 (14 %). Killed in the middle of an attack: nothing drawn moves faster than 9 m/s as the act begins, though a
falling forearm still touches the cap in some of them. On a slope of 15 degrees he goes down and stays, at most 3.1 m from where he stood.
Five at once cost 425 us an image on a busy machine, 9 us of it the acts' own; the rest is the ragdoll as it was.

## 5. The staged plan

### Stage 1: the eight acts on our own kills (built, to be tried)

`ragdoll.txt` words: `acts on|off` (on), and `act kneel|fold|sit|arch|timber|turn|reach|give` to force one.

The log, one line a death: `ragdoll: X dies: sinks to his knees (the Iai Flash's dash-kill: the chest, a cut across,
driven to his left, from the front; tempo x1.02, depth x0.93, hands as made; 5 act(s) suit it); of the blow's throw ...`,
then `the write STICKS`. Or `ragdoll: X dies as before, no act (...): why`.

**In the headset:** force each act once on a plain enemy, then ten normal kills with the word taken out. Three
questions: did he answer your swing? Did any look wrong, and which? Better than being knocked away? **If the kneel does
not look right, tune it before anything else:** it is the slowest and the most exposed.

### Stage 2: the perfect counters

- A share of perfect counters become your own kill instead of the game's (`dodge_counter.txt own_kill 0.5`).
  Compare the two in one bout. The owner asked for animations here, so the game's stay until the headset says otherwise.
- Let the slow motion live through the death's first moments. At x0.1 a one-second act takes ten seconds, so ease
  the world to about x0.35 rather than hold it [guess].
- A sound for each act: the knees, the breath.

### Stage 3: more, and richer

- The blade stays in him while he folds or sits, and he slides off as you pull it out (`BladeBody.h` knows when a blade
  rests in a man). This is the kill only VR can have.
- Acts for a lost head or arm, for a wall behind him, for each class. Blender keys (b) for the best three.
- The probe of (c): his Kill reaction alone.

## 6. With the kill-view work

The view and the body's turn during the game's kills were changed the same day (`KillReturn.h`). The two do not meet: a shaped
death starts no game move, and kill-view keys on the game's move (`KillReturn.h`). Two things to keep so:

- Kill-view must key on the game's move, never on "an enemy just died" or on a perfect counter alone.
- In stage 2 the choice between the game's kill and ours has to be made in `CounterFinisher`, before the view is told
  anything.

Anything it wins for the game's kills stays useful: they remain half of the mix.

## 7. Open

- How any of it looks on a real, armoured body; the skirts and shoulder plates follow the bones rigidly.
- The game's own death clip in the first 0.15 s, which the offline test replaces by his last pose.
- Walls: the ragdoll knows only the ground, so he falls through one, as before. Not testable offline.
- Pose jobs came about 30 a second in these bouts [log]. The acts hold up at 30, 45 and 90 [test].
- Whether the flash's cut is read well: the line `Iai: kill effects: the swing put on him ...` says what it took.

Seen for design only, no detail used:
[Master of the Katana (Zimmerman, GDC)](https://gdcvault.com/play/1027019/Master-of-the-Katana-Melee). More on hit
reactions, Euphoria and Unreal's physical animation: [HIT-REACTIONS.md](HIT-REACTIONS.md) section 3.
