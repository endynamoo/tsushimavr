# Fortresses: take, hold, spread

**Status (2026-12-08): the first slice is built, NOT run in the game.** Branch `feat/fortress`;
re-occupation (below) on `feat/fortress-reoccupy`.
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

Off without the file. The mod ships it as `probe reoccupy` (2026-12-09, "ship everything on";
`ShippedDefaults.h`). Put `fortress.txt` in the game folder:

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
| `camps` | Read only (research probe): after each load and on Ctrl+F11, log every streamed-in encampment by its mission and the camp Jin stands in ([CAMPS-AND-FORTRESSES.md](CAMPS-AND-FORTRESSES.md)). |

**Ctrl+F11** writes the list of fortresses near Jin to the log.

What it writes to `tsushimavr.log` (lines start `fortress:`): a list once the world settles after
each load; a line when a fortress comes into range or leaves it; **LIBERATED** and
**RE-OCCUPIED**; each alarm change (normal, ALARMED, CRITICAL); each change in how many of its
Mongols are still standing; each counter-attack wave, and **HELD** or **LOST**.

Limits of this slice:

- Held and lost live in memory for this session only. A lost fortress is re-occupied on the map
  (see "Re-occupation").
- The waves come out of the fortress's own garrison (where its Mongols first stood). If that
  garrison was never seen or is unloaded, they come from Mongols standing in it, or else from the
  nearest Mongol group within `radius`, alarmed so they come at you. With no Mongols around at
  all there is no wave (the log says so).
- With `counter`, the extra Mongols are added to the fortress's own groups, which the game may keep
  in its save. **Try `counter` on a throwaway save only.** `probe` changes nothing.

## Re-occupation: fight the same camp again (`reoccupy`, 2026-12-08)

**Built, NOT run in the game yet.** For testing: liberated camps go back to the Mongols, so the same
camp can be fought over and over. These words **change the game's own progress (its task graph),
which the game saves**: back up the save folder first.

| Word | What |
|---|---|
| `reoccupy` | Once per load (and at once when the word is added): every liberated farmstead, roadblock and warcamp is put back under Mongol control. |
| `always` | (implies `reoccupy`) A camp you free is re-occupied again `again` seconds later (120), or as soon as you are `away` metres from it (200); never while a counter-attack for real is still running. |
| `again <s>`, `away <m>` | See `always`. |
| `skip <id>...` | Never these camps (the id the log prints, `0x...`). |
| `restore` | Once per load: put back everything `fortress_changes.txt` records, then take the word out. `reoccupy` and `always` do nothing while it is there. |
| `probe` | With any of these: only log what would change. |

With `counter` (for real), a fortress **LOST** to its counter-attack is re-occupied the same way.

**What makes a camp occupied** (read from the game's code and the owner's dumps, and confirmed by a
read-only look at the running game): a map location has two occupation missions, an
"Occupied" one (the liberation) and a "NotOccupied" one (an Ambient mission: the freed camp's life).
The map shows the one whose state is most in play (Active, then Available, Locked, Complete,
Unavailable; a tie goes to the Occupied one) and reads *occupied* when that is the liberation and it
is not complete. A liberated camp: liberation Complete, Ambient mission Available or Active (or none).
An occupied one: liberation not complete, Ambient mission Unavailable (or none).

**What `reoccupy` changes**, through the game's own state request (as its tester loadout uses it):

1. the camp's liberation mission: Complete -> **Available**;
2. two seconds later, only if that took: its Ambient mission (Available or Active) -> **Unavailable**;
3. two seconds later the log says whether the map now reads the camp occupied.

Each change is appended to `fortress_changes.txt` in the game folder (the uninstaller removes it);
`restore` requests each task back to the state it had (liberation Complete, Ambient Available).

**What it never touches:** anything but farmsteads, roadblocks and warcamps; a camp whose liberation
mission is not that kind's own camp mission (the mission kind the game stores with it: Warcamp,
Farmstead, Roadblock). **Towns and castles are left**: their occupation missions are story (Gold) or
side-tale (Silver) missions. Also left: a camp the story freed without its liberation, anything shared
with another location, anything not read for sure; every one is logged with why.

**Unknown until the first run:** whether the garrison comes back (the camp's objects come with the
liberation mission becoming available, by the research; dead rosters are also saved), whether the
game completes the mission again at once, and whether a story mission that waited on a camp's
liberation is locked again until it is freed (or restored). Restoring completes the liberation
again, which may hand out its reward again.

## Raids (0.2c)

Raids ([RAIDS.md](RAIDS.md), `raids.txt`) reuse this loop: a raid's counter-attack starts on the
raided place with its own numbers and for real whatever this file says (`StartRaid`), and a lost
raid's camp is re-occupied as above (`RetakeForRaid`), through the task graph's gate. With
fortress.txt off, the reader still runs for a raid, and only the raid's lines are written.

## Safety

Every place in the game's code it relies on is checked byte for byte against the supported build
first; if one differs, that part does nothing and the log says why. Reads are guarded. The switch
is listed in the launcher's development list and removed by the uninstaller.

---

Ghost of Tsushima is a trademark of Sony Interactive Entertainment. This is an unofficial,
non-commercial community mod, not affiliated with Sucker Punch, Nixxes, Sony or PlayStation.
