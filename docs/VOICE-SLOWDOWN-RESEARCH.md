# Enemy voices in the slow motion: research (2026-12-14)

The owner, 2026-12-14, in Mushin's slow time: "Enemies' voice clips should be played at a
slower rate, because right now everything sounds slowed down except the enemies." Then: "Do
the research for now and see what the actual limit is."

Build: Steam v1053.9.1110.1020. Offsets are module-relative. Static RE of a read-only copy of
the exe (pefile, capstone). **[static]** = read from the code only. Nothing here is from the
game's sound data (the banks in `lang_*_audio.psarc` were not extracted).

## The answer, short

- **The limit:** Wwise's resampler, the stage that sets a voice's playback rate, takes a voice
  down to **1/65536 of its speed** (a 16.16 fixed-point step of 1). That is about -19200 cents,
  far beyond the world's 0.1x (-3986 cents). The ±2400-cent limit we feared is **not** in the
  sound engine's voice path. The only ±2400 clamp in the exe is an effect plug-in's parameter
  (+0x1013AAD, see below). **0.1x is reachable per voice.** Confidence: high that the
  resampler has no other lower bound (its whole function is read). Medium-high that the hook
  point below is the voice's final pitch (its caller and data are named from structure, not
  symbols; the probe confirms it in one bout).
- **The catch is the target, not the limit:** the game's own slow motion likely does **not**
  play the world at 0.1x. Its Wwise state lowers the pitch of the sounds subscribed to it by
  some amount set in the sound data, and muffles them. To sound like the rest of the world, the
  enemy voices should get **the same drop the state gives the world**, not the time scale. The
  probe below measures that drop in one bout.
- **The hook point:** a mid hook at **+0xFC5C79**, inside Wwise's pitch node, after it has the
  voice's total pitch in cents (xmm0) and before it hands it to the resampler. Adding cents
  there slows that voice only, whatever the sound data says. A second point, **+0xFC5FF2**,
  covers the same pitch for voices that are virtual (not heard) at that moment.
- **Telling the enemy voices apart:** per voice, by the game object it plays on (each NPC's
  emitter) or by the event that started it. The probe learns where these sit in Wwise's
  playing instance (the PBI) and lists which voices the slow motion did and did not lower.
  The simplest rule may be enough: **lower every voice that the state did not lower** (the
  probe says if that set is just the voices).

## 1. The Wwise version [static]

