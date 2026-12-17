# The two-hand finishers, the beheading, and the game's paired kills named

2026-12-17, branch `feat/two-hand-finishers`. **Not yet tried in the headset.** Code: `src/game/KatanaFinish.h`
(rules and catalogue, `katana_finish_selftest`), `RealHit.cpp` (`AskKill`, `TwoHandFinish`, `TwoHandStep`),
`DismemberGame.cpp` (`GameAskedHead`), `HeadTracking.cpp` (the trigger kept).

The owner: "Make it so RT on katana class weapons with two hands does the beheading animation when the strik is on
the head and other than that pick sword finishers like how we did with the tanto." "Might be called terrorize or
something, but it's a leader specific assassination. Were just bringing it to the masses." "Count and dodge perfect
kills should vary in animation ... it should be alot of different ones."

Sources: [static] the pinned exe, v1053.9.1110.1020; [data] the player's own `core_common.sprig.xpps` (in
`gapack_misc_c.psarc`), read only, nothing of it in the repository; [log] the bouts' logs. One public source for
what the leader's kill looks like: a beheading, which also sets off the Ghost stance
(gameslearningsociety.org/wiki/is-there-a-ghost-stance-in-ghost-of-tsushima).

## How it plays

Both hands on the katana and the right trigger held, a real strike that meets a normal enemy (an elite or a brute only
when the strike kills by its own damage: "it shouldn't carve out easy kills for brutes", bout 375):

- **on the head or neck** (within 30 cm of the neck joint, or above it): the beheading;
- **anywhere else**: one of the game's own kills, the ones that suit the stroke first (a thrust, a cut from the right,
  from the left, downward, rising), shuffled, never one of the last two played;
- **the kill always happens**: up to six are asked in the same frame; if the game takes none, or the one it took never
  lands, the mod's killing hit follows, and after a head strike the head still comes off.

Without the trigger nothing changes. Refused, with the reason in the log: bosses and duelists, in the saddle, in the
air, the air dash, Mushin, a slow beat (a challenge's, Kage-Kubi's, a perfect's), a game move playing, a raised guard
(unless it is broken or he is unaware), a downed man (his suffering ends, as before), no katana owned. The right
trigger held with both hands on the blade is kept from the game's RT, the interactions and Chi-Homura until let go.

**A taken enemy sword** still never starts a game move (they would show the katana in the hands, as
`g_trackForeign` refuses everywhere). With both hands and the trigger it gets the mod's own killing hit, and a head
strike takes the head off. A pole or a mace is not katana class: nothing changes.

| Word in `finishers.txt` | Default | Meaning |
|---|---|---|
| `two_hand on\|off` | on | all of it |
| `two_hand_head on\|off` | on | the beheading on a head strike; off: a finisher there too |
| `two_hand_reach <cm>` | 36 | how near the neck joint is the neck (10 to 60) |
| `release <s>` | 0.7 | any kill: this long after it lands a new swing gives your body back (0 to 3; 0 never) |
| `release_stick <s>` | 0.9 | the same for the stick, held 0.2 s |
| `two_hand_behead quick\|full` | quick | 1.6 s, or the long one (below) |

## What was found

### The names

An ability's key is the game's name hash (`+0x4E0870`, `h = h * 101 + c`, 64 bits). A dictionary of combat words and
the exe's own strings, combined up to four words and split in the middle (101 is odd, so a suffix can be taken off a
hash), names all but three of the hidden tanto's 37 rows and most of the
katana's 209, every attack among them. `katana_finish_selftest` hashes every name in
the catalogue back to its key.

The definitions are in the package: the katana's at +0x3E2938 (209 rows at +0x350, 125 names at +0x360), the hidden
tanto's at +0x215B908 (37 rows, 38 names); a pointer in the file is an offset from +0x28618.

### The beheading: `fear_*`

| Key | Name | |
|---|---|---|
| `84A04B4442D11CED` | `fear_kill_quick_dfg` | from the ground, 1.60 s, the blow 0.37 s in |
| `1BD00A6B79C16165` | `fear_intro_dfg` | the long one's start (he is seized, 1.07 s), then |
| `0F7ADCC1BE7042B2` | `fear_turn` | (no clip of its own; by itself, reason 120, when the intro ends), then |
| `D6C6A41AFA547286` | `fear_finish` | 6.0 s, reason 117 |
| `D1B0DD3115D22DD2`, `B09DF8EEC81D1F13` | `fear_kill_quick_dfa_air`, `_dfa_ledge` | from above |
| `DFC9054A2AE27ACA`, `5133C8671EA8254B` | `fear_intro_dfa_air`, `_dfa_ledge` | from above |

**It is the beheading** [data, proven]: the victim's clips of `fear_kill_quick_dfg` (`C93E0522711A1077`), of
`fear_finish` (`81563D6D1D83E5D7`) and of the two from above hold the script that calls SETUP_DISMEMBERMENT with
`0F7FD04893972489`, the leader's own head row (DISMEMBER.md). Nothing else in the package names that row but his
own definitions and one table.

**What makes it the leader's** [static, proven]: the prompt picker alone. `+0x888DD0` (called by `+0xCA81C0`) builds the
assassination prompt; `+0x884290` gives each man a set of flags:

- 8: `[person+0x3E90]` is there and `[that+0x68] == 1` (`+0x945630`, his role: the leader), he has not noticed
  (`+0x9506E0`), and there is room;
- 1 downed, 2 vulnerable, 4 lying, 0x10 to be assassinated.

