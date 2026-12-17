# The game's own sounds for the mod

Code: [GameSound.cpp](../src/game/GameSound.cpp), [GameSound.h](../src/game/GameSound.h) (the API),
[GameSoundLogic.h](../src/game/GameSoundLogic.h) (the pure part, tested in
[game_sound_selftest.cpp](../tests/game_sound_selftest.cpp)).

**The mod never ships, copies or plays audio of its own.** It only asks the game's own Wwise,
at runtime, for the game's own events and states, by their IDs.

Build: Steam v1053.9.1110.1020. Offsets are module-relative. **[static]** = read from the code
only; **[live]** = seen in the running game.

## What the game has [static]

### Wwise is in the exe, and exports its API

| Export (AK::SoundEngine) | Offset |
|---|---|
| `PostEvent(AkUniqueID, AkGameObjectID, flags, callback, cookie, externals...)` | `+0xF20830` |
| `PostEvent(const char*, ...)` (by name; nothing in the game calls it) | `+0xF20A70` |
| `PostEvent(const wchar_t*, ...)` (by wide name) | `+0xF20B40` |
| `SetRTPCValue(AkRtpcID, float, AkGameObjectID, AkTimeMs, curve, bypass)` | `+0xF25C50` |
| `ResetRTPCValue(AkRtpcID, AkGameObjectID, AkTimeMs, curve, bypass)` | `+0xF23710` |
| `SetRTPCValueByPlayingID(...)` | `+0xF25D60` |
| `SetState(AkStateGroupID, AkStateID)` | `+0xF26140` |
| `SetSwitch(AkSwitchGroupID, AkSwitchStateID, AkGameObjectID)` | `+0xF262C0` |
| `ExecuteActionOnEvent(AkUniqueID, action, AkGameObjectID, ms, curve, playingID)` | `+0xF1E1A0` |
| `GetIDFromString(const char*)` | `+0xF1EE10` |
| `RegisterGameObj`, `UnregisterGameObj`, `StopAll` | `+0xF230F0`, `+0xF27560`, `+0xF267A0` |
| `SetPosition` (the stub, and its body) | `+0xF25A90`, `+0xF25AB0` |
| `GetSourcePlayPosition`, `SeekOnEvent` | `+0xF1F410`, `+0xF23D80` |
| `g_pRTPCMgr` (data) | `+0x353EF80` |

Each export is called from **one place only**: a thin method of the game's audio interface
(`+0xAC8C70` onward): PostEvent by ID from `+0xAC8CB0`, SetRTPCValue from `+0xAC8DC0` (always
time 0, linear), SetState by a tail jump from `+0xAC8E00`, SetSwitch from `+0xAC8E10`. So a hook
on an export sees every call the game makes; the probe looks one call further up past these
wrappers to name the real caller.

Wwise IDs are FNV-1 (32 bit) of the lower-case name: `0x2CA33BDB`, the value the game uses for
"no state", is FNV-1 of `none` (checked in the selftest).

### The game's audio manager

- The object at `+0x20B6AD0` is the game's audio manager. The qword at `+0x20B6810` is non-zero
  once the sound engine is up; every game sender checks it first.
- `+0x5B6040(unused, eventID)` posts an event on **game object 4**, the game's global object for
  2D sounds (menus, mix changes).
