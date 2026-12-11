# Skipping a cutscene (hold A)

> **Status (2026-12-10):** Built, shipped **off** in 0.2 (`cutscene_skip.txt` `off`; README: backlogged, low priority). The 0.2 spirit start replaces most of the story's cutscenes.

The owner (2026-12-04): "We need a way to skip cutscenes, even if the user's never seen them
before. Set a flag or something that will let you skip even the 3D parts that we ping-pong
back and forth through, so it goes straight to the action. Press A (hold it down) for 2
seconds, and you see a little circle that fills in and says 'Skipping cutscene'."

**Status (2026-12-09, 0.2): used in the headset** (the owner's skip runs, bouts 253 to 261:
held A fast-forwards the intro's cutscenes), and **shipped OFF in 0.2**: the mod writes
`cutscene_skip.txt` with `off` (`src/core/ShippedDefaults.h`), because its path into the spirit
start (a skip that ends at the beach ride, [STORY-STAMP.md](STORY-STAMP.md)) needs more testing.
`on` or an empty file turns it back on. The spirit start asks the same fast-forward under its
black (`cutsceneskip::ForceSkip`, no A needed).

First built and tested offline (`cutscene_skip_selftest`, 95 checks). The skip is the game's own fast-forward, not the game's own
skip: see [What the game has](#what-the-game-has) for why. The true skip (a jump to the scene's
end) waits for one live capture of the game's own skip:
[the skip probe](#the-skip-probe-skip_probetxt-2026-12-04) and its
[headset test](#headset-test-the-games-own-skip-caught-skip_probetxt).

Code: the logic in [`src/game/CutsceneSkip.h`](../src/game/CutsceneSkip.h) (header only,
tested), the game side in [`src/game/CutsceneSkipGame.cpp`](../src/game/CutsceneSkipGame.cpp),
the ring in [`src/render/SkipRing.cpp`](../src/render/SkipRing.cpp) and
[`shaders/skip_ring.hlsl`](../shaders/skip_ring.hlsl), its label made by
[`tools/skip_ring_image.py`](../tools/skip_ring_image.py).

## How it works

1. **A cutscene** is any image of the main view from a scripted camera other than the menu's
   (`+0xA38D31`), or a frame of the game's movie player, in the last 0.3 s. That is the same
   test as the POV cutscenes ([CUTSCENE-POV.md](CUTSCENE-POV.md)): the shots in Jin's eyes and
   the ones on the screen (the "ping-pong") are all one cutscene.
2. **Holding A** (the right controller's A) in a cutscene: the game does not get the A while
   it is held. The ring fills over 2 s. At 2 s the skip starts, once; holding on does nothing
   more, and A stays away from the game until it is let go.
   - Let go before 2 s: no skip, and the ring drains in 0.4 s.
   - Let go within 0.3 s (a quick press): the game gets one short A then (`input::PressA`, 120
     ms), so a press the game wants in a cutscene still works, a little late.
   - An A that was already down when the cutscene began (a press in play) is left to the game.
   - The cutscene ends while A is held: no skip, and A stays away from the game until it is
     let go, so a held A does not turn into a jump in play.
   - Outside a cutscene, A is as before.
3. **The skip**: the game's clock runs `speed` (6) times faster until the gameplay camera is
   back. The mod puts one of the clock's time-scale slots that the game never writes (5, else
   3 or 1) at 6 through the game's own function, on the game's thread (the camera hook), and
   back to 1 at the first gameplay image. While it runs:
   - the cutscene stays on the screen (the POV reason `skipping the cutscene (held A)`), dimmed
     to 30%, with the full ring and "Skipping cutscene" over it;
   - the game's sound is muted (Windows' session mute of the game's process), and back at the
     end. Windows remembers an app's mute, so the mod leaves `cutscene_skip_muted.txt` in the
     game folder while it mutes; a start that finds it unmutes the game 20 s in;
   - a scene that begins within 3 s after the skip ended (the next scene of the same
     sequence, after a gameplay image or two) is skipped too;
   - the pause menu (the menu camera) ends it at once, and so does `max` (180 s).
   Every script, animation, mission step and save of the scene still runs, only faster: the
   mission goes on as if the scene had played.
4. **The ring** ([`skip_ring.hlsl`](../shaders/skip_ring.hlsl)): a dark pill with a ring that
   fills clockwise from the top, "Skipping cutscene" and, while A is held, "Hold A" under it.
   - In Jin's eyes: head-locked (it moves with the head), 1.5 m ahead and 0.38 m down (about
     14 degrees under the eyes' line), 0.56 x 0.14 m.
   - On the screen (the game's camera, the floating screen): lower centre of the image.
   - Its own pipeline, made with the other overlays (`no_skip_ring_pipeline.txt` leaves it
     out, as the crash guard does after a driver crash while it is made). Without it, holding
     A still skips.

## Settings: `cutscene_skip.txt`

On with no file, but **0.2 ships the file with `off`** (the mod writes it once into the game
folder, `ShippedDefaults.h`; a file already there is never touched). Read live, twice a
second. A development switch (`DevSwitches()` in `LauncherCore.h`; the uninstaller removes it).

```
off            # A is never held back; no skip
hold 2         # s to hold A (0.5 to 10)
tap 0.3        # s: a press shorter than this still reaches the game (0 to 1, under hold)
speed 6        # the game's clock this many times faster while skipping (1.5 to 16)
max 180        # s: a skip never runs longer (10 to 1200)
chain 3        # s: a scene that begins this soon after a skip is skipped too (0 to 30)
mute 1         # 0 keeps the game's sound while skipping
```

## What the game has

Tags: **[live]** seen in a log or a recording, **[static]** read from the exe (Steam build
v1053.9.1110.1020, copied, with pefile and capstone; the Ghidra project is the older build),
**[guess]** not checked.

### The game's own skip

- **Script messages** `OnRegisterSkippableCutsceneCandidate` and
  `OnUnregisterSkippableCutsceneCandidate` (in the table of script message names at .data
  `+0x17BC090`, next to `OnSkipDuelIntro`, `FCanSuspendForPhotoMode` and
  `OnTeleportToSafeSpot`) [static]. No code reaches either string directly: they are sent by
  name, script to script or script to UI. So a cutscene **registers itself** as one that may
  be skipped, and something (probably the pause menu) offers the skip for it [guess].
- **The cutscene data's fields** `DISABLE_CAN_SKIP_CUTSCENE` and `SKIP_CUTSCENE_WARP_TARGET`
  are registered at `+0x27FBA1` and `+0x27FD18` (a second type at `+0x298524` and
  `+0x29869B`), between `HIDE_NPCS_RULE`, `PREFETCH_TASK`, `KEEP_EXTANT_SUBTITLES`,
  `SNAP_LIGHTING_ON_ENTER` and `DISMOUNT_ACTORS`, `FADE_OUT_START`, `FADE_IN_END`,
  `INTERIOR_LOOKAT_TRANSFORM` [static]. So each cutscene can opt out of being skipped, and
  names where Jin is put when it is skipped: a skip is a **jump** (fade, warp Jin, go on), done
  by the scene's script. Duels have the same: `DISABLE_CAN_SKIP_INTRO` (`+0x28492B`) and
  `OnSkipDuelIntro` [static].
- **The restart flags** (`+0x8320A0`, [RE-NOTES.md](RE-NOTES.md)): `0x100 SkipCutscene` and
  `0x400 DisableSkipMovie` [static]. A restart (a checkpoint load) can be asked to skip its
  cutscene or not to skip its movie.
- **The input layers** (names at .data `+0x17CA4C0`): `Movie` (16) and `CutScene` (17), above
  the gameplay ones and under `PauseMenu` (21) [static]. A cutscene has an input layer of its
  own; what it does with a button was not found.
- **No "seen" or "watched" flag for cutscenes** was found: the strings `Seen`, `HasSeen`,
  `HasSeenAll` and `HasSeenInMap` are in the map's tables [static, low confidence: a seen
  flag may be kept by the scripts].
- **The pause menu in the intro has no skip** [live]: in bouts 132 (10:56:52, video 2:57)
  and 134 (11:15:55, video 0:26) of 2026-12-04, START during the intro's cutscene (`+0xA33664`,
  the Khan's "Outsiders!") opened the pause menu with RESTART FROM LAST CHECKPOINT, SAVE GAME,
  ENTER LEGENDS MODE, EXIT TO TITLE SCREEN and QUIT GAME, and nothing else. The owner has
  played the intro many times, so "seen" did not make it skippable: that scene opts out, or
  the offer is not in this menu [guess].

**(a) The "is skippable" check** is the scene's own: `DISABLE_CAN_SKIP_CUTSCENE` in its data,
and whether its script registers it as a candidate. Both live in the game's scripts, not in
native code that the mod could patch: forcing "skippable" would mean finding where the
compiled scripts read that field (they reach fields by 64-bit name hashes, such as
`0xFCD49820B5B72E57` for `DISABLE_CAN_SKIP_CUTSCENE`, not by code addresses). **Confidence:
medium** that this is the mechanism, **none** that it can be forced from native code today.

**(b) The skip itself** is the scene's script (fade, warp to `SKIP_CUTSCENE_WARP_TARGET`,
end), started through the candidate's registration. Not found as a native function the mod
could call [static]. Calling it without the script that owns the scene would leave the
mission's state half done. **Not used.**

### The cutscene's timeline (skip_seek.txt, a probe)

[static] unless tagged; code in [`SkipSeekProbe.cpp`](../src/game/SkipSeekProbe.cpp).

- **The in-engine cutscene camera is an animated actor's bone.** `+0xA332E0` (the method in
  the vtable at `+0x12281B0` whose SetPose call returns to `+0xA33664`) runs only while the main
  view's `+0x730` is its owner (`rcx - 0x290`). It gets an animated object from `+0xA317A0`
  (`[rbp - 0x10]`, a bone index at `[rbp - 8]`, an FOV bone at `[rbp - 4]`) and makes the camera
  from the bone's matrix. So the timeline is that actor's animation clip; its clock, time and
  length fields are not known yet. High confidence on the camera, none on the clock.
- **The game has very little RTTI**: no CCinematic, CCutscene or Timeline class names. Type
  names in its own tables: `CTandem`, `CTandemPlay`, `CTandemUsable`, `CAnimConversation`,
  `CConversation`, `CSequence`, `CAnimationClip`, `CSpliceHolder`. The skip fields
  (`DISABLE_CAN_SKIP_CUTSCENE`, `SKIP_CUTSCENE_WARP_TARGET`) sit in the conversation step's
  schema, with `CUSTOM_CAMERA`, `FADE_*` and `INTRO_TANDEM_USABLE_FILE`: a story cutscene is
  probably a conversation step that plays a tandem [guess].
- **Audio**: Wwise is linked in and exports `GetSourcePlayPosition` (`+0xF1F410`) and
  `SeekOnEvent` (`+0xF23D80`). Only one place calls them: the game's sound object
  (`+0x5BDCF0`: `+0x6C` a pending seek in s, `+0x68` the position in s, `+0x60` the playing id).
  The positions go to the **subtitles** (`+0x181A820`, `+0xA8CDF0`), which time each line by
  its voice's audio position. No sign yet that the animation waits for the audio: the 2x the
  owner saw is not explained [guess: the scene's script waits for each voice line to end,
  which runs at real speed].
- **No seek, end or finish method was found.** `TrySeekToEnd()` only logs that.

The probe, `skip_seek.txt` in the game folder (dev switch, off with no file): while the
`+0xA33664` camera owns the view, once a second, `skipseek:` lines with the owner, the actor,
the game clock's seconds against real ones, every field of the owner, the actor,
`[owner + 0x38]` and `[[owner + 0x38] + 0x2F8]` (0x800 bytes each) that moved like a clock two
seconds in a row (its rate a real second and a game second), and the subtitles' voice lines
with their audio positions. Read only.
**(c) More on the candidate (2026-12-04)** [static]:
- `DISABLE_CAN_SKIP_CUTSCENE` and `SKIP_CUTSCENE_WARP_TARGET` are fields of the **talk**
  (conversation scene) data, between `FORCE_HERO_DISMOUNT` and `TALK_GAME_MODS`,
  `TALKER_TRANSFORM`; their descriptors are at `+0x18B7848` and `+0x18B78D0` (the second
  type's at `+0x18C02F0`). No code reads either descriptor but the registration itself: the
  scripts read them. Their 64-bit ids (`0xFCD49820B5B72E57`, `0x50DF8B5E77210A37`) are not
  FNV-1/1a, xxh64 or xxh3 of the names: ids, not name hashes.
- The message names (`OnRegisterSkippableCutsceneCandidate` at `+0x17BC090`), the input
  layer names (`+0x17CA4C0`) and `SkipCutscene` (`+0x17BBA88`, between the UI screens
  `MovieText` and `ConfirmationPopup`) sit in big tables of name pointers that no code reaches
  directly (only the enum-to-name functions at `+0x8320A0` and `+0x8322B0`, through
  reflection). No native receiver of the candidate, no "current skippable cutscene" global
  and no native skip call was found.
- `SkipCutscene` next to `ConfirmationPopup` and `BlackScreen` suggests the game's skip is a
  **UI screen**, offered from the pause menu [guess].

`skip_candidate.txt` (a dev switch, read twice a second): a completed hold of A presses
START once (`input::PressStart`, 120 ms) instead of the fast-forward, so the player can pick
the game's own skip in the pause menu if the scene registered one. Not again within 3 s;
without the file nothing changes.

### The skip probe (skip_probe.txt, 2026-12-04)

The owner: "Right now we're fast-forwarding and we need to skip. Don't try to wire it around
fast-forwarding. Just figure out the wire to skip it." Static reading did not find the wire
(below), so the probe catches the game's own skip **live, in one bout**: the player skips a
scene the game's way once, and the log names what the scripts did. Code:
[`SkipProbe.h`](../src/game/SkipProbe.h) (pure, `skip_probe_selftest`, 180 checks) and
[`SkipProbeGame.cpp`](../src/game/SkipProbeGame.cpp). Logging only; nothing is written to the
game. **No TrueSkip yet**: it waits for this capture.

**What it hooks** [static, build v1053.9.1110.1020; each hook byte-checked, its reads under
SEH; none seen in the game yet]:

- **(d) every native a script calls**, by name. The VM's interpreter (`+0x712981`) calls natives
  through two functions, and the compiled script carries the native's function pointer inline:
  `+0x7120E0(vm, op, obj)` reads a dword (the argument count) at `Align8(ip)`, then the function
  at `Align8(that + 4)`; `+0x711EB0(vm, op, obj)` reads a signature pointer at `Align8(ip)`, then
  the function 8 after it (`ip` = `[vm + 0x10]`). A method gets `(obj, args, n)`, a static
  one `([vm + 0x88], args, n)`; the result is written to `args[0]`. Both are mid-hooked at
  their first instruction. **High confidence**: these are the only two `call [r9]` of the VM.
  - Names come from the natives' descriptors in .data, written by the registrar
    `+0xE7070..+0x32ADF1`: `+0` name, `+8` signature (`+0x11A6DB0` + 16 x n), `+0x10` id, `+0x18`
    -1, `+0x20` type, **`+0x28` the function** (0 for a property: `+0x38` is then its offset).
    Checked: `U_RAND` takes two floats and returns one; `TRY_FAST_TRAVEL` is `+0xCEAC60` as
    RE-NOTES.md has it; `FIRE_AMMO` is a property (offset 0x788, no function), so the
    function next to `AIM_AT_TARGET` (it calls the bow's launch `+0x8734E0`) is its own: no
    "shift by one" here. 1805 descriptors with a function were parsed offline; the mod scans
    `+0x1800000..+0x1900000` at runtime for all of them.
  - The ids are not hashes of the names (`CONVERSATION_BLACKBOARD` and `STEP_BLACKBOARD` share
    `0x2C304B5EE3AA21`; `SKIP_TIME` is `0x2CF6F6D27`), so a name cannot be worked out from an id.
  - Natives with SKIP in the name: `SKIP_TIME` (`+0xCE5F40` -> `+0x9ED910`, one float),
    `IS_ABILITY_LISTED_SKIP_UNKNOWN`; and the talk's property accessors
    `DISABLE_CAN_SKIP_CUTSCENE` (`+0xCF1C30`, `+0xCFB170`, -> `+0x8C1990`). No
    `SKIP_CUTSCENE`-like verb exists: the skip is script work, as the probe will show.
- **(a) every message a script sends by name, and every event the game posts to a script**:
  `+0x8441B0(context, id, kind)` finds a member (kind `0x17`) by id along the context's class
  chain (`[ctx + 0x20]` the class, `[ctx + 0x18]` the parent, `+0x843B40` the search) and
  returns `[ctx + 0x78]` + its place, or 0. Inline-hooked (the result and the return address
  are logged). Its callers name the door: `+0x71370A` a script reads a member by name (the
  VM's dynamic send), `+0x7E0858` / `+0x7E0971` / `+0x7E0AB1` the game posts an event
  (`+0x7E0810(component, event, ...)`: the event's id from the rows at `+0x1802B60`, 198 rows
  of `{id, 0, signature}`, row 0x13 = `0xAEC0D3FA174063B5`), `+0x7E06D7` the game asks whether
  a script handles one. **High confidence** it is the only lookup by id; **medium** that the
  candidate's messages go through it (they could be calls linked at load).
- **(b) the UI screens and (c) the input layers: not hooked**, only seen through (a) and (d)
  (natives with MENU, PAUSE, INPUT or SCREEN in the name are logged) and through the main
  view's camera (the menu camera, a scripted camera, the gameplay camera, logged at each
  change). [static] The screen names start at `+0x17BB800` (`OverlayTitleE3` 0): `PauseMenu`
  57, `SimplePauseMenu` 58, `PlaceholderCutscene` 78, `PhotoMode` 79, `MovieText` 80,
  **`SkipCutscene` 81**, `ConfirmationPopup` 82, `BlackScreen` 84 (low confidence that the
  place is the id: no code reads these names, nor the input layers' at `+0x17CA4C0`). The
  whole table at `+0x17BA778` (953 names: screens, messages, ...) is reached by no code. Also
  found: the **cinematic flags** (`+0x82C240` names them): 0x1 HandsOff, **0x2 NoPause**, 0x4
  Letterbox, 0x8 TakeFive, 0x10 HideHud, 0x20 DisableGlints, 0x40 DisableRumble, **0x80
  SimplePauseMenu**: a scene can turn the pause off or ask for the simple pause menu. Where
  they are kept was not found.

**Windows.** The probe opens one window at a time:
- **the pause menu**: from the menu camera until 10 s (`after`) after it is gone: the menu's
  own skip (pick it, a fade, a warp, play) falls in it;
- **a cutscene**: from a scripted camera until 3 s (`tail`) after the gameplay camera is back
  (a skip prompt outside the menu falls in it); its report lists only the NEW ones and those
  first called in its last 8 s (`recent`);
- **the held A** (the mod's fast-forward), when none is open.

In a window every distinct native and lookup is noted once, with its first call and its number
of calls; at the window's end they are logged in the order of their first call. **NEW** marks
one never called before in this start of the game: the skip's own are the NEW ones of the window
where the player picked the game's skip. Outside the windows, natives with SKIP, END, STOP,
FADE, CUTSCENE, CINEMA, MOVIE, WARP, TANDEM, CONVERS, TALK, LETTERBOX, BLACK, SEQUENCE, PAUSE,
MENU, INPUT, SCREEN, CHECKPOINT, RESTART or TELEPORT in the name are logged at their first call.

`skip_probe.txt` (a dev switch in the game folder, off with no file, read twice a second; the
hooks go in the first time it is there and stay idle without it):

```
                 # an empty file: the defaults
words SKIP WARP  # outside a window, log the first call of natives with these words
all              # outside a window, log the first call of every native
after 10         # s a pause-menu window stays open after the menu (0 to 120)
tail 3           # s a cutscene window stays open after the gameplay camera is back (0 to 60)
recent 8         # s: a cutscene window reports what was first called this long before its end
lines 600        # the most lines of one window's report (10 to 5000)
```

Log lines (all `skipprobe:`):
- `skipprobe: hooks: the VM's native calls +0x7120E0 ready, +0x711EB0 ready; the script's member
  lookup +0x8441B0 ready; N native descriptors named (M functions); the event rows read (198)`
  (`NOT (the code differs)` on another build).
- `skipprobe: the main view now: the menu camera (window 3)`, at each change of camera.
- `skipprobe: window 4 opened: the pause menu (a cutscene was playing)`.
- `skipprobe: the held A fired (the mod's fast-forward starts)`.
- `skipprobe: window 4 (the pause menu) closed after 14.2 s (the menu closed): 85 natives and 213
  lookups were called, 12 of them NEW ...`, then one line each:
  - `skipprobe: w4 +3.512 s NEW native WARP_TO_LOBBY +0xCFA340 (count form) x1`
  - `skipprobe: w4 +3.498 s NEW lookup id 0x... kind 0x17 found, from +0x71370A (a script reads
    a member by name), event row 0x13, context 0x... x2`
- `skipprobe: first call (window 0) native TRIGGER_FADE +0xCED1C0 (count form) x1`.
- `skipprobe: N natives and lookups seen in this start (0 not kept: the table is full)`, every
  30 s.

**What comes next.** The NEW lines of the skip's window give the message (its id, the door it
went through and the context it went to) and the natives the scene's script ran (a fade, a warp,
the conversation's end). TrueSkip then sends that message to the current candidate (the
context logged), or calls those natives, from the hold of A before the fast-forward, behind
`skip_true.txt` until it is verified.

### The game's fast-forward (used)

- **`+0x56F440` is SetTimeScaleSlot(clock, slot, scale)** [static, high confidence: read
  whole]. The clock object is `+0x149EDF0` (`+0x149EDF4`, the 1440-a-second clock of
  RE-NOTES.md, is its field +4). The function stores `scale` in the slot (`+0x84 + 4 * slot`,
  28 slots), then for each of the clock's five scales (`+0x30`, `+0x20`, `+0x50`, `+0x10`,
  `+0x40`, over the slots up to 0, 9, 0x18, 0x1A and 0x1B) makes the **product of max(slot,
  1)** times **the least slot under 1**. It ends by calling the slot's callback (`+0xF8 + 8 *
  slot`) if there is one. So every slot over 1 speeds the game up, and slots multiply: the
  engine's own fast-forward. `+0x10` (`+0x149EE00`) is the scale the mod reads as the game's
  ([SlowMotion.h](../src/game/SlowMotion.h): 0.1 after a perfect parry, 0 in a pause).
- **The game's own slots** [static, all 25 calls]: 0 and 2 (a reset), 4, 6 and 7, 8, **9 (the
  pause: `+0x59AC20` sets it to 0)**, 0x10, **0x15 (a script native's time scale:
  `+0x995E80`)**, 0x16, 0x18, 0x19, 0x1A and 0x1B. **1, 3 and 5 are never written**; the slots
  up to 8 are in every scale but `+0x30` (real time). The mod uses 5 (else 3, else 1) after
  checking that it holds exactly 1 and has no callback, and refuses to run if the function's
  first 16 bytes are not the ones above.
- **How far it goes** [static]: a frame's real time is clamped to 1/15 s (`+0x1135544`) before
  the scales multiply it. At 6x and 45 frames a second the game steps about 0.13 s a frame.
- Not known [guess]: whether every part of a cutscene follows this clock (the animation and
  the camera should; the voice lines are Wwise events, so they would start sooner and
  overlap, which is why the sound is muted); whether the physics of cloth and hair stay calm
  at 6x; whether a pre-rendered movie (its own decoder) follows it at all. If a movie does not,
  holding A in a movie only dims it and mutes it.

Signatures for `SetTimeScaleSlot`, `GameClockObject`, `PauseTimeScale` and `ScriptTimeScale`
are in [SIGNATURES.md](SIGNATURES.md).

## Log lines

All start with `skip:`.

- `skip: settings (the defaults): ON ("off" in cutscene_skip.txt turns it off); hold A 2.0 s
  in a cutscene (a press under 0.30 s still reaches the game), then the game's clock x6.0
  until the gameplay camera is back (at most 180 s; a next scene within 3.0 s too), sound
  muted; 0 lines not understood`: at start, and on every change of the file.
- `skip: the game's time-scale slots found (SetTimeScaleSlot +0x56F440, clock +0x149EDF0)`,
  or `skip: NOT available: ...` (another game build: A is left alone).
- `skip: the ring is ready`: the overlay's pipeline.
- `skip: A held in a cutscene (a scripted camera|a pre-rendered movie): hold 2.0 s to skip`.
- `skip: a quick A (0.12 s) in a cutscene: sent to the game` (then `input: A pressed`).
- `skip: let go after 1.2 s of 2.0: no skip` (`(the cutscene ended)` if it did).
- `skip: A held 2.0 s: skipping the cutscene (the game's clock x6.0 until the gameplay camera
  is back)`.
- `skip: using the game's clock slot 5 (scale 1.00 now)`: once, at the first skip.
- `skip: the game's clock slot 5 1.00 -> 6.00 (the game's thread); the game's time scale now
  6.00`, and at the end `6.00 -> 1.00`.
- `skip: the game's sound muted (N of its sessions)`, `skip: the game's sound back (N
  sessions)`.
- `skip: N s in, the game's time scale 6.00 (slot 5 = 6.00)`: once a second while it runs.
- `skip: ended after N s (the gameplay camera is back|the menu camera ...|it ran too long
  ...); skip N of this start`.
- `skip: the next scene began within 3.0 s: skipping it too`.
- With POV cutscenes: `cutscene: N s in: Jin's eyes -> the screen (skipping the cutscene (held
  A))`.

## Headset test (the owner)

Before: deploy with `cutscene_skip.txt` absent (the defaults), `sync_marks.txt` on. Start the
recording, then the game from `TsushimaVR.exe`. Load the save before the intro's cutscene (the
one of bouts 131 to 134), or New Game in a spare slot.

1. **A in play is unchanged.** Before the cutscene, press and hold A as usual (jump, climb,
   interact).
   - Expect: no `skip:` line but the settings; the game does what A does.
2. **A quick A in a cutscene.** In the cutscene, tap A once.
   - Expect: `skip: a quick A (...) in a cutscene: sent to the game`, then `input: A pressed`;
     the ring shows for a moment and drains.
3. **Let go early.** Hold A about 1 s, then let go.
   - Expect: the ring fills half way and drains; `skip: let go after 1.0 s of 2.0: no skip`;
     the cutscene goes on.
4. **The skip.** Hold A for 2 s and keep holding a moment longer.
   - Expect: the ring fills in 2 s with "Skipping cutscene" (in Jin's eyes it is low in front
     of you and moves with your head; on the screen it is at the bottom of the image); then the
     screen dims, the sound goes off, and the scene plays fast on the screen. Log: `skip: A
     held 2.0 s: skipping ...`, `skip: using the game's clock slot 5`, `skip: the game's clock
     slot 5 1.00 -> 6.00 (the game's thread); the game's time scale now 6.00`, `skip: N s in,
     the game's time scale 6.00` once a second, `cutscene: ... -> the screen (skipping the
     cutscene (held A))`.
   - At the end: `skip: the game's clock slot 5 6.00 -> 1.00`, `skip: ended after N s (the
     gameplay camera is back)`, `skip: the game's sound back`, and play at normal speed with
     the sound on. Bout 131's intro cutscene was 133 s: expect about 22 s.
   - Say: did the scene really go faster, or did it wait (for its voice lines, a load)? Did
     anything look broken after it (Jin's place, the horse, the mission's next step, the
     subtitles)? Was the ring easy to see, and was it where you would want it?
5. **No second skip from the same press.** Keep A down after the skip ends, then let go.
   - Expect: no jump in play from that A; no second `skip: A held` line.
6. **The pause during a skip.** Skip again in a later cutscene, and press START while it runs.
   - Expect: `skip: ended after N s (the menu camera ...)`, the pause menu, and on return the
     cutscene at normal speed with sound. Hold A again to skip the rest.
7. **Optional: a movie.** If a pre-rendered movie plays (`patterns: movie player running`), hold
   A in it.
   - Expect: `skip: A held in a cutscene (a pre-rendered movie)`; say whether the movie went
     faster (likely not).
8. **Optional: faster.** `cutscene_skip.txt` with `speed 12`, the same scene: twice as fast?
   Anything broken?

To read the log: `Select-String -Path tsushimavr.log -Pattern 'skip:|cutscene:|input: A'`.

The form: did the ring show and fill (yes or no); was it comfortable where it was; did the
skip work, and how long did it take; anything broken after it (what); did the sound come back;
did any A reach the game when it should not have, or not reach it when it should.

## Headset test: the game's own skip, caught (skip_probe.txt)

One bout, about 10 minutes. The point: skip a scene **the game's way** once, with the probe on.

Before: deploy with an empty `skip_probe.txt` in the game folder, `cutscene_skip.txt` and
`skip_candidate.txt` absent. Start the recording, then the game from `TsushimaVR.exe`.
- Expect at once: `skipprobe: ON (skip_probe.txt) ...`, `skipprobe: settings: 21 words ...`
  and `skipprobe: hooks: ... +0x7120E0 ready, +0x711EB0 ready; ... +0x8441B0 ready; N native
  descriptors named ...; the event rows read (198)`. If any says NOT, stop and send the log.

1. **A scene the game lets you skip.** The intro's scenes offer no skip (bouts 132 and 134).
   Load a save past the intro, in a story mission of Act 1 with a scene ahead, or one where
   "RESTART FROM LAST CHECKPOINT" in the pause menu replays a scene you have seen (a replayed
   scene is the likeliest to be skippable). Play 20 s first (a quiet start for the log).
2. **The control (no skip).** In the scene, press START (the pause menu), look at the menu for
   a skip entry (say aloud what entries it has), and RESUME without skipping. Let the scene go
   on for 15 s.
   - Expect: `skipprobe: window N opened: the pause menu (a cutscene was playing)`, then, about
     10 s after the menu, `skipprobe: window N (the pause menu) closed ...` and its lines.
3. **The game's skip.** Press START again and pick the skip (for example "SKIP CUTSCENE"),
   confirm it if asked. Say "now" at the moment you confirm. Then stand still in play for 15 s.
   - Expect: the scene ends the game's way (a fade, Jin where the scene leaves him); a window
     that closes about 10 s after the menu, with **NEW** lines: those are the skip.
   - If no skip entry is in the menu: press each other button once in the scene (B, X, Y, the
     view button, the touchpad click) and say which one; a skip prompt of the game's own may
     show. Pick it if it does.
4. **Optional: the mod's fast-forward, for comparison.** In a later scene hold A for 2 s.
   - Expect: `skipprobe: the held A fired ...` and a window of its own (if none was open).

Send: `Select-String -Path tsushimavr.log -Pattern 'skipprobe:|skip:|cutscene:'`, the moments
you said "now", and the menu's entries in step 2.

The form: did the pause menu in the scene have a skip entry (its name); did the skip work (yes
or no; what came after it: a fade, a load, where Jin stood); any hitch or stutter with the probe
on (it hooks every native call of the scripts).

## Not done yet

- **The game's own skip** (the scene's script, its warp target): the probe above catches it in
  one bout; TrueSkip (behind `skip_true.txt`, tried before the fast-forward) is built from
  what it logs.
- **Forcing "skippable"**: the scripts read `DISABLE_CAN_SKIP_CUTSCENE` by its name hash.
- **Movies**: if the movie player does not follow the clock, a movie is not skipped.
- **Dialogue with choices**: a cutscene's quick A still reaches the game (as a tap); a held A
  is the skip's. Not seen in the game.
- **Photo mode** and scripted cameras that are not cutscenes (a finisher's flat shot) count as
  cutscenes too: a held A there speeds the game up until the gameplay camera is back. Photo
  mode probably pauses the game (slot 9 at 0), which a speed-up cannot change [guess].
