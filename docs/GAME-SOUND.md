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
| `PostEvent(const wchar_t*, ...)` | `+0xF20B40` |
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

Hooks (mid hooks at the entries, each byte-checked) PostEvent by ID and by name, SetRTPCValue,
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
come; with `all` in the file, every call is. Every 10 s: `soundprobe: last 10 s: ...` with the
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

## Not done / not known

- The whoosh's event ID (the probe bout names it).
- The names of the IDs (FNV-1 guesses for "slowmo", "parry", "focus" and the like did not match).
- Whether the game also slows Wwise's own playback rate in the slow motion (a pitch RTPC?). If the
  probe shows an RTPC moving with the scale, `rtpc` lines replay it.
- Signatures for these offsets are not in [SIGNATURES.md](SIGNATURES.md) yet: the byte checks
  stand in for them (another build makes the mod silent, not wrong).