- **A state stack**: `+0x5B8DB0(mgr, group, state, priority)` adds `{group, state, priority,
  handle}` to a sorted array (manager `+0x4320`, count `+0x4328`), sets the group's state through
  `+0x5BDA70` → `AK::SoundEngine::SetState`, and returns the handle. `+0x5B1B10(mgr, handle)`
  removes it and sets the group back (another entry's state for the group, or None). Wwise states
  are **global**: every sound in the game, enemies' too, follows them.
- **Twelve mix levels** (counters at manager `+0x48`, `+0x5B61A0` up, `+0x5B5E60` down; the
  highest one active wins): entering one posts an event from the table at `+0x14A3218`, leaving
  one posts one from `+0x14A3248`, on object 4. Used by the pause (level 3), the menus (8, 10),
  photo mode (2) and others. Not the slow motion.

### The slow motion after a perfect parry or dodge

`+0x6AFDE0(ctl, mode, reason)` switches a controller between modes 0, 1 and 2. **Entering mode
2** (from `+0x6AFF62`):

1. adds a **time dilation** to the list at `+0x34ED968` (`+0x9A8FC0`, its 16 bytes from a tuning
   table chosen by the streak at `ctl + 0xB8`). The clock's update (`+0x56EFD7`) multiplies the
   list into **clock slot 0x16**, so it is the game's time scale `+0x149EE00` that drops to 0.1
   (SlowMotion.h);
2. right after (`+0x6B00C1`), **pushes the audio state group `0xEA23CE0F` = state `0x52379F18`,
   priority `0x50`** on the game's state stack (`+0x5B8DB0`), keeping the handle at `ctl + 0x34`;
3. starts a screen effect (`ctl + 0x68`, vtable `+0x148`).

**Leaving mode 2** (`+0x6AFE73`): removes the dilation, **pops the audio state** (`+0x5B1B10`,
`+0x6AFEA7`), and if the scale was still low, adds a short dilation (0.25 s) for the climb back.

So: **the slowed, muffled sound of the slow motion is the Wwise state `0xEA23CE0F` =
`0x52379F18`.** Confidence: high that this state is set and cleared exactly with the game's own
time dilation (the same code, one after the other); medium that it is all of the effect: no
event or RTPC is posted in that code, so a **whoosh** at the start, if there is one, is posted
somewhere else (the parry's animation or hit reaction, data-driven) and is **not known
statically**. The probe below finds it in one bout.

No other code in the game pushes group `0xEA23CE0F`.

Other state groups pushed through the stack (for reference): `0x225BC543` (audio settings),
`0xC6C85CB2`, `0x768703F6` = `0x6277173E` (with event `0x768F776C`, `+0x6EEF90`/`+0x6F2620`),
`0x7D435BA6`, `0x494F8678`, `0x34B69985`, `0xA9919C12`, `0x8228D584`, `0x39285BF3`, `0x0D0AB6E1`,
`0x7E18F547`. Names unknown.

## The focus sound (Mushin): the API

```cpp
#include "game/GameSound.h"
tsv::gamesound::PlayFocusStart();   // any thread
tsv::gamesound::PlayFocusEnd();     // any thread
tsv::gamesound::FocusSoundActive(); // the sound is on now
```

The asks are carried out on **the game's thread** (`gamesound::Tick`, from the camera hook next
to the cutscene skip's `NoteImage`), because the game's state stack has no lock. At the start:

1. each `state` (default: the parry's, `0xEA23CE0F` = `0x52379F18`, priority `0x50`) is pushed on
   the game's own stack, so the whole world, enemies included, gets the slow-motion mix;
2. each `rtpc` is set globally (time 0, linear);
3. the `start` event is posted (on object 4 through `+0x5B6040`, or on another object through
   the export).

At the end, in reverse: the `end` event, each RTPC reset, each state popped by its handle (the
game then sets the group back itself, so a parry's slow motion during the focus is not cut off).
A start never ended is ended after `max_ms` (15 s). A second start while on does nothing.

**Only while Mushin runs (fix/beach, bout 160).** The game thread's step also asks Mushin
(`mushin::Active()`, false when the pose job stopped calling it): once it reads off for more
than 300 ms after the start was asked (`kOwnerGraceMs`: the ask comes a moment before the flag),
the state is popped even if no end was asked (`gamesound: focus end (Mushin had stopped without
asking: popped)`), and a start asked with no focus running never pushes. Bout 160's "weird
reverb" (19:55:06 to 07, the time scale 0.93, 0.25, 1.00) was **not the mod's**: the log has no
`gamesound: focus` line in the whole bout (no `Mushin: BEGINS` either); the probe shows the
game's own slow motion of a perfect dodge or parry (its state group `0x494F8678` set every
frame). [Confidence: high.]

Every function called is **byte-checked** first (its first 16 bytes on this build: PushState,
PopState, the global sender, PostEvent, SetRTPCValue, ResetRTPCValue). On a mismatch, or before
the sound engine is up, nothing is called and one log line says why (`gamesound: ... silent`).

### mushin_sound.txt (the game folder, read live)

Without the file: on, the parry's state only, no event, no RTPC. With it, one setting a line
(`#` starts a comment; an ID is decimal, `0x`-hex or `@name` for Wwise's ID of a name):

```
start 0x12345678          # an event posted when the focus starts
end 0x9ABCDEF0            # an event posted when it ends
rtpc 0x11223344 1.0       # a global RTPC set at the start, reset at the end (up to 4)
state 0xEA23CE0F 0x52379F18 80   # a state pushed for the focus (up to 4); the first line
                                 # replaces the default
nostate                   # no state at all
object 4                  # the events' game object (4: the game's global one)
max_ms 15000              # a start never ended is ended after this
off                       # nothing at all
```

The file is read again when it changes (checked twice a second), so the IDs from a probe bout go
in without a rebuild or a restart. Each read logs `gamesound: mushin_sound.txt read: ...`.

## The probe: sound_probe.txt [dev switch, read at startup]

Hooks (mid hooks at the entries, each byte-checked) PostEvent by ID, by name and by wide name, SetRTPCValue,
SetState, SetSwitch, ExecuteActionOnEvent, and the game's state push and pop. It keeps the last
2 s of calls. When the game's time scale (`+0x149EE00`) drops below 0.5 (a pause, 0, is not a
drop), it waits half a second and logs every call within ±0.5 s of the drop, then a summary:

```
soundprobe: the game's time scale is 0.10 (below 0.5): the window's report in 500 ms
soundprobe: ===== SLOW-MO: the game's time scale dropped below 0.5; the calls within 500 ms (*) =====
soundprobe: *  -120 ms event 0x........ (...) object ... ret +0xAC8CF8 up +0x......
soundprobe: *    +3 ms push-state group 0xEA23CE0F = 0x52379F18 priority 80 ret +0x6B00E1
soundprobe: *    +3 ms state group 0xEA23CE0F = 0x52379F18 ret +0x5B8E22
...
soundprobe: around the slow-mo: events 0x..., 0x...; rtpc 0x... -> 1.000; states 0xEA23CE0F=0x52379F18; game state pushes 0xEA23CE0F=0x52379F18 prio 80 (N calls, M repeats not shown)
```

The time is relative to the moment the mod saw the drop (once an image, so ±25 ms). An RTPC is
shown only when its value on its object changes. States, pushes and pops are also logged as they
come; with `all` in the file, every call is. Each event is also logged the first time the
session posts it (`soundprobe: first time: ...`; up to 8192 IDs), which is how a rare cue, such
as the red attack's warning, is found (below). Every 10 s: `soundprobe: last 10 s: ...` with the
most posted events. The mod's own calls say `(the mod's own)`.

### The probe bout (do this)

1. Put an empty `sound_probe.txt` in the game folder (or tick it on the launcher's Debug tab),
   start the game from the launcher, load a save with enemies near.
2. Stand still for a few seconds (the 10 s lines give the background events).
3. Do **one perfect parry** (block just as the enemy's blow lands: the game slows, the screen
   flashes). Wait 2 s. Then **one perfect dodge**. Then, if Mushin is in, one focus.
4. In `tsushimavr.log`, find `===== SLOW-MO`. The lines after it marked `*` with a small
   negative or positive time (about -300 to +100 ms) are the parry's sounds. Look for:
   - the `push-state group 0xEA23CE0F = 0x52379F18` line (it confirms the static finding: the
     time is the moment the dilation started);
   - `event` lines **in this window but not in the 10 s lines before**, with an `up` near
     `+0x6Axxxx`–`+0x6Bxxxx` (the combat code) or on Jin's object: the whoosh. Jin's object is
     the one most other events of his use (footsteps, sword);
   - `rtpc` lines whose value jumps at the drop (a slow-motion amount, a filter).
5. Put them in `mushin_sound.txt`: `start <the whoosh's ID>`; `rtpc <id> <value>` if one jumped.
   For an `end` event, look at the `pop-state ... ret +0x6AFEAC` line (logged as it comes, about
   1 s after the drop: the slow motion's end) and the events logged just around it with `all`.
   The file is read live: test the focus right away.

If the event plays on Jin's object (not 4), the focus posts it on object 4 (the global, 2D
object) unless `object` says otherwise; Jin's object ID is per session, so 4 is the default.

## The attack warnings: off in VR (sound_block.txt)

The owner, 2026-12-04, after a fight: "Good instinct on removing the glints ... I want to keep
it", and "also remove the sound cues that come with the red hits". In VR the glints and their
sounds are **off by design** ([COMBAT-DESIGN.md](COMBAT-DESIGN.md), section 6). The glints are
not in the eyes (below); their sounds are muted by the block list.

### The block list

`sound_block.txt` in the game folder: the game's events the mod mutes. Each listed event is
dropped where the game posts it, at the entry of `AK::SoundEngine::PostEvent` by ID
(`+0xF20830`), by name (`+0xF20A70`) and by wide name (`+0xF20B40`). A mid hook at the entry
sets `rax = 0` and makes the hook's stub return straight to the caller
(`GameSoundLogic.h ReturnAtEntry`: `trampoline_rsp = rsp`, so the stub's `ret` pops the
caller's return address). The caller gets `AK_INVALID_PLAYING_ID` ("not played"), as for an
unknown event; Wwise never sees the call. Only the game's thin wrapper calls the ID export, so
every event the game posts passes it. The name overloads hash the name the way Wwise's
`GetIDFromString` does (FNV-1 of the lower-case name) and drop it the same way.

```
# sound_block.txt: one or more IDs a line, '#' starts a comment
0x1A2B3C4D                  # an event ID in hex
305419896                   # or decimal
@play_unblockable_warning   # or a name: its Wwise ID (FNV-1 of the lower-case name)
nodefaults                  # mute only the IDs here, not the mod's own list
off                         # mute nothing (the file and the hooks stay)
```

- **Off when absent.** Without the file, and while the mod's own list (`GameSoundLogic.h
  kDefaultBlocked`) is empty, no hook is installed at all (`soundblock: off ...` in the log).
  When the default list has an ID, the hooks go in without the file.
- **Live.** With the file there at start, it is read again when saved (checked twice a
  second): an ID from a probe bout is muted at once, in the same session.
- **Byte-checked and SEH-safe.** The three exports' first 16 bytes are checked first (another
  build: nothing installed, one line says so). Names are read one character at a time under a
  structured-exception guard. The list the hooks read is published whole and never freed, so
  a hook on an audio thread never reads a list being changed.
- **Log.** `soundblock: sound_block.txt read: on, N event(s) muted (0x..., ...)` at each read;
  `soundblock: muted event 0x... (by ID, caller +0x...): the first time this session` at each
  ID's first drop; and every 10 s with drops, `soundblock: last 10 s muted 0x... xN`.
- Tests: `game_sound_selftest` (the file's words, hex, decimal, names, several a line, repeats,
  bad words, `off`, `on`, `nodefaults`, the cap of 256, the wide-name hash, the stub's return,
  and the probe's first-time list).

### The red attack's sound: its ID is not known yet

Static search, 2026-12-04 (the current exe, a scratch copy read with pefile and capstone):

- **No event names in the exe.** Wwise events are posted by ID; the exe has no strings like
  "unblockable", "attack_warn", "glint" or "danger" for sounds. The glint strings it has are a
  script's sequence flag (`DisableGlints`, below), the loot glint natives (`GLINT_OBJECT`,
  `SET_GLINT_COLOR`, `DISABLE_GLINT`: the shine on things to pick up), a cinematic object's
  `DISABLE_GLINT_KIND`, and render tuning (`SWORD_GLINT_HDR_BRIGHTNESS`, "a value of 0 turns
  off the glint"; `SwordGlintLightRgb`, `SwordGlintLightSize`, `SwordGlintOffset*`: a light
  on a sword).
- **No hard-coded ID.** About 9700 likely names (`play_`, `ui_`, `sfx_`, `combat_`, `hud_`,
  `npc_` ... × `unblockable`, `glint`, `red_glint`, `attack_warning`, `parry_window`,
  `danger`, `telegraph` ... × `_red`, `_blue`, `_start` ...) hashed with FNV-1 match none of
  the 61 579 32-bit immediates in the code (`mov r32, imm32`, `mov [rsp+x], imm32`,
  `cmp r32, imm32`), while `none` (`0x2CA33BDB`) is found. The warning is posted from data
  (the attack's animation or effect), not from code with a constant.
- `FORCE_UNBLOCKABLE_ATTACKS` and the ability's unblockable tags (`+0x87AA70`,
  [RE-NOTES.md](RE-NOTES.md)) decide whether a hit can be blocked; neither posts a sound.

Confidence that the ID can be found statically: low. So the default list is empty, and one
probe bout names the event:

### The probe bout for the red attack's sound (do this)

1. Put an empty `sound_probe.txt` **and** an empty `sound_block.txt` in the game folder (the
   launcher's Debug tab has `sound_probe.txt`), start the game from the launcher, load a save
   near enemies that make unblockable attacks (brutes, spearmen, the Mongol leaders; the red
   glint).
2. The probe logs each event **the first time** the session posts it:
   `soundprobe: first time: +0 ms event 0x........ (...) object ... ret +0xAC8CF8 up +0x......`.
   Stand still 20 s first, so the ambient sounds, footsteps and voices are seen and stop being
   "first".
3. Get **one red attack**: when the red glint's sound plays, say "now" (the recording keeps
   the time; the log's clock is the same). Dodge it. Wait 5 s. Then a second red attack, and
   one blue one (an attack to parry) for contrast.
4. In `tsushimavr.log`: the `first time` lines within about 0.3 s **before** the first red
   attack's sound (the warning comes before the blow) are the candidates; the one whose
   `up` is the same at the second red attack (the 10 s lines count it: `0x... x2`) and that
   was not in the blue one's moment is the red warning. Its object is the enemy's (not 4).
5. Put it in `sound_block.txt` (`0x........  # the red attack's warning`) and save: muted at
   once. Get one more red attack: the log says `soundblock: muted event 0x... (by ID ...)`
   and the sound is gone. If the blue glint's sound is a distinct event, list it too (the owner
   wants no warning cues).
6. Then the ID goes into `GameSoundLogic.h kDefaultBlocked`, so it is muted with no file.

If the red warning is not a distinct event (a switch on a shared "glint" event, or a sound in
the attack's own swing), the probe shows a `switch` line at that moment instead, and the block
list would mute the whole event; the next step would then be a switch filter.

### The glints at the source (no_glints.txt, attack_tell.txt; 2026-12-08)

The owner, 2026-12-08: "Remove all blue and red glints from the game and all sound effects to
let you know an unblockable is coming." [static, build v1053.9.1110.1020; NoGlints.h has the
details]

- **What makes a glint:** each weapon (gadget) carries a `CGadget::CWindupEffects` at gadget
  `+0x7A0` (the tag string at `+0x1209810`). The game's script arms it per attack (native
  `+0xCEA360` -> `+0x87D540(windup, id, effect)`: `+0x38` a scripted thing, `+0x40` a particle
  effect). Each frame `+0x87D790` compares the attacker's predicted impact (`+0xB20D00`) with
  the difficulty's lead (floats at `+0x1209830`: 1.0, 0.8, 0.6, 0.5 s) and fires it:
  `+0x87D2A0(windup, 1, &lead)` plays the particle effect on the weapon (`+0x5B4600` at
  `+0x87D46A`) and starts the scripted thing (type 0x102; its variable `0xF78B43FC48` = the
  lead). State -1 stops both. Nothing in combat reads it: blocks, parries and outcomes come
  from the attack's ability (`+0x87AA70`, `+0x86F0F0`).
- **The fix:** a mid hook at `+0x87D2A0`'s entry turns state 1 into -1: the windup stops as if
  the attack had ended, so neither the flash nor its scripted thing starts, on every weapon,
  in and out of fights. `no_glints.txt` with `off` shows them again (no file: refused).
- **The warning sound:** most likely played by that scripted thing (the exe posts no glint
  event by ID; the thing is data). If so, it is gone with the glint. Not confirmed: with
  `sound_probe.txt`, each glint aimed at Jin now opens a probe window
  (`soundprobe: ===== A GLINT AT JIN ...`), the calls within 0.5 s of it. With
  `no_glints.txt` saying `off`, the window names the warning's event (the one there at every
  glint and not at plain attacks); put it in `kDefaultBlocked` if it still plays with the
  glints refused.