With 0x18 it writes `fear_intro_dfg` when a witness is near (`+0xB5CBF0`), else `fear_kill_quick_dfg` (`+0x8895A2`);
without 8, `dfg_heavy` for a man of a heavy class, else `dfg_light`. The player's permission 0x83 is asked there too.
**The rows themselves carry no condition** (0 bytes at row +0xC0), and an ask by key with reason 123 takes the row
straight from the thing. So there is no leader check to get past and nothing is patched: the same ask as `dfg_light`'s,
with the stealth check's awareness test skipped for him for that ask alone (`AllowStealthKill`), as the tanto's.

**Whether a common man has the other half** [data]: the clip sets of all 56 enemy models in the package hold the
victim's halves of `fear_intro_dfg`, `fear_kill_quick_dfg` and `fear_finish` (no other of these kills is in the enemies'
own sets; those are found in the samurai's). That the game then plays it on one is the headset's to say.

**The head.** A man without the row keeps his head through the game's call (SETUP clears the slot, finds nothing,
DISMEMBER does nothing). The mod watches that call (a mid hook at `+0x6A101C`, find-only) and at that moment, once he
is dead, takes the head off with its own cut (`dismember::KageKubiCut`, with dismember.txt's own gates: Blood option,
brutes, `head_row`). If the call never comes, 0.7 s after his death.

**The fear.** Lists in the hidden tanto's own definition name `fear_finish` and `fear_kill_quick` together
(+0x216FAA8, +0x2170690), so something of the ability's own follows those two whoever dies; that it is the terror of
those near is a guess. The mod adds none of its own. 4 s after a beheading the log says how many of those within 15 m
moved 2 m or more away from the body.

**`two_hand_behead full`** asks `fear_intro_dfg`, and `fear_finish` as soon as the thing's move is `fear_turn`. The whole
is about 7 s with the samurai's body the game's. A guess all through.

### The katana's finishers

Every attack row of the katana (light, heavy, charged, Ghost stance, standoff) has no condition of its own, so any can
be asked by key with reason 123, whatever the stance. Each has a set of clips: a wind-up, the plain swing (about
1.1 s), and **one long paired one** (1.7 to 3.5 s) with a victim's half. For `light_attack_water_2`
(`74BF0C27C640EF4E`, the finisher learned in bout 370) that is the 2.60 s kill the headset has shown; the other rows
have the same shape [data], so they are read as the other finishers. Which clip plays is the game's choice by the blow's outcome: the
enemy's health is lowered first, so that its own attack kills, as for the finisher's X.

A finisher that swings and does not land (12:25:12 on 2026-12-17, `light_attack_water_2` at a HeavyShieldman) is
followed by the mod's killing hit. A key the game refuses three times and never takes, or that misses twice and never
lands, goes behind the others for the rest of the session.

### The catalogue

`kKills` in `KatanaFinish.h` is the list: key, name, the thing it is asked on, blade, side, need, length, evidence.
Asked of a standing man:

- **the hidden tanto's** (type 5; either blade): `dfg_light` (proven; the stomach stab from the front; one key, 18
  paired variants in its own clip), `dfg_light_legends` (14), `dfg_chain_finisher`, `dfg_chain_opener`,
  `fear_kill_quick_dfg`, `dfa_light` (proven, the sure one: always last), `dfg_heavy` and its Legends twin for a brute;
  with the katana `shoji_kill_fallback` (the charged stone thrust);
- **the katana's** (type 7; the katana only): 8 light attacks, 8 heavy, 5 charged, the 4 of the Ghost stance
  (`brutal_attack_1` to `_3`, `_ex`), 3 standoff strikes, 2 branch attacks, the dodge's dash strikes (proven).

Known and not asked: the downed (`wounded_kill`), lying, vulnerable, from above, the saddle, the door, the ladder.

### For the perfect counters

`g_killPicker` (RealHit.cpp) is the one picker, so a counter and a two-hand finisher do not repeat each other:

```cpp
katanafinish::Context c;
c.mayBehead = true;            // the beheading is one of them; c.head = true when the swing met the neck
c.brute = FoeOf(target).foe == guardstagger::Foe::Brute;
const auto order = g_killPicker.Next(c, cc.tanto ? katanafinish::Blade::Tanto : katanafinish::Blade::Katana);
for (int i = 0; i < order.count && !started; ++i) {
    const katanafinish::Kill& k = *order.kill[i];
    started = AskKill(jin, target, k, own, true, now, &why);   // LowerHealth before the first of type 7
    g_killPicker.Answered(k.key, started);
    if (started) g_killRun = {target, thing, k.key, now};       // its log lines, and Ended()
}
```

A kill with `head` needs `g_headDue` as `TwoHandFinish` sets it, or the common man keeps his head. Set `g_counterKill` as
`CounterFinisher` does today. `AskKill` refuses nothing by the enemy's own attack: check `backstab::PairRefusal` before a type 5 one, as `TwoHandFinish` does.

## Log

- `two-hand finish: swing N, both hands and the right trigger held: a cut from the left into the HEAD of X (...): the game's
  kills asked` (or `NO finisher: <why>`)
- `two-hand finish: 1 of 6: fear_kill_quick_dfg (84A04B4442D11CED, type 5, a guess; yes 1 no 0, ...): the game TOOK it`, or
  `no: <why>` for each refused
- `two-hand finish: <name>: N ms: the thing's move is K (name)` at each change
- `two-hand finish: <name> LANDED on X N ms after the ask`, `<name> is over N ms after the ask: landed | it NEVER landed`
- `two-hand finish: the game's beheading calls for the head of X N ms after the ask (slot S): ...`
- `two-hand finish: the HEAD of X comes off ...`, then dismember's own `HEAD off` or `not cut: <why>`
- `two-hand finish: 4 s after the beheading: of N living enemies within 15 m, M moved 2 m or more away`
- `input: the right trigger with both hands on the blade is the finisher's until it is let go`
- at the start: `dismember: the game's own calls for a head are watched (+0x6A101C ...)`
