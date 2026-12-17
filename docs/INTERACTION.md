# The interaction system: research and design (2026-12-10)

> **Status (2026-12-10):** 🟡 built and on, being tested (README: the right trigger, or walking in, mounts the horse and takes loot, doors and prompts). Squeezes: 🟡.

The owner, 13:30 today, in the headset: "It's still a bit too difficult to get on the horse. I
don't know what I should be doing. I know I can probably hit right trigger to interact ... I want
the VR functionality to start being the focus. So let's just make it so whenever you walk up to a
trigger zone, and let's overtune it right now, and then we'll undertune it ... whenever I get
close enough to the horse, or if I go through an interaction like a door, or if I need to pick up
an item, or if I need to go through like a trapdoor, or if I need to talk to somebody, those are
all right trigger ... decouple that code and make an interaction class that all of these
mechanics can pull from. And the interaction class will hold the code for the range, the
threshold, and when to press the trigger."

Branch `feat/interaction-class` (from `test/combined-2026-12-10`, 59897539). Code:
`src/game/Interaction.h` (was `AutoInteract.h`, which is now a one-line alias),
`src/xr/HeadTracking.cpp` `PlayAutoInteract`, `src/game/DirectAsk.h` (the mount ask),
`src/game/HandInteractGame.cpp` (the prompts' scene). Tests: `interaction_selftest` (new, 73
checks), `auto_interact_selftest` (81, on the measured tune), `direct_ask_selftest`.
Marks: **[log]** today's or yesterday's game log, **[static]** the code or the pinned exe,
**[guess]**. Nothing here has run in the headset yet.

## 1. Why the horse mount failed today [log]

Every auto-mount press from 13:24 to 13:28 (`tsushimavr.log`), with whether Jin was riding 1.5 s
later and the game's fight flag from the `pace:` line before it:

| when | feet fwd / left / up (cm) | the horse | fight flag (of ~117 updates) | got on |
|---|---|---|---|---|
| 13:24:25.759 | 76 / 88 / -207 | **197 cm/s** | 126 | **yes** |
| 13:24:30 to 13:24:36 (3 presses) | -37..-85 / -96..-140 / -188 | 0 | 118 to 126 | no |
| 13:26:26 to 13:26:35 (7 presses) | -9..-80 / -85..-114 / -185..-192 | 0 | 116 to 143 | no |
| 13:28:06 to 13:28:22 (14 presses) | -73..61 / -116..115 / -143..-194 | 0 | 82 to 96 | no |
| 13:28:31.872 | -98 / 84 / -165 | **240 cm/s** | 87 | **yes** |
| yesterday 19:11:36.868 (.4.log) | 30 / 143 / -192 | 0 | **0** | yes |
| yesterday 19:11:52.413 | -24 / -94 / -192 | 0 | **0** | yes |

What this rules out [log]:

- **Not the zone.** Every refused press was 85 to 140 cm beside the saddle with the feet at the
  usual standing height; yesterday the game took one from 143 cm and one from 94 cm on the same
  (right) side. The game's own reach is larger than our zone (AUTO-INTERACT.md section 2: 1.7 m).
- **Not the side.** Refused on both sides (13:28:20 to 22 were on the left, +80 to +115).
- **Not the wrong horse.** `animal hit: Jin rides 30FA92E4000` at both of today's mounts: the
  "last ridden" horse the zone was measured from is the one he got on.
- **Not the press itself.** The same RT, held 250 ms, got him on at 13:24:25 and 13:28:31.

What all 27 refused presses share: **the game's fight flag was on** (the overrun's enemies spawn
all the time: `enemies: pool ... spawned`, `census: ... INCOMING`) **and the horse was standing**.
The two that worked today had the horse running at him (the whistle); the two that worked
yesterday had no fight. Leading hypothesis **[guess]**: in the game's fight state an on-foot RT is
the combat stance's (the stance hold), so the press never becomes the mount; a horse running in
is mounted another way. Needs a live test (section 6, test 2).

**The game's own mount is an ask [log].** Each mount yesterday follows an ability ask by the
game, 10 to 30 ms before `Jin rides`, on the same carried thing of type 25:

```
19:11:36.877 ability: JIN asks 000000F72E79D0C9 (of 1) on gadget 2344BC49600, reason 117 ...
19:11:36.905 animal hit: Jin rides 2344C990000, his own horse
19:11:52.424 ability: JIN asks 000000F72E79D0C9 (of 1) on gadget 2344BC49600, reason 117 ...
19:11:52.451 animal hit: Jin rides ...
20:21:59.056 ability: JIN asks 000000F72E79D0C9 (of 1) on gadget 422F6836E00, reason 117 ...
20:21:59.066 animal hit: Jin rides 422FE76E000
```

(19:11:09.289 too.) `gadget probe: thing ... type 25` names both gadgets. The same ask at
20:22:24.296, on foot with no horse, came with `hand interact: interact 4229DC8E700: CURRENT ->
approach` in the same millisecond: **000000F72E79D0C9 is the game's interact ask** (RT's, in this
mod's stance), and the mount is one of the things it does. Today's log cannot show whether the
refused presses made the ask: the ability log stops at its 1500-line cap at 13:21:07.

**So the horse now asks the game directly** (DirectAsk.h `Action::Mount`, vr_input.txt
`mount_direct`, on with no file like the other direct asks): 000000F72E79D0C9 on Jin's type-25
thing, reason 117 (the game's own press's) and then 123, on the game's thread (RealHit.cpp
ServeDirectAsks). The game's "no", no answer in 300 ms, or no thing found: RT is pressed as
before. And the horse's tries alternate: odd tries ask, even tries press RT, so a "yes" that did
nothing is still followed by the game's button. Whether the ask is taken in a fight is the live
test.

## 2. What the game offers for each interaction

| owner's word | the game's | detector | do it |
|---|---|---|---|
| the horse | not a CInteract: no prompt turns CURRENT at a mount (AUTO-INTERACT.md section 4) [log] | AutoMount.h around the saddle (CameraProbe MeasureAutoMount) | the mount ask (section 1), RT after |
| a door | CInteract in a CDoor's chain [static] | the CURRENT prompt, `door` | Y (bout 232's path); an open hand's push still opens them (HandInteract.h) |
| pick up an item | CInteract in a CItemContainer's chain (loot, supplies) [static] | the CURRENT prompt, `loot` | Y held for the prompt's HOLD_TIME_REQUIRED (`+0x350`, float s [static, not checked live]) and 0.25 s more |
| a trapdoor / crawl / squeeze / fence gap | CInteract, IS_NAVIGATION `+0x2E4` or a CCrawlspaceExit [static, bout 232 log] | the CURRENT prompt, `squeeze` / `crawl` | Y (bout 232) |
| talk to somebody | **not known yet.** The game's dialogue prompts are most likely CInteracts too (the same prompt UI) [guess] | the CURRENT prompt with a listed icon or text (`talk icon`, `talk text` in auto_interact.txt); until listed, `prompt` | Y |
| anything else the game prompts | CInteract | the CURRENT prompt, `prompt` | Y |

The game's CURRENT interact (state 1 at `+0x5E0`) already is "the one in range, faced": its own
INTERACT_DISTANCE and angle decide it. That is the prompts' zone at its maximum; making the game's
own distance larger needs its field's offset in SInteractData (not found yet: the script field
list around `+0x1FE300`, AUTO-TRAVERSE-RESEARCH section 2). Until then, "the prompts' zone" is the
game's.

## 3. The prompts never reached the scene [log]

No `auto traverse: a prompt:` line, no `interact ... places:` probe line and no `is the CURRENT
one, but its place reads` line exists in any log on disk (11 logs, 2026-12-09 and today), although
`hand_interact.txt` is `probe` and the ring logs prompts turning CURRENT (today 13:29:44, 13:30:06
to 13:30:22; yesterday 20:22:05 to 20:23:53). The scene's loop (HandInteractGame.cpp Measure)
drops an interact before those lines only when its vtable is not the one learned (or 0) or its
state reads off. CInteract's vtable slot 8 is `mov eax, 0xCE; ret` in the pinned exe [static,
checked today], so the class read should not fail; the cause is not known. This branch:

- keeps an interact whose class could not be read by its raw vtable (so the game's CURRENT one
  still reaches the scene), and
- logs, once per object per 5 s, `hand interact: interact X is CURRENT but left out of the scene:
  <why> (class, vtable, learned, the hook's state)`, which names the cause in one bout.

Until a prompt reaches the scene, the right trigger at a prompt passes through to the game as its
own RT (today's behaviour), and only the horse is the interaction's.

## 4. The design

```mermaid
classDiagram
    class Registry {
        +Update(Config, Frame, now, Decision[], TriggerIn) Result
        -Machine machines[kKindCount]
        -TriggerEdge edge
        -latchUntil
        -taking
    }
    class Machine {
        +Update(Rules, Sample, Blockers, now, others, pressed) Decision
        -gate after the opposite action
        -tries, cooldown, rearm, hold
    }
    class Config {
        +Rules rules[kKindCount]
        +talk icons and texts
        +Config(overtuned)
    }
    class Rules {
        on, probe, autoOn, trigger
        radius, speed, facing, face, dwell
        shut, ease, cooldown, rearm, tries
        button, via, holdMs
    }
    class KindInfo {
        kind, key, name, opposite
        prompt
        Rules measured
    }
    class tune {
        <<the overtuned block>>
    }
    class TriggerEdge
    class Sample
    class Decision
    Registry o-- Machine
    Registry o-- TriggerEdge
    Registry ..> Config
    Config o-- Rules
    KindInfo o-- Rules
    tune ..> Config : Overtune()
    Machine ..> Sample
    Machine ..> Decision
    note for Registry "PlayAutoInteract (HeadTracking.cpp) fills each kind's Sample: the horse from AutoMount.h, the prompts from the game's CURRENT CInteract via PromptKind; then performs each Decision: the kind's call (the mount ask, SetState) or its pad button"
```

- **Kinds** (`kKinds`): horse, squeeze, crawl, door, loot, talk, prompt. A new mechanic = one enum
  value, one entry, a detector filling its Sample in PlayAutoInteract.
- **Range** = `Rules::radius` (reach 1 at its edge; the game's own zone for an unplaced prompt);
  **threshold** = the approach (speed, stick, jump, standing facing it, dwell) for walking in, and
  the trigger's 0.6 press / 0.35 let-go for the trigger; **when to press** = the machine: the gate
  after a dismount, cooldown, tries, re-arm, blockers, and the trigger at once in range.
- **Walking in** (`auto`) is the old auto interaction, unchanged except for the numbers.
- **The right trigger** (`trigger`): the Registry finds the kind in range (`TriggerKind`: on,
  trigger on, its target there and `reach <= 1`; the game's own prompt (reach 0) first, then the
  nearest). A press (past 0.6 after under 0.35) with the right grip NOT squeezed goes to that kind
  for up to 0.4 s (the latch, for a kind cooling down). The kind acts at once: no approach, no
  dwell, through the gate after a dismount, past its tries; 0.3 s between two trigger actions.
- **Actions**: `via Pad` holds the kind's button (`holdMs`, or the prompt's own hold time + 0.25 s,
  at most 6 s). `via Call` asks the kind's call on odd tries (horse: the mount ask; prompts:
  SetState(interact, 2)) and presses its button on even ones; a call that cannot be made presses
  the button at once.

### How the right trigger is shared

The player's own right trigger is read in `PollActions` before the fist gate (`ownTrigger[1]`,
after the VR menus' blocks) and handed to PlayAutoInteract, which runs after the sword, bow,
gadgets, horse call, hand interacts and the reins' button.

| situation | the right trigger |
|---|---|
| nothing in range | the game's, as before (`interact: nothing in range: the right trigger is the game's`) |
| a target in range, right hand empty and open (no grip), on foot, in play | **the interaction's**: the kind's action, and RT kept off the game's pad from the press until it is let go (the horse's own RT fallback is put back by the action) |
| in range, but the katana or tanto out or moving, the bow up (LT or its grip), a gadget in hand | the weapon's: `right trigger at it, but a weapon or gadget has the button: the trigger is the game's` |
| the right grip squeezed with it (a fist: grip + trigger) | the punch's (FistGate.h): never an interaction |
| the full fist stance (both hands free fists) | refused (`the fist stance`) |
| riding (prompts), a menu, a cutscene, the horse galloping | refused, the trigger passes |
| a fight (the game's flag or a foe within 15 m) | **not** a blocker for the trigger (the overrun has the flag on almost always, and the press is the player's own choice); walking in still waits it out for the prompts |

