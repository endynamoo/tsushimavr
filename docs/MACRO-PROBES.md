# The macro loop's two probes: one headset session, under 10 minutes

WP0-A of [MACRO-LOOP.md](MACRO-LOOP.md) section 9. **Untested in the headset.** Two questions decide how
the economy, the followers and the vendors are built:

1. **Craft bank:** can the mod give and take the game's own craft items through the game's own function,
   with the HUD following, and do the numbers survive a save and load?
2. **A friendly person:** can the mod put a person on your side into the world, do they fight beside you,
   and can they stand still at a spot (a vendor)?

Code: `src/game/CraftBank.h` / `.cpp`, `src/game/FollowerProbe.h` / `.cpp`, `src/game/ProbeAsk.h`;
`tests/craft_bank_selftest.cpp`.

**A probe runs once each time its word comes into its file while the game runs.** A word already in the
file when the game starts does nothing, and saving the file again with the word still there does nothing.
To run one again: take the word out, save, put it back, save. The files are in the game folder
(`GhostOfTsushima.exe`'s); the mod looks at them twice a second. Each step also shows on the banner in the
headset, starting with "Probe:".

## Before you start

- Start the game as usual and load your mod save. Have at least 1 Supplies (Steel or another material too,
  if you can).
- `zones.txt` and `overrun.txt` as shipped. No fight near.
- Somebody at the desk types the words, or use the desktop view.

## Part 1: the craft bank (about 3 minutes)

| Step | You do | You should see |
|---|---|---|
| 1 | Stand still in the open. Put the line `probe` into `economy.txt` (make the file if there is none) and save | "Probe: copying the save first", then "Probe: Supplies 93 to 103, Steel 4 to 14" (your numbers) |
| 2 | **Look at the game's own Supplies counter** as it changes, then at the pause menu's Gear or Materials page | the higher numbers, in the game's own UI |
| 3 | Wait for "Probe: saved. Now load the newest save", then load the newest save from the menu | the world again |
| 4 | Stand still for 5 seconds | "Probe done: kept by the save, put back" |
| 5 | Look at the counter once more | the numbers from before step 1 |

**Tell the coordinator:** did the game's counter show the new number in step 2 (the log can't see that),
and the old one in step 5?

**Log lines** (`tsushimavr.log`, all start with `craft probe:`):

| Line | Means |
|---|---|
| `craft bank: ready: the game's craft adjust found +0x8E26C0 ...` (at the start) | the game's code is as expected. `NOT ready`: the probe will do nothing |
| `the save folder is copied to ...\backup-<time>\<id>\` | the copy to go back to. Without it nothing is changed |
| `before: Supplies (kind 42): count 93, the most 9999, the horse's 0` | what was read. Nothing is added that would not fit under "the most" |
| `Steel left alone: the player has none yet ...` | your save has no Steel; another material you do have stands in for it |
| `Supplies 93 -> 103 (asked +10 of the game's own adjust): TOOK it` | **the function works for this kind.** `REFUSED it`: it does not, nothing changed |
| `the game wrote auto.sav, 1.2 s after the items came: load it now` | the game saved by itself |
| `after the load Supplies reads 103 (93 + 10 expected): the added items SURVIVED ...` | **the save keeps it** |
| `Supplies 103 -> 93 (asked -10, after the load): TOOK it` | taken back exactly |
| `RESULT: the game's adjust takes back: YES; the numbers after a save and load: KEPT; put back: all of it` | **the pass** |

**Undo.** Normally there is nothing to undo. Otherwise:

- No load within 10 minutes, or `probe` taken out of the file: the items are put back by themselves.
- The game closed in between: the next start says `OWED from the last run`. Load that save and write
  `probe_undo` into `economy.txt`. The record is `tsushimavr_craft_probe.ini`.
- `NOT taken back: ... this save does not hold the added items`: an older save was loaded, and nothing is
  taken from it. Load the newer one and write `probe_undo`, or, if no save holds them, `probe_forget` (this
  only drops the record).
- Last resort: with the game closed, copy the backup folder's `<id>` over the save folder's `<id>`.

## Part 2: a friendly person (about 6 minutes)

Best place: **open flat ground beside a road near a freed village**, no enemy within 100 m, but a place with
enemies within a minute's walk.

| Step | You do | You should see |
|---|---|---|
| 1 | Put `probe` into `followers_probe.txt` and save | "Probe: looking for a friend" |
| 2 | If nobody friendly is near, the mod asks the game for a friendly group. Every 10 s the banner says "friendly group 120 m to your left": **walk towards it**, to within about 40 m | people of the game's own |
| 3 | Stop when it says "a friend is coming" | then "allied to you", or "hostile, sent away" (the end: that is an answer too) |
| 4 | "Standing for 60 seconds": a person is put 2.5 m in front of you. **Stay, watch them, don't fight** | do they stand, face you, look natural? Do their feet slide? |
| 5 | "Cut them twice, then find enemies": cut them twice with your sword | no harm to them, if the answer is good |
| 6 | Walk to enemies and fight beside them for a minute | they come along; do they fight? |
| 7 | "Probe over: ..." | they are let go |

Take `probe` out of the file at any time to end it.

**Log lines** (all start with `followers probe:`):

