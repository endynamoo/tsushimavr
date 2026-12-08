# Fortresses: take, hold, spread

**Status (2026-12-08): the first slice is built, NOT run in the game.** Branch `feat/fortress`.
Part of the Big Crunch ([BIG-CRUNCH-0.2.md](BIG-CRUNCH-0.2.md)): from the beta (Friday 2026-12-18)
the story mode goes, and the island is won back fortress by fortress.

## The loop

1. **Take.** A Mongol fortress (a warcamp, farmstead, roadblock, castle or occupied town) is
   cleared the game's own way. The game marks it liberated and keeps that in its save.
2. **Hold.** The Mongols do not let it go. After a short wait, waves of them come back into the
   fortress you just took, and its alarm is raised. Beat every wave and the fortress is **held**.
   Ride away while it is under attack and it is **lost**.
3. **Spread** (next). A held fortress pushes the front: the Mongol fortresses around it go on alert,
   and a region whose fortresses are all held frees its village. A lost one shows as occupied again
   on the map.

The game already has the pieces: occupied map locations, garrisons, alarms and its own liberation.
The mod drives them rather than adding a new system.

## The first slice: `fortress.txt` (a development switch)

Off without the file. Put `fortress.txt` in the game folder:

| Word | What |
|---|---|
| *(empty)* or `probe` | Log only: every fortress near Jin, its state, its garrison and its alarm, and what a counter-attack would do. Nothing in the game is changed. |
| `counter` | The counter-attack for real, on a fortress liberated while you are there (no effect with `probe`). |
| `freed` | Fortresses already free count as just taken the first time you come near (to try it without clearing a new one). |
| `no_alarm` | The waves do not raise the alarm. |
| `radius <m>` | How far from Jin fortresses are read (300). |
| `camp <m>` | How near a group of Mongols must be to a fortress to count as its garrison (80). |
| `hold <m>` | How near you must stay to hold it (150). |
| `delay <s>`, `gap <s>` | To the first wave (45), and between waves (30). |
| `waves <n>`, `size <n>` | How many waves (2) and Mongols in each (4). |
| `kinds <k>...` | Which location kinds are fortresses (0 3 4 5 25: town, farmstead, roadblock, warcamp, castle). |

**Ctrl+F11** writes the list of fortresses near Jin to the log.

What it writes to `tsushimavr.log` (lines start `fortress:`): a list once the world settles after
each load; a line when a fortress comes into range or leaves it; **LIBERATED** and
**RE-OCCUPIED**; each alarm change (normal, ALARMED, CRITICAL); each change in how many of its
Mongols are still standing; each counter-attack wave, and **HELD** or **LOST**.

Limits of this slice:

- Held and lost live in memory for this session only. The map does not change for a lost fortress.
- The waves come out of the fortress's own garrison (where its Mongols first stood). If that
  garrison was never seen or is unloaded, they come from Mongols standing in it, or else from the
  nearest Mongol group within `radius`, alarmed so they come at you. With no Mongols around at
  all there is no wave (the log says so).
- With `counter`, the extra Mongols are added to the fortress's own groups, which the game may keep
  in its save. **Try `counter` on a throwaway save only.** `probe` changes nothing.

## Safety

Every place in the game's code it relies on is checked byte for byte against the supported build
first; if one differs, that part does nothing and the log says why. Reads are guarded. The switch
is listed in the launcher's development list and removed by the uninstaller.

---

Ghost of Tsushima is a trademark of Sony Interactive Entertainment. This is an unofficial,
non-commercial community mod, not affiliated with Sucker Punch, Nixxes, Sony or PlayStation.