Coming into range of a trigger target gives a light tick in the right hand and the log line
`interact: horse IN range 98 cm from the saddle (zone 250): the right trigger gets on` or
`interact: pick up target 30F455A3800 in range (the game's own prompt): the right trigger -> Y`.

## 5. The defaults (OVERTUNED, `Interaction.h` `tune` block)

| | measured (2026-12-09, `kOvertuned = false`) | **now** |
|---|---|---|
| right trigger | (none) | on for every kind; press 0.6, let go 0.35, latch 0.4 s, 0.3 s between |
| horse zone | 150 cm beside (live file: 120), 105 ahead, 180 behind | **250 beside, 175 ahead, 300 behind** (the whole horse and a metre round it) |
| horse approach | 5 cm/s, a jump, or facing it within 45 deg for 0.3 s | 5 cm/s, a jump, or standing in it within 90 deg for 0.2 s |
| horse gate after a dismount | shut 1.5 s, ease 2.5 s | shut 1.0 s, ease 1.5 s (the trigger ignores it) |
| horse tries | 3, 1.5 s apart, RT | 5, 0.5 s apart; the mount ask on odd tries, RT on even |
| prompts' zone when placed | 300 cm, 60 deg | 400 cm, 90 deg (unplaced: the game's own) |
| prompts' approach | 40 cm/s or the stick, 0.2 s | 20 cm/s or the stick, 0.1 s |
| prompts' cooldown, rearm, tries | 3 s, 1 s, 1 | 1.5 s, 0.5 s, 2 |
| walking in does | horse, squeeze, crawl | horse, squeeze, crawl, **loot** |
| loot and the game's Collect prompts (2026-12-16, WALKUP-INTERACTIONS.md 11) | as the prompts | **200 cm** when placed; standing facing it within 60 deg 0.3 s, or walking at it 0.3 s; only under 250 cm/s (`slow`: a run past takes nothing) |
| trigger only | | door, talk, prompt |
| doors | off | on (trigger only) |

**The live `auto_interact.txt` in the game folder still says `horse radius 120`** (and cooldown
0.5, tries 5, face 0.2): the file wins over the tune block, so delete that line (or the file) to
get the 250 cm zone.

## 6. What to test live

1. **The trigger at the horse, no fight.** Clear area, sword away, right hand open: walk to his
   standing horse, squeeze the right trigger anywhere within ~2.5 m of the saddle. Log:
   `interact: horse IN range`, then `interact: horse ACT (right trigger): the game's mount asked
   by key`, then `direct: the horse mount asked by key 000000F72E79D0C9 ... the game TOOK it (no
   RT)` or `NOT taken ...: RT instead`. Did he get on? From how far?
2. **The same in the overrun's fight** (the failure of today): the ask's answer in the fight
   decides section 1's hypothesis. If the ask is taken and he gets on, the fight was the RT's; if
   the game says no, the mount is refused in fights and only the moving horse works.
3. **Walking in**: walk to the horse without pressing: on within 250 cm.
4. **A prompt**: walk to loot, a door, a fence gap, a trapdoor, an NPC who talks. Look for
   `auto traverse: a prompt:` (it names icon, text, hold) or the new `is CURRENT but left out of
   the scene: <why>` line. With a prompt in the scene: `interact: <kind> target ... in range`, then
   the right trigger takes it.
5. **Talk**: send the `a prompt:` line of an NPC's talk prompt; its icon goes in auto_interact.txt
   as `talk icon <n>` (it is a `prompt` kind until then, which the trigger takes all the same).
6. **RT still works for weapons**: the katana out and RT; the bow drawn with RT; a punch (grip +
   trigger): none of these logs `interact: ... ACT (right trigger)`.