- **The tell (attack_tell.txt, on without it):** at the same moment, when the attacker's target
  (his comp `+0x510`) is Jin, both controllers buzz: two strong pulses for red, one short for
  blue. Red is the game's own "can Jin block it" (`+0x87AA70(gadget, key, Jin)`) = -1. Not
  yet confirmed in the headset that blue attacks answer 0 or 1 (if they answer -1, every tell
  is two pulses: name the blue effect from the log, `blue 0x<effect>` in attack_tell.txt).
  Each windup logs one line: `glint: someone ... winds up at JIN: effect ..., thing ...,
  lead ... s; can Jin block it: N -> red|blue; REFUSED|shown; tell: ...`. `off` turns it off.
  It is the one exception to the haptics' "no telegraphs" rule (docs/HAPTICS.md), by the
  owner's report of a death to an Oni Brute's swing with no warning.

### The glints themselves (the picture, before 2026-12-08)

- **Not in the eyes in play** [log, high]: with the floating UI, the eyes get the game's image
  from before its UI pass whenever the view is the head's and the frame has a pair. In bout
  155's play, every image did (`116 of 116 ... 116 gave the eyes the world without the UI`,
  second after second). The owner saw no glint in the fight.
- **Why** [medium]: the glints are most likely drawn in the game's UI pass, as the cutscene's
  letterbox bars are (bout 131, [FLOATING-UI.md](FLOATING-UI.md)). Support: the game's own
  sequence flags put them next to the HUD: the flag enum at `+0x82C240` is `HandsOff 0x1`,
  `NoPause 0x2`, `Letterbox 0x4`, `TakeFive 0x8`, `HideHud 0x10`, **`DisableGlints 0x20`**,
  `DisableRumble 0x40`, `SimplePauseMenu 0x80`. Against it: the render tuning
  `SWORD_GLINT_*` describes an HDR light on a sword (exposure, size in cm, offsets from the
  edge), which would be drawn in the scene; it may be another glint (the katana's sun glint).
  `LensFlares = 0` in the game's registry settings may also play a part. Not confirmed with a
  draw trace.
- **The HUD's quads** may still show one: the HUD split keeps whatever the UI pass changed in
  the quads' rectangles (the outer thirds of the image's top and bottom rows), so a glint on
  an enemy near the image's edge could float on a quad. Not filtered: the glint is not
  separable from the HUD there without knowing its draw.