**Wwise 2019.2.** The bank reader (+0xF41B3B checks `BKHD`) accepts bank version
**0x87 = 135** (+0xF41C13, +0xF41D05; it also knows 0x76 = 118), and 135 is Wwise 2019.2
([wwiser's version table](https://github.com/bnnm/wwiser/blob/master/wwiser/parser/wdefs.py):
"135, #0x87 Wwise 2019.2"). The exports agree: the 2019.2 memory manager
(`AK::MemoryMgr::Init(AkMemSettings*)`, `GetCategoryStats`), `LoadBank` with no memory pool,
`RegisterResourceMonitorCallback`, and no 2021.1-and-later calls (no `SetDistanceProbe`;
`PostMIDIOnEvent` without the absolute-offsets flag). No version string is in the exe.

## 2. Where a voice's speed is set [static]

| What | Offset | Notes |
|---|---|---|
| The resampler's SetPitch (CAkResampler, by structure) | `+0xFB7630` | `(this, float cents, bool ramp)`: step = 2^(cents/1200) x `[this+0x64]` (the source/output rate ratio) x 65536 + 0.5, kept within [1, 0x7FFFFFFF]; target step at `+0x38`, current `+0x34`, ramp over 0x400 frames |
| The same, no ramp | `+0xFB77D0` | used for a virtual voice's time skip |
| The pitch node's buffer step (CAkVPLPitchNode, by structure) | `+0xFC5C30` | asks `[node+8]` (its input) through vtable `+0x38` for the voice's pitch in cents, then calls `+0xFB7630(node+0x10, cents, ramp)`; `ramp` is from a 3-bit field at PBI `+0x2A8` |
| The hook point | `+0xFC5C79` | `lea rcx,[rdi+0x10]` / `movzx r8d,bl` / `movaps xmm1,xmm0`: **xmm0 = the voice's pitch in cents, rdi = the node** |
| The pitch node's time skip (virtual voices) | `+0xFC5FD0`, hook at `+0xFC5FF2` | `movaps xmm1,xmm0` / `lea rcx,[rbx+0x10]`: xmm0 = the same pitch, rbx = the node |
| The node's playing instance (CAkPBI) | node `+0xE8` | set at `+0xFC5CD0` from the source's `+0x18` (the caller `+0xF88530` also reads the PBI's media format at `+0x240`) |
| The playing-ID counter (`AK::SoundEngine::g_PlayingID`, exported) | `+0x353EFE8` | PostEvent's new ID is the counter + 1 (`lock xadd` at `+0xF209EA`) |

The pitch node is the only caller of `+0xFB7630` with a voice's pitch (the other two pass 0 or
re-apply the same value), so the value at the hook is the sum Wwise made of everything: the
sound's own pitch, its parents', RTPCs, states. Anything added there is applied after all of it.

**The limit, in numbers.** The step is an integer in 1/65536 units of the source's rate. Down
to the step of 1 there is no clamp: 0.5x (-1200 cents), 0.25x (-2400), 0.1x (-3986, step 6554),
0.01x (-7973) all play. Quality: the resampler interpolates linearly; slowing also lowers the
pitch by the same ratio (tape-style). At 0.1x a man's shout (fundamental ~120-250 Hz) drops to
~12-25 Hz: a rumble more than a voice. At 0.5x it is a deep, slow voice.

**The ±2400 clamp that does exist** is at `+0x1013AAD`: an effect plug-in's parameter setter
clamps one parameter to [-2400, 2400] cents and turns it into a ratio (next to two gains
clamped to [-96, 24] dB). That is a pitch-shifter-type effect's own setting, not the voice. The
per-object Pitch property in the authoring tool is the other commonly cited ±2400 range; it
limits what a sound designer types, and the hook point is after the sum.

## 3. Applying it to enemy voices only, without the game's sound data

Paths that do **not** work without the data:
- **A pitch RTPC** (`SetRTPCValue` on an enemy's object): an RTPC only moves pitch if the bank
  binds it to pitch for that sound. We do not know such an RTPC, and it would be clamped to
  its curve.
- **The Wwise "Time Stretch" effect**, `SetBusEffect` / `SetActorMixerEffect`: they insert an
  effect ShareSet that must already exist in a loaded bank. None is known.
- **`SetMultiplePositions`**: positions only, no speed.
- **A state**: states are global; pushing the parry's state is what Mushin already does, and
  it does not reach voices that are not subscribed in the data.

The path that works: **the hook at `+0xFC5C79` (and `+0xFC5FF2`)**, adding a negative number of
cents to xmm0 for the chosen voices while the slow motion is on. It runs on Wwise's audio
thread, per voice per audio buffer (about every 10-21 ms), so the hook must only read a flag, a
float and the voice's key, with no locks. Ways to choose the voices, best first:
1. **"Not lowered by the state"**: the hook knows each voice's pitch just before the slow
   motion; a voice whose pitch did not drop when the state came on is not subscribed, so it
   gets our drop. No IDs needed. Risk: voices that should stay (music, UI) are also
   unsubscribed; the probe shows whether they are (music may be on its own path, not through
   this node, or on game object 4, the global 2D object).
2. **By game object**: skip object 4 (2D: UI, music, mixes) and Jin's object; lower every other
   object's voices (NPCs, enemies). Needs the PBI's game-object offset (the probe learns it).
3. **By event**: a list of the enemy voice events (from the probe's `first time` lines while
   enemies shout). Most exact; needs a list.

## 4. What will sound most like the rest of the slowed world

1. **The same pitch drop as the state gives the world** (measured by the probe: the median
   "lowered" value, for example -1200 cents = 0.5x). Applied with the resampler's own ramp
   (the `ramp` flag already smooths changes over 1024 frames), and lifted at the end the same
   moment the state is popped. This is the recommendation.
2. If the state's drop is small (or zero, and the world's "slowness" is only the muffle and
   reverb), use **-1200 cents (0.5x)**: slow and deep but still a voice. 0.1x turns a shout
   into a rumble that also lasts ten times longer (a 1.5 s shout becomes 15 s, and
   snaps back to full speed when the slow time ends).
3. The muffle: if the world also gets a low-pass, voices would stand out bright. Wwise's voice
   low-pass is per voice too (the PBI's LPF, applied in the source chain); finding its setter
   is a follow-up only if the probe shows the voices still sound "dry" after the pitch.
4. Not recommended: delaying the voice events (they are tied to the enemies' animations; late
   shouts sound wrong), or ducking (silence reads as a bug).

## 5. The probe: `sound_probe.txt` with the word `voices` [built, read-only]

Code: [GameSound.cpp](../src/game/GameSound.cpp) (the voice probe section),
[VoicePitchLogic.h](../src/game/VoicePitchLogic.h) (pure, tested in
[game_sound_selftest.cpp](../tests/game_sound_selftest.cpp): the resampler's maths, the table,
the split).

- A mid hook at `+0xFC5C79` (both the function's first 16 bytes and the hook's 16 bytes are
  checked; another build: `soundprobe: voices: NOT available ...`, nothing installed). It
  writes (node, PBI, cents, time) to a fixed 1024-slot table: no locks, no allocation, no
  change to the voice.
- PostEvent's hook also notes each event's playing ID (the counter + 1).
- The game thread reads each new voice's PBI (0x400 bytes, under SEH), finds which offset
  holds a recent playing ID and which holds (or points to) a recent game object, and counts
  the offsets across voices. The first 30 voices, and up to 40 in the 3 s after each slow-down,
  get a line each.
- At each slow motion (the time scale below 0.5) and at each focus start, 500 ms later: which
  voices the game lowered and which it did not.

Log lines:

```
soundprobe: voices: watching every voice's pitch at Wwise's pitch node (+0xFC5C79, read-only); ...
soundprobe: voice node +... pbi ...: pitch -35 cents; playing IDs: pbi+0x.. = play N (event 0x... object ...); objects: ...
soundprobe: ===== VOICES at the SLOW-MO (+500 ms): 23 playing (21 just before); 15 lowered by the game (median -1200 cents = x0.500 speed; ...); 6 NOT lowered (pitch median 0); 2 started since =====
soundprobe:   voice pbi ...: pitch 0 cents (before: 0) -> not lowered; playing ID N: event 0x... object ...
soundprobe: voices: 23 playing (pitch median ...); 140 inspected; playing ID at pbi+0x..(40 voices); game object at ... (38 voices); 0 not tracked
```

### Headset steps

1. In the game folder, put `sound_probe.txt` containing the word `voices` (the launcher's
   Debug tab makes the file; add the word). Start from the launcher, load a save near a group
   of enemies.
2. Stand near them 20 s (the `voices:` 10 s line shows the learned offsets).
3. **A game perfect parry while an enemy shouts**: block exactly as the blow lands (the game
   slows). Say "now" at the shout. Wait 3 s.
4. **Mushin while an enemy shouts.** Wait 3 s. Repeat once each.
5. In `tsushimavr.log`: the `===== VOICES at ...` blocks. The answers:
   - the median of `lowered` = the drop the world gets (the build's target);
   - the `NOT lowered` voices with an enemy's object = the shouts; with object 4 = UI/music;
   - `playing ID at pbi+0x..` and `game object at ...` = the offsets the build uses.

## 6. Build plan (after the probe bout)

| Step | What | Effort |
|---|---|---|
| 1 | `voice_slow.txt` (its own switch, shipped on; ShippedDefaults, launcher, uninstaller): the drop in cents (default: the probe's median; -1200 if the state gives none), and the rule (`unlowered`, `objects`, or an event list) | 0.5 h |
| 2 | Hooks at `+0xFC5C79` and `+0xFC5FF2` (byte-checked): while the slow motion or the focus is on, for a chosen voice, `xmm0 += drop` (with a short ramp in, a ramp out at the end). Audio-thread side lock-free: a flag, the drop, and a per-node "chosen" bit from the table | 2-3 h |
| 3 | The choice: rule 1 (not lowered by the state) needs only the table already built; rule 2 needs the object offset from the probe | 1 h |
| 4 | Logs: one line at each start/end with the number of voices slowed; every 10 s while on. Self-tests for the choice and the ramp | 1 h |
| 5 | Headset: parry + Mushin with shouts; the owner's ear | 0.5 h |

About **5-6 hours** in all, one probe bout first. Risks: the music or UI also unsubscribed
(rule 1 would slow them: rule 2 then); the game's own parry slow motion: apply the same drop
there too, or only in Mushin (the owner decides; the probe shows both).

## 7. Built: `voice_slow.txt` (2026-12-14, shipped)

Code: [VoiceSlowLogic.h](../src/game/VoiceSlowLogic.h) (pure, tested in
[game_sound_selftest.cpp](../tests/game_sound_selftest.cpp)), GameSound.cpp (`TickVoiceSlow`,
`VoicePitch`). Self-calibrating: it needs no probe data, and the probe (`sound_probe.txt` with
`voices`) still works beside it (one shared hook; the table keeps the game's own pitch).

- **When:** Mushin is active, the focus's state is pushed, or the game's time scale is below 0.5
  (a pause keeps the last answer).
- **Hooks:** `+0xFC5C79` (audible) and `+0xFC5FF2` (virtual voices' time skip), each with its
  function's and its own 16 bytes checked. The audio thread notes the game's pitch, then adds
  the drop to a voice whose mark (set by the game thread) is this slow motion's "chosen". It adds
  nothing when the game thread has not spoken for 1 s.
- **The choice (rule 1, rule 2 as a guard):** `settle` ms (250) after the slow motion begins,
  each voice is sorted every image: **lowered** (its pitch fell 50 cents or more since the last
  snapshot before the slow motion; a voice started since: already below half the drop; sticky
  for the slow motion), **skipped** (game object 4, AK's invalid object, or the player's), else
  **chosen**. The objects come from the learned PBI offsets (the probe's scan, run without the
  probe until 40 voices agree), else the voice's playing ID's post. The player's object is
  learned as the busiest object of the last 20 s's posts (8 or more, 1.5x the next).
- **The drop:** `cents` in the file, else the median change of the lowered voices now, else the
  last one measured, else -1200 (0.5x). Eased in over `ramp` ms (150) from the sorting, and out
  over `ramp` after the end; then the voices are the game's own again.
- **Log:** `voiceslow: slow motion begins (...)`, `voiceslow: sorted N ms in: ...`,
  `voiceslow: slow motion ends after ...`, `voiceslow: voices restored ...`, and a 10 s line.

## Not known

- The state's actual pitch drop on the world (the probe's first answer).
- The PBI's game-object and event offsets (the probe learns them).
- Whether the world also gets a low-pass in the slow motion, and where the voice's LPF is set.
- The names of the classes: inferred from Wwise's public architecture (voice pipeline, pitch
  node, resampler, PBI), not from symbols; no RTTI in the exe.