| Line | Means |
|---|---|
| `near: person ..., 23 m, kind ...: team .. faction .. ; the game says ALLIED to you: FRIENDLY: can be copied` | somebody of the game's own on your side: the donor |
| `no friendly person near: the game is asked for Japanese travellers (encounter kind 0) ...` | the next group the game draws is made this kind. After it: a camp (1), then ronin (11) |
| `the game put ... at (x y z)` | the group is there. `waiting for the game to draw a group` can last a minute or two |
| `person ... came: team .. ; the game says ALLIED to you` | **the copy has the donor's side** (the Mongol copies of bout 384 said `hostile`) |
| `RESULT side: ... to the nearest enemy they are HOSTILE, and he to them HOSTILE; the mod's blade passes them by` | **followers can exist** |
| `RESULT standing: YES ... (most 12 cm off the spot, most 8 deg off, turned back 0 time(s), 0 attack(s))` | **vendors can be people** |
| `RESULT fighting: YES: hits landed both ways` | followers fight. `HALF` and `NO` say which way is missing |
| `RESULT your sword: no hit of yours landed on them ...` / `it HURTS them` | read it with whether you did cut them |
| `no person was made. What was near at the end: ... Missing: ...` | no friendly donor came: what was near instead, and where one is likely |
| `let go: member ...: left in its roster as it is` | the end. **The person stays in the world** until the game takes its group away (you far off, or a load) |

**The first run (bout 411, 2026-12-28) found nobody:** [FOLLOWERS.md](FOLLOWERS.md). Since then:

- **`probe turned`** looks for no friendly one: an enemy fighter 15 to 150 m away is copied and turned at once. Stand in
  sight of a few enemies who have not seen you. Without the word this is the last resort, when every friendly group
  came to nobody. The steps after it are the same. **Run this one first:** it needs no group and decides the most.
- Each group the game places is followed, and says why nobody came:

| Line | Means |
|---|---|
| `the group placed (encounter kind 1): 15 roster(s) started ...; 24 member(s) wanted: 0 allowed, 24 refused by the game's spawn manager, 0 by overrun ...: the game's own spawn manager refused everyone` | the answer in one line, every 10 s |
| `roster ...: wants 2: 0 allowed, 2 refused by the game (first kind ..., its character NOT LOADED) ...` | each roster, when the next group is asked for and at the end |
| `person ... of it: a person, archetype 14 PedMale, health 100; team 0, faction 0, side 1; the game says ALLIED to you` | the first eight who did come, whatever the donor search made of them |
| `... NOT in the mod's list` | its people cannot be donors: the mod keeps 128 rosters and let this one go for a newer |
| `nobody friendly: an ENEMY fighter is copied and turned (the last resort)` | the turned one begins |

**Undo.** Nothing is saved by the mod. Load any save and the person is gone. `overrun` takes the friendly
people out again by itself (`the follower probe is over`).

**Other words** in `followers_probe.txt`, beside `probe`: `japanese`, `camp` or `ronin` asks for only that
group; `noseed` asks the game for none and uses only who is already near.

## What each answer decides

| Result | Then |
|---|---|
| Craft bank passes | `CraftBank.h kProven = true`; the economy pays with `craftbank::Adjust` |
| A kind is refused, or the save does not keep it | the economy keeps its items in `craftbank::Ledger`, shown beside the game's |
| Allied, stands, fights | WP6 (followers) on friendly donors; vendor people (VILLAGES.md step 6) |
| Allied, does not stand | followers yes; vendors stay marked points |
| A turned enemy comes out allied | followers come from any enemy near; friendly groups are only nicer to look at |
| Hostile, friendly or turned | read `+0x955440`'s answer by its parts for that pair (team, faction, the relationship rows) |
| Nobody friendly came | the group lines say who refused them |

## What the probes rest on

[static] read in the exe of build v1053.9.1110.1020; [live] seen working in a log; [guess] not checked.

| What | Where | Evidence |
|---|---|---|
| The craft adjust `(hero, kind, delta, reason, flag, spill)` | `+0x8E26C0`, signature `CraftAdjust` | [live] for the gadgets (kinds under 19), [static] for the rest: no upper limit on the kind |
| It cuts a count down to the hero's most when adding, even one already above | `+0x8E276F..+0x8E2793` | [static]; so the mod never asks for more than fits |
| The hero's most per kind | hero `+0x40D8 + kind*4` | [live] for ammo, [static] for materials |
| The setter: a kind test (`+0x6C3FF0`), the count, "save changed", an autosave request, event 0x7B | `+0x52C970` | [static]; the write itself [live] |
| The first item of a kind sets its "found" flag, which is not undone | setter `+0x52CA25..+0x52CA41` | [static]; so kinds you have none of are left alone |
| The count read back | the getter's path `+0x8E3B80`, signature `CraftCountGet` | [live] (the Equipment page's Supplies 93) |
| The horse's count of a kind | the bank's `+0x114 + kind*4` | [static]; must be 0, else the kind is left alone |
| The relationship answer | `+0x69CBD0`, bytes checked at start | [live], bout 384 |
| The team id comes with the roster | `[[person+0x3E90]+0x28]+0x24C`: the live roster's own field | [live], bout 384 |
| Different team ids: no relation. The same: the faction decides, equal is allied | `+0x955440` (`+0x95556D`, `+0x955636`) | [static] |
| A pair's answer is kept until the table is rebuilt | `+0x954430`'s entry `+0xC`, cleared at `+0x94C38E` | [static] |
| A person made in a roster and placed | `+0xB4BA50`, `+0x93F2E0` | [live] |
| Placing a living person again, to turn them | `+0x93F2E0` | [guess]: the same call, not yet used on somebody already standing |
| A group of another kind in a drawn group's place | the systemic manager's `+0x9FD696` | [live] for an outpost and Oni groups; [guess] for the friendly kinds |
| Encounter kinds 0 and 1 are on your side | the kinds' names | [guess] |
| Encounter kind 11 (ronin) is on your side | the kind's name | [guess], and doubtful: the game's wandering ronin may well be enemies |