- **The floating screen** (menus, map, cutscenes) shows the whole image; no fight happens
  there.
- **A game-side switch** [lead, not done]: the `DisableGlints` sequence flag (0x20) is how the
  game itself turns the glints off in its scripted scenes. Setting it for the whole game would
  remove them everywhere, the quads too. Where the active sequences' flags are read is not
  found yet. No registry value or menu setting turns the glints off (the game's settings under
  `HKCU\Software\Sucker Punch Productions\Ghost of Tsushima DIRECTOR'S CUT` have none).

**Headset check:** with `no_clean_world.txt` in the game folder (the eyes get the presented
image), fight an enemy that glints: glints in the eyes then and not without the file confirm
the UI pass. Then remove the file. `hud_trace.txt` and an L3 press at a glint show its draws.

## The sounds' names, and a held shield's (shield_sounds.txt) [2026-12-17]

- **The cues have names** [data, high]. The audio spawn's cue (`+0x5B4600`, r9) is the game's
  string hash of a name (`h*101 + c`, 64 bits; `EffectCatalogue.h NameHash`); init_sound.sprig has
  the table cue -> Wwise event at `+0x58C` (11 216 rows of `{cue u64, event u32, 0}`), and the event
  is **FNV-1 (32 bit) of the same name**. So a guessed name is checked twice. Some 440 were matched
  from game-audio words (`wpn_`, `fx_`, `obj_`, `ui_`, `amb_`); the weapons' are
  `wpn_<hero_katana|npc_katana|mongol_shield|shield_heavy|shield_metal_<size>|club|axe|spear|pike>_
  <block|hit|hit_flesh|impact|whoosh_...>`, with `_hero` where the player is the one hit or hitting.
