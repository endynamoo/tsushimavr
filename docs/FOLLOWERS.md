# Followers: straw men who go with you

WP6 of [MACRO-LOOP.md](MACRO-LOOP.md) (section 7). **State, 2026-12-28: built and self-tested, never seen in the
headset.** The one thing everything hangs on, whether a person copied from a friendly one is on your side, has not
been seen either; the probe for it is [MACRO-PROBES.md](MACRO-PROBES.md) part 2, whose first run found nobody to copy.
**Today `HireAvailable()` is false for everyone**, and says so: "nobody follows anyone yet".

The owner, 2026-12-18: "We should also start building out the follower system so we can recruit strong ninjas(Legends
Models) and make generic strawmen we can recruit and have follow us on raids, which means if we bring followers so
does the enemy, the more noise you make the more they notice." And 2026-12-22: "Hiring fighters should take food, its
what the strawmen fought for".

| File | What it is |
|---|---|
| `src/game/Followers.h` | the rules: the party, limits, deaths, where each walks, what one does, the slot's file, hiring's reasons (pure) |
| `src/game/FollowerCommands.h` | the four hand commands (pure) |
| `src/game/FollowersGame.cpp`, `.h` | the game side, and the calls the Talk page makes |
| `src/game/FollowerProbe.*` | the probe, separate as before; its answer is remembered for the hiring |
| `tests/followers_selftest.cpp` | the checks |

## In one minute

- A **straw man** is hired in a village for Food. The price, how many will come and how well they hold are
  [MORALE.md](MORALE.md)'s. At most **4**. One who falls is gone for good.
- They walk 2 to 4 m behind you, fight beside you, and obey four gestures of a free hand.
- They stay with the save: each slot has its own party, and loading an older save brings back who was alive then.
- The enemy answers: each one adds heat and bigger waves (`reinforce.txt`), and a place taken with nobody lost earns
  Warband.
- **Legends** (at most 2, and 1 more for each Command perk, 2 at most; wounded for 10 minutes of play instead of
  dead) are rules only. Nothing brings one into play yet.

## The commands

A free hand out in front, **the trigger not pulled**, the grip closed for at least 0.3 s:

| Gesture | Command |
|---|---|
| Palm up or toward you, drawn 12 cm toward the chest | **Follow** |
| Palm facing away, held still | **Hold**: they stay where they stand |
| Pointing, held still (a thin line shows where) | **Attack** the enemy on the line, or go to the place and stay there |
| Palm down, pressed 10 cm toward the ground | **Hide**: behind you as the enemies see it; no attacks |

The buzz and a small banner say it was understood. What keeps them apart from every other gesture is in
[GESTURES.md](GESTURES.md) section 4. With nobody following, no grip is ever read for a command.

## The three answers to the big question

| The copied person | What happens |
|---|---|
| comes out **allied** | They join. The answer is remembered and hiring opens |
| comes out **hostile**, or on no side | They are sent away before they are ever led to you, no Food is taken, that group is not asked again, and hiring closes |
| **nobody** to copy is near | Nobody comes. The game is asked for a friendly group (travellers, then a camp, then ronin); the banner says where it is. Then a rest of 3 minutes |

A friendly person is copied first. With none near, an enemy fighter is copied and turned, unless `friends_only` says no
or one came out hostile before; at least 15 m from the player, bandits and ronin before Mongols, never an Oni or a leader.