- **The shields'** [data, high], each in common_sound.sprig's bank (always loaded):
  `wpn_mongol_shield_block`, `wpn_shield_heavy_block` (the body of `wpn_shield_metal_large_block`
  without its two metal layers), `wpn_mongol_buckler_block`, `wpn_mongol_shield_attack_impact` and
  `wpn_shield_heavy_attack_impact` (the Mongols' own bashes).
- **The fault:** the player's shield had the katana's sounds, because its parry goes to the game's
  own guard when the katana is in the other hand, and its bash is a hit made with the katana's data.
  **The fix** (`ShieldSound.h`, `ShieldSoundGame.cpp`): a contact of the shield's opens a window
  (450 ms); in it the katana's cues (`ShieldSound.h kSteel`) are dropped at the audio spawn
  (SpiritGame.cpp's hook at `+0x5B4615`) and, the player's own ones only, at PostEvent; the shield's
  own cue plays at the contact. A blade's parry, or a hit on another person, ends the window. If the
  game's cue cannot be played, the mod's own thud does (`ShieldSynth.h`).
- **Which cues the game really posts there is not heard yet** [medium]: each contact logs one line
  (`shield sound: contact N, a block: ... the katana's dropped: ...; also heard there: ...`). A steel
  sound still heard is in its last list: `drop <name or 0x hex>` in shield_sounds.txt removes it
  live, and then it goes into `kSteel`.

## Not done / not known

- The whoosh's event ID (the probe bout names it).
- The red attack's warning event ID (its probe bout, above), and the blue one's.
- The names of the states and switches (the events' names are found the way above).
- Why the enemies' voices are not slowed with the world, the real per-voice limit (1/65536 at
  Wwise's resampler, not ±2400 cents) and the voice probe (`voices` in sound_probe.txt):
  [VOICE-SLOWDOWN-RESEARCH.md](VOICE-SLOWDOWN-RESEARCH.md).
- Whether the game also slows Wwise's own playback rate in the slow motion (a pitch RTPC?). If the
  probe shows an RTPC moving with the scale, `rtpc` lines replay it.
- Signatures for these offsets are not in [SIGNATURES.md](SIGNATURES.md) yet: the byte checks
  stand in for them (another build makes the mod silent, not wrong).