**Never a hostile one beside you:** a copy comes out of your sight and at least 10 m from your eyes, beside the person
it was copied from. Its side is read there, again a second after the turn, and every 2 s for as long as they follow.
One that is hostile is put among the enemies farthest off (at least 40 m) if there are any, and let go. If there are
none it stays where it came out, and the log says how far that is. (With `view off` in `zones.txt`, or while the
headset's view is not known, a copy comes out beside its donor however near that is.) One of yours who strikes you twice goes the same way.

**Where the answer is kept:** `tsushimavr_followers.ini` in the game folder: the build of the game, one line for each
kind of donor (`friendly allied`, `turned hostile`), and who saw it (the probe, or a follower). Another build of the
game is a new question. The last answer of each kind counts, and one kind allied opens hiring. Players never run the probe: once the headset has shown it for good, `kProven` in `Followers.h` goes to
`true`, hiring is open for everyone, and a hostile copy then only closes its own group.

**The probe's first run gave the third answer** (bout 411, 2026-12-28, on v0.4.1). The game took both asks, the player
walked to both places, and nobody friendly was there:

```
[09:47:30.189] followers probe: the game put Japanese travellers (encounter kind 0) at (-63628 -595068 3476)
[09:48:19.438] followers probe: looking (51 s): the group is 33 m away ... near now: 0 friendly, 3 hostile, 0 of no side
[09:48:33.300] followers probe: the game put a Japanese camp (encounter kind 1) at (-55702 -579324 3825)
[09:49:50.534] followers probe: looking (142 s): the group is 4 m away ... near now: 0 friendly, 1 hostile, 0 of no side
[09:55:26.812] followers probe: no person was made. ...
```

What the same log says about why:

- **The groups were made.** The systemic spawns' count of rosters went 116 to 124 over the travellers and one group of
  dead (whose rosters are 1 or 2): the travellers' were 6 or 7. Other intervals put a camp's at about 15.
- **Overrun refused nobody in that time:** `peds 461 refused` at 09:46:30 and still at 09:55:35.
- So people were wanted, and either the game's own spawn manager said no, or they came and were not seen. That run could
  not tell: it did not count the dead or kinds it does not know, and it looked only at each group's nearest member, dead
  or not. The next run says it, roster by roster (`GroupWatch.h`; the lines are in MACRO-PROBES.md).
- **Those who staggered enemies at 09:48:27 to 09:48:44 were no allies.** Bandits and Mongols were fighting each other:
  `[09:48:27.042] meleetag: ... by enemy 592A6124000 ... on enemy 592A6160000`, a BanditArcher and a Halberdman by their
  own lines (`ki levels: met 592A6124000 (BanditArcher ...`, `592A6160000 (Halberdman ...`).
- Ronin were asked for at 09:50:05. The game made no systemic spawn from 09:49:48 until the run was over, so they were never tried.

## Where a follower can be copied from, cheapest first

| | Donor | What speaks for it | What does not |
|---|---|---|---|
| 1 | **An enemy fighter near, turned** (built: the probe's word `turned`, and its last resort) | Nearly always there: 1 to 24 hostile groups in 13 of the 14 looks before 09:50 on 2026-12-28. The game's code says it should work (below) | Never yet judged properly in the game. Mongols look like Mongols: bandits and ronin are taken first |
| 2 | **A friendly group the game is asked for** (built) | On the player's side from the start | Came to nobody twice, cause unknown until the next run |
| 3 | **A group already loaded: a village's own people** | overrun refused 461 of them by 09:46 and 1065 by 10:06, each one a member the game itself had allowed | Villagers: no weapon, so vendors and companions, not fighters. Needs the villagers' fix in overrun |
| 4 | **A zone of kind 0 or 11** (`zones.txt`) | Can be put at a chosen point | The very same swap as 2, so the same result until its cause is known |
| 5 | **A team id of their own** (JUTSU.md 3.2(b)) | | Not needed, and it would do harm (below) |

**Why 1 is open after all.** JUTSU.md 3.2 and the macro plan ruled Mongol donors out by bout 384. Two things were wrong:

- *The reading was too early.* All six clones were judged in the image they were turned in
  (`[08:56:25.913] ... Turned: ...` and `[08:56:25.913] ... now: ... hostile to Jin`): the second's wait counted from the
  ask, not from the turn. And the game keeps each pair's answer until its table is rebuilt [static: `+0x954430`'s
  entry, valid byte `+0xC`, cleared by `+0x94C280` only], so the answer read was the one asked for a line earlier.
- *The team id is not a side* [static: `+0x955440`]. Two people of different team ids have **no relation at all** (0). Of
  the same team id, the faction decides: the same one is allied (1). The hero and the Mongols are both of team 0 (the
  game called a team 0 Mongol hostile to the player, and it can only do that within one team). A
  clone turned to faction 0 and Buddy, in a Mongol group, should come out allied to the player and hostile to the group.
  The id is also not shared data: `[person+0x3E90]+0x28` is the live roster (`IntroHorde.h kMemberRoster`), so `+0x24C` is
  that one group's own field.

What stays open for a turned one is the blows: the damage side is another byte (`[person+0xB8]+4`), which nothing is
known to change. The probe's two RESULT lines answer it. Until then the mod itself counts a follower as an ally wherever
it lists enemies (`followers::Owns`).

## A body is not a follower

A person of the mod's lives only as long as the group they were copied from. The game unloads a group you leave far
behind, and every group at a load; bout 407: `spawn: roster 00000576DF020500 (encounter 00000576DEE7F000) ended: 4 of
our 4 person(s) of its group ended with it`. So:

- A body that goes with its group is **no death**. The party keeps them, and they are made again from the next friendly
  group: 5 s of play after a load, 3 s after an unload.
- **With no friendly group near, they are away.** This is the weak point: on a long ride they will drop out and come
  back only where friendly people are. While anyone follows, overrun lets the friendly groups through everywhere, not
  only in freed regions as MACRO-LOOP.md 7.2 had it.
- Only somebody still there and down has fallen.
- Members are let go only through `spawnsys::Release` (freeing one crashed in bout 241; defeating one, in crashes 1 to
  7 of SPAWN-NEVER-APPEARS.md). One you send home stays in the world where they stand.

## For the Talk page

`FollowersGame.h`; every call from any thread.

| Call | What it gives |
|---|---|
| `HireAvailable()` | `{ok, why}`, `why` one line for the player. **Ask it each time the page is drawn:** asking is what makes the game's thread look who is near. The first answer is "asking around", the next one within a second |
| `Hire(village, count)` | returns at once: `ask` 0 and `why`, or `asked` (how many were sent for) and `price`. People come 5 to 60 s after you are back in play |
| `LastHire()` | the same record as it fills: `came`, `hostile`, `failed`, and `over` when everyone has an answer |
| `ListenHires(f)` | `f(hired)` on the game's thread when it is over (the banner is shown already) |
| `PartyCount()`, `PartyMost()`, `Fallen()` | `Dialogue.h Facts` `party`, `partyMost`, `fallen` |
| `Dismiss()` | everyone home |

**The page must never take the Food itself**, nor call `HireFrom`: that is done here for each one as they arrive allied.

## Orders in a fight

- **Follow:** with an enemy within 12 m they are left to the game's own fighting, as far as 25 m from you. One who does
  nothing for 4 s with an enemy within 3 m is asked to strike.
- **Attack:** they go to the enemy and are asked an attack every 2.5 s (the call Ghost Host's clones were built for).
- Under 35% health (Worn villages 50%, Wary 41%, Loyal 29%) one falls back to you and strikes no more.
- More than 40 m behind, or stuck for 6 s, they are put behind you, out of your view.

## Switch

`followers.txt`, shipped `on`. Words: `off`; `no_gestures`; `friends_only` (no enemy fighter is turned); `villagers`
(villagers may be copied too: they follow and cannot fight). For testing, each time the word comes in while the game runs: `hire` (one straw man at once, no village,
no Food, and no answer needed first) and `dismiss`.

## Headset test (6 steps)

Run the probe first, with `probe turned` (MACRO-PROBES.md part 2): it needs only enemies 15 to 150 m away. If it says
hostile, only steps 1 and 2 are of use. Nothing is written to the game's save.

| | You do | You should see | In the log |
|---|---|---|---|
| 1 | Within sight of a few enemies, 20 to 100 m off, unseen by them. Add the word `hire` to `followers.txt`, save, then **turn your back on them** | "Someone is on the way" | `followers: one sent for: a copy of person ... asked (an enemy fighter turned, archetype 47 BanditSkirmisher ...` |
| 2 | Wait up to a minute | "One fighter is with you", and somebody walks up behind you | `followers: person ... came 23 m from you: ... the game says ALLIED to you`, `... one of yours`, `number 1 JOINS`. Hostile: `NOT one of yours: sent away` |
| 3 | Walk 50 m, turn round, stop | They are 2 to 4 m behind. Do their feet slide? Do they get stuck? | every 30 s `followers: 1 here: 1 here FOLLOW (hits ...)` |
| 4 | Left hand: palm out (they stop), walk off, beckon (they come), palm down | a buzz and "Hold", "Follow", "Hide" | `followers: the left hand: palm out: Hold (0.31 s)`, `followers: HOLD: 1 told` |
| 5 | Point at an enemy 15 m off and close the grip. Then fight beside them | the line, "Attack", they go and strike | `followers: ATTACK 1 -> ...`, `number 1 strikes at ...: attack ... the game took it`, `hits on enemies 2` |
| 6 | Save, load that save, wait 5 s near friendly people | they are back | `followers: load 2: read beside the book: 1 in the party`, `number 1 is back` |

Tell the coordinator too: did any everyday grip (a weapon, a gadget, a jutsu) turn into a command, or a gesture not
come? The log has a line for each refusal of a hand that made one of the shapes:
`followers: the left hand: point, no command: something to take is in its reach ...`.

## What is a guess

- That a copy, of a friendly person or a turned enemy, is allied, fights, and is fought. Never seen; for the turned one
  the game's code says allied, and says nothing about the blows.
- That a led person walks. No log on hand shows one: bout 384's clones were all sent away (`5 made, 4 not, 0 attack(s)
  asked, 0 taken by the game`), so neither the lead nor the attack ask has ever run on anybody.
- That Japanese travellers, a camp or ronin give friendly fighters at all: two were asked for on 2026-12-28, and nobody
  friendly was there.
- That putting a living person somewhere again is safe (the probe tries it).
- Every number of `Followers.h Tuning`, the gestures' distances, and the friendly people let through everywhere.

## Not built

- Legends in play, their trial, and the Command and Rally perks (nothing reads the gear's totals for them yet).
- Hide does not look for real cover, and nobody crouches: no way to make one is known.
- Commands from the saddle: on foot only.
- Seasoning (`Warband`) is counted and saved, and changes nothing.
- The recruiter's Warband discount: Morale.h has no number for it.
