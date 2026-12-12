# Why the mod's members never appear (2026-12-10, fix/spawns-never-appear)

> **Status (2026-12-10):** 🟡 the fix is built and in testing (README: the groups' extra members finally appear). Crash 13 and its guard are below (on main from fix/spawn-crash13-main).

The owner, playtesting test/combined-2026-12-10: "I am still not seeing the correct number of
spawns." Tags: **[live]** read from the game's log, **[static]** read from the player's own exe
(build v1053.9.1110.1020, read only, our own disassembly), **[inferred]**, **[untested]**.

## The evidence

- Today 13:42 [live]: `by caller: groups ... (made 138, appeared 0, died 0, never appeared 116);
  oni ... (made 38, appeared 0, ... never appeared 35)`. Yesterday's bout 256 log the same
  (`made 24, appeared 0`). No session's log has ever had a non-zero "appeared".
- Every one of today's 360 retirements reads `did not appear in 12 s: defeated in its roster by
  the game's code`. That branch is taken only when the member's person (`+0x70`) is 0
  (`horde::WhatOfUnspawned`): the "appeared" detection is not what fails, the member really has
  no person [live].
- Every `why member ... never appeared` line (360 of 360) found "a member that appeared" in the
  same roster: the roster's own members had their people, ours did not [live]. Ours: `+0x78 17,
  +0xC7 0`; theirs: `+0x78 27` or `19`, `+0xC7 1`. `+0x78` is a flags word the member builds from
  its person (`+0x945AA0`: 0x11 with no person, 0x13 with one, more bits from the person's
  state) and `+0xC7` is set by `+0x9457A0` (whether the roster is in its encounter's list),
  which the roster's update runs for its members; neither is a cause [static].
- "The spawn manager may spawn its kind now: yes" in every line: MaySpawn is not it [live].

## Root cause [static, high confidence; the headset settles it]

**Making a member does not make a person.** The mod's path is the roster start's loop (MaySpawn
`+0xB93120`, MakeMember `+0xB93BC0`, AddToList `+0x5F5970`), but in the game that loop only
makes the roster's bookkeeping. The people come from somewhere else:

1. MakeMember (`+0xB93BC0`) only allocates the 0xE0-byte member and runs its constructor
   `+0x945020` (fields, `+0x78 = 0x11`, the global member list `+0x34E8E00`). It queues nothing.
2. After its loop, the roster start (`+0xB4AA4A..+0xB4AAE6`) makes a 0xA0-byte object (vtable
   `+0x126E408`) from the roster's spawn data (`roster+0x198`), links it to the roster
   (`+0xB4D0B0`) and keeps it at `roster+0x208`: the group's one spawn request.
3. When the people of that request exist, the roster's callback `+0xB4A530` (its interface
   vtable `+0x126E730`) gets the array of people and gives **person i to member i of the list**
   (`roster+0x220`), binding each with `+0x6A01B0` (person `+0x3E90` = member, then member
   `+0x946480`, which sets `member+0x70`).

The request is made once, at the start, for the members that exist then [static]. A member the
mod adds later is in no request, so no person is ever made for it, and after 12 s it is retired
[inferred, high: it fits all 360 retirements of today and every "appeared 0" since 2026-12-08].
The "tested triple" of 2026-12-08/09 was tested for crashes only; INTRO-HORDE.md has had
"whether late roster members spawn their person at all" as untested item 1 since 2026-12-04.

## The game's own call that makes one member's person [static]

- **`+0xB941B0(manager, member, 1, 1)`** makes the person of one member now: it looks the
  member's kind up (`+0xB93AD0`, the kind's character record), instantiates the character from
  the kind's template (`+0x5A3760(template, 0xE = CStep, no transform)`), adds it (`+0x8465D0`
  with the last argument 1) and binds it to the member (`+0x6A01B0`). It returns the person.
- **`+0xB4BA50(roster, index)`** is the roster's "make member *index*'s person": exactly
  `+0xB941B0(manager, list[index], 1, 1)`, then the person's AI `[person+0x1670]+0x29C = -1`.
  Called by the encounter (`+0x8C1057`) and by `+0xA43A21`.
- The script natives use the same call for a member with no person (`+0x89FF0E`, after
  `+0x946470(member, 0)`).
- The template is instantiated **with no transform**: the new person stands at the template's
  own place, not at the group. The mod must place it, as the warp places Jin (PLACE-JIN.md:
  `SetWorldMatrix +0x93F2E0`, then the velocity and spin setters, vtable `+0x178` / `+0x180`;
  the CStep and CStepSwap vtables have the same `+0x160/+0x178/+0x180` slots as CHero) [static].

## The fix (SpawnSystem.cpp, `more_enemies.txt` word `person`, on by default)

After MakeMember and AddToList, the spawn system's next look (`AskPersons`, at most
`kMostPersonsPerLook` = 2 a look, 8 a second, paced like the retirements after bout 267) calls the
roster's own `+0xB4BA50(roster, index)` for the new member (its bytes, the person maker's,
SetWorldMatrix's and the setters' checked at install), then places the person beside a
living member of the same roster (the donor), on the side away from Jin, 1.5 to 3 m off
(`spawnsys::PersonSpot`, pure), with the donor's facing. If no member of the roster has a person
to stand by, no person is asked (logged). `more_enemies.txt` `person 0` turns it off (the old
behaviour: members only).

Every member's story is in the log (at most 12 lines per kind per 10 s, the rest counted in the
summary): `spawn: made member M (caller, faction, roster R, index I)`, `spawn: the game made
person P for member M at (x y z), placed at (x y z), D m from Jin` or why not, `spawn: member M
appeared (person P) after N ms`, and at the timeout `did not appear in 12 s (<why>)` with the
reason from what was tried (`NeverReason`).

## Not the cause: the pools' cooldown lines

`enemies: pool ... spawned (7258): next in 0.5 s ... 2 of 16 live` counts every pool's
cooldown set (`+0x9FD511`, one counter for all pools), logged once a second: about 28 a second
over all pools. It is the game's own systemic pools trying every half second (`more_enemies.txt`
"48": a 48th of the cooldown, half a second at least). Their live counts stay low, so most
attempts make no lasting group, but that is the pools' own spawning (their place checks and
pawn limits), not the mod's members. Left as it is; a separate look if the pools' own groups are
still too few once the members appear.

## Live test (one run settles it)

Deploy, start from the launcher, ride the open world near a camp or a wandering group.

- `spawn: the person path is ready` at start (else the byte checks failed: nothing changes).
- For each member: `spawn: the game made person ...` with an address and a place, then
  `appeared`. The summary's `appeared` must climb with `made`.
- If `the game made NO person` repeats: the kind's template is not loaded (e.g. Oni kinds from a
  Mongol's entry); `person 0` in more_enemies.txt turns it off.
- If people appear but in the wrong place (under the ground, in the air): the placement is the
  part to tune (`PersonSpot`); the log gives the game's own place and ours.
- Crash risk: a new call into the game, made from the camera update's thread (the thread the
  mod's members, hits and Jin's placing already use; the game's script natives make the same
  call from their own). If it crashes at the first person, `person 0` is the way back.

## Live run 1 (2026-12-10 14:49, test/combined-2026-12-10b) and the crash

[live] The person path worked: `the person path is ready`, 28 persons made by the game, 26 of the
groups' members appeared (`appeared ... 250 ms after it was made`), all made at (0 0 0) and placed
beside their group. One Oni member: `the game's person call made NO person`. Then the game
crashed 67 ms after two more appeared: `0xC0000005 at +0xA4B5F8, reading 0x220`, stack
`+0xA4B5F8 <- +0xA628A7 <- +0xA60DBE <- +0x8CD4E9 <- +0x8CCC21 <- ... <- +0x408780` (the main
update). The minidump holds the stacks only (no heap).

What it reads [static]:

- `+0x8CD4E4` is an encounter's update (rbp = the encounter): it takes the encounter's combat
  director (`[encounter+0x710]`, whose `+0x28` is the encounter) and calls `+0xA60DB0` ->
  `+0xA62500` -> `+0xA4B5A0`.
- `+0xA4B5A0` walks `[[director+0x28]+0x740]` (count `+0x748`): the encounter's rosters, and for
  each reads `[roster+0x220]` (its members) with **no null test**. The crash: a null roster.
- The encounter's "rosters spawned and ready" (`+0x8B9430`) does test both its lists (`+0x740`,
  `+0x758`) for null entries and is not ready while one is null: null entries are the game's own
  state for an encounter whose rosters are not all loaded. The game starts the director's walk
  only after that.

Most likely [inferred, medium]: a person made outside the group's own request (and bound with
`+0x6A01B0`, which runs the roster-side init `+0xB4A6F0`) brings its encounter's combat director
into play while one of the encounter's rosters is not loaded (or is unloaded under it while the
mod's people keep the fight going). The game's own request never binds people before the
encounter is ready (`+0xB4A530` ends with `+0x8B9430`).

The fix (fix/spawns-never-appear, second commit):

1. **Ask only into a whole encounter.** A member's person is asked only while every roster of its
   encounter (`roster+0x250`, both lists) is there and is a roster (`EncounterClean`). Otherwise it
   waits (`Ask::EncounterWait`, asked again at the next looks, its 12 s still running).
2. **Settle, then appear; retire when unsound.** A made person counts as appeared only after
   `kSettleLooks` (2) looks in a row in which it is sound: bound to its member
   (`person+0x3E90`) and its encounter whole. Unsound before or after (`Event::Unsound`), it is
   retired by the game's own defeat (`+0x9455A0`; its person falls, nothing freed).
3. **The backstop.** A mid hook at `+0xA4B5F5` (bytes checked, with the continue site
   `+0xA4BA08`): a null roster in the director's walk is passed over (the walk's next roster)
   instead of read. On only with `person` on. The game has about 40 other walks of `+0x740`, so
   the backstop covers the one seen; 1 and 2 are the fix.

Logs: `waits for its encounter`, `retired unsound after N settled looks: ...`, and the 10 s
`spawn: persons` line now counts the encounter waits, the unsound retirements and the
backstop's null rosters (`the director's backstop passed N null rosters (on)`). If the
backstop's count is ever above 0, the state of 14:49 came back and was passed over.

## Live run 2 (15:56-15:59:39, test/combined-2026-12-10c) and the root cause

[live] `tsushimavr.1.log`: the person path ran for 3.5 minutes. By 15:59:34.867: 22 persons made
by the game, 1 made none (an Oni kind), **0 waited for their encounter, 0 retired unsound, the
backstop passed 0 null rosters**: every encounter was whole when its person was asked and while
it settled. From 15:59:18 to 15:59:39 the groups added +2 to a new systemic roster every 0.75 s
(rosters `...4100`, `...4D80`, `...5000`, ... `...7F80`, each "2 of 2 added to the game's 1"):
the pools (`more_enemies.txt` 48: a try every half second) start and drop one-member systemic
groups all the time. Then `0xC0000005 at +0xA49D23, reading 0x220`, stack `+0xA49D23 <-
+0xA47238 <- +0xA627A4 <- +0xA60DBE <- +0x8CD4E9`: the same director, another walk
(`+0xA49CE0`) of `[[director+0x28]+0x740]` with no null test.

[static] What nulls an entry: the encounter's roster lists are **weak pointers**. `+0x8427A0(obj+0x10,
&slot)` registers a slot in the object's list, `+0x842890` takes it out, and the object's end of
life clears every registered slot (the encounter's list, `roster+0x250` back to the encounter,
`member+0x28` to its roster: all such slots). Rosters are counted objects (`+0x7E03F0`: count
`+8`, slots `+0x10`; the last release goes through vtable `+0x10`, `+0x7E0560`). The roster's end
(`+0xB4AE80`) lets its members and its spawn request (`+0x208`) go; its destructor (`+0xB496F0`)
unregisters its own slots.

Root cause [inferred, high: it fits both crashes, the 0 counts above and the weak lists]: a group
the pools drop takes its own people with its spawn request, and its rosters die. The mod's persons
are not the request's: they stay, and with them the encounter and its combat director (the game's
own people never outlive their rosters, so the director never meets a dead roster). The director
then walks slots its dead rosters left null. Any of the ~40 walks can be the one, so no single-site
backstop is enough.

The fix: **the spawn system holds a reference on every roster it made a person in**
(`RosterHolds`, 128 at most; full: no person asked, `Ask::NoHold`). A held roster can end (its
members and request let go, its list emptied) but does not die, so the encounter's slots stay
valid and the director's walks read an empty roster. It is let go (`MayLetGo`) once no member of
ours is in it and its encounter no longer lists it, or is gone (`roster+0x250` is itself a weak
slot, cleared when the encounter dies). The 10 s line: `rosters held N (T taken, L let go, F NOT
held)`; each let-go is logged.

Not done yet: the mod's persons whose group was dropped stay in the world (alive, fighting, and
holding their encounter) until they are killed. A follow-up can defeat those far from Jin.

## Crashes 3 and 4 (16:00:54, 16:02:18; 022d0082, persons on) and the design change

[live] Both times, in one look: first `a oni member ... did not appear in 12 s (the game's person
call made NO person): defeated in its roster by the game's code`, then 1-3 ms later SEVEN `a
groups member ... retired unsound after 2 settled looks: its encounter has a roster not loaded`
(seven different rosters: one shared encounter), each defeated with `+0x9455A0`, then the crash at
`+0xA49D23` 105 ms and 97 ms later. Crash 1 (14:49:18.544 Oni retire, crash 18.864) and crash 2
(15:59:34.867 Oni retire, crash 39.824) had the same Oni retirement before them.

[static] `+0x9455A0` on a member with no person goes to `+0xB4AB00` -> `+0xB4AB10(roster,
member, 3)`: the member's state 3, then the roster's recount `+0xB4DBF0` (it counts its members'
states, `+0x945730`, and sends the roster's events, `+0x4E5580`). [inferred, high] The Oni host
roster's last undefeated member was ours: the defeat made the roster defeated, the game ended it
and it died, its slot in the shared encounter's list went null in the same look (the seven saw
it), the seven defeats kept the director busy, and its next walk read the null. Before the person
path (360 retirements, no crash) no person of ours kept that encounter's director walking.

The design now:

1. **Hold the whole encounter.** When a person is made, the spawn system takes a reference on its
   roster and on every roster its encounter lists (both lists), and each look on any roster such
   an encounter lists later. A roster of an encounter with our people can end but not die, so no
   slot goes null. Let go when no member of ours is in it and no encounter lists it (or its
   encounter is gone). 256 at most; no room: no person.
2. **Never the game's defeat while the encounter is half loaded.** An unsound person is told once
   and kept (no defeat). A never-appeared member whose encounter is half loaded is not retired; it
   waits, and after 60 s it is left to the game as it is (forgotten, not defeated).
3. **One retirement a second at most** over all callers (`RetireDue`), besides one a look.
4. **Ask into a stable encounter only.** A person is asked only once its encounter has been whole
   for 3 s without a break (`StableFor`); members are still made as before (no person: harmless,
   the 360 of the first runs).
5. The backstop at `+0xA4B5F5` stays (one site only; the holds are the fix).

## Crash 5 (16:14:53, e4720deb) and the Oni kinds

[live] The holds worked (`rosters held 11 (11 taken, 0 let go, 0 NOT held)`, 0 unsound, the
backstop 0). 20 ms before the crash, in one look: a person made for an Oni member (`oni, roster
...CB900, index 3`, an OniBrute, the red sky starting) and its sibling's call `made NO person`.
Earlier, at 16:13:57, a groups member's call `faulted` (2 faults in the run). Every one of the
five crashes had an Oni member of a host roster just before it.

[static] The person maker's failure paths (`+0xB941B0`) look clean: no record (`+0xB93AD0`
returns 0) returns before anything is made; an instance the template cannot make is destroyed
by `+0x5A37D5` (`+0x9D5FD0`) and nothing is bound. A fault, though, leaves whatever it had done
half done, and the SEH around the call only hides it.

What differs for the Oni is what the game's own request never does: an Oni group's member is a
Mongol entry with its kind replaced (OniGroups.h, `Request::kind`), made in a Mongol host roster
of the game's. The game makes people only of a roster's own entries. [inferred, medium] An Oni
character in a Mongol roster and encounter is a state the game never makes.

The rule now (`PersonAllowed`, `Bans`):

- A person is asked only for a kind that is one of its roster's own entries' kinds (`OwnKind`,
  `[roster+0x28]` entries); an Oni member of a host roster gets none (`Ask::NotOwnKind`): the
  Oni groups' members are members only again, as before the person path.
- Only for a kind whose character record (`+0xB93AD0(manager, kind, 1)`, bytes checked) has the
  template the maker would use (`+8`, or `+0x10` when `member+0x68` is 1); else `NoTemplate`.
- A kind or a roster whose call made none or faulted is never asked again (`Bans`); two faults
  turn persons off for the run.

(4) The Oni groups have no rosters of their own: they use host rosters of the game's
(OniGroups.h) and never touch an encounter's lists. Their members were what was retired before
crashes 1 to 4 and made before crash 5; with the rule above they get no person, and their
retirement cannot null a slot of an encounter with our people (the holds).

## Crash 6 (16:24:43.109, e95a2c05): +0x8CCC1B, reading 0x270

[static] `+0x8CCBC8..+0x8CCC26` is the game's walk of **all its encounters** (a linked list, head
`+0x34D8D50`, next `+0x670`): by the encounter's state `+0x5A8` it calls its vtable `+0x270` or
`+0x268`. `rax = [rcx] = 0`: the encounter at `rcx` had no vtable: destroyed while still in the
list. It is not the roster walk of crashes 1 to 5, and no roster index is involved: `6 of 8
added to the game's 4` is only the mod's own count (the roster's list grows; its request's
callback `+0xB4A530` gives person i to member i only for the people it made, so members past
the roster's own entries are never written over). No overflow, so no cap per roster.

[live] The context: Jin was down (`spirit: death is final: the game's revive refused`, every
~8 ms) and the world map screen was going (`game menu: screen 36 WorldMap: hidden`): the game was
on its way out of the world. In that same look the mod made two persons, defeated a never-appeared
member (`no person was asked`: the 2-a-look queue had 31 waiting) and added two more members to
that same roster. [inferred, medium] An encounter torn down by the game's death path while the
mod was still calling into it, or holding its people in it.

The rules now:

- **Calm** (`Calm`, `kCalmMs` 3 s): persons, defeats, letting rosters go and the background
  callers' new members happen only while the game is in play and Jin lives, and 3 s after that
  came back. Otherwise new members wait (`Refusal::Paused`), never-appeared ones wait.
  Event-driven callers (fortress wave, clones, spirit, yard) are as before.
- **No defeat in a held roster** (`DefeatUnappeared`): a never-appeared member of a roster the
  mod holds (an encounter with our people) is forgotten and left in it as it is, never defeated.
- **No member added to a roster just retired from** (`BusyRosters`, 2 s, `Refusal::RosterBusy`).
- The 10 s line says `in play` or `PAUSED`, and counts the never-appeared left (not defeated).

## Crash 7 (16:37:08.743, cab40329) and the end of the game's defeat for never-appeared members

[live] `oni: group 2: an Oni member never appeared (retired in its roster; 1 of 2)` at
16:37:07.367 and `2 of 2` at 08.374, two group persons made at 08.620 (encounter whole for 3 s),
the crash at `+0xA49D23` 120 ms later. The 7th crash with an Oni member of a host roster retired
(or made) just before it. The Oni groups' "retired in its roster" line is their reading of the
spawn system's own never-appeared note: the defeat was the spawn system's (`DefeatUnappeared`
only spared held rosters, and an Oni host roster with no person of ours was not held). The
other callers (clones, the spirit dog, the yard) retire through `spawnsys::Release`, which
defeated a member with no person the same way. Nothing else in the mod calls `+0x9455A0`.

The rules now:

- **No member of a foreign kind is made** (`KindAllowed`, `Refusal::ForeignKind`): a request
  whose replaced kind is none of the roster's own entries' (the Oni groups', the towns' Oni,
  legends `spawn`) is refused. The Oni groups take it as a refused kind (the other kinds go on,
  all refused: no group fills); the towns make Mongols in their place. The Oni wait for
  rosters of their own (feat/oni-own-groups).
- **No never-appeared member is ever defeated by the game's code**, held roster or not, from
  any caller (`DefeatUnappeared` is false; `Release` of a member with no person forgets it). It
  is left in its roster as it is. Cost: a roster with such a member may not count as defeated (a
  camp's "rosters defeated" could wait on it); with persons on, most members get their person.

## No defeat at all, and the cleanup of the members let go (the owner, 2026-12-10)

- **One way to let a member go: `LeaveMember`.** No member is retired through the game's defeat
  (`+0x9455A0`, or `+0xB4AB10` with state 3) by any caller: never-appeared ones, a clone sent away,
  the spirit dog, the yard. The member is forgotten and left in its roster's list; the log says
  `spawn: member M left in roster R (never defeated through the game)`. No other code of the mod
  calls the defeat (MoreEnemies.cpp only checks its bytes).
- **The cleanup** (`LeftMembers`, `ClearFromList`): (a) when the game ends a roster (its end
  `+0xB4AE80` lets every member of its list go, ours too; the mod's end hook calls
  `spawnsys::RosterEnded`), the members the mod left in it are counted as cleared and dropped from
  the bookkeeping. (b) a removal from a roster's list (Jin over 250 m away, no person of ours in
  it, its encounter gone or idle, calm) needs a call of the game's that takes one member out
  without recounting or ending the roster: the roster's code has none (only its constructor
  `+0xB4918C` and its end `+0xB4AF06` write the member count `+0x228`), so `kHaveMemberRemove`
  is false and (b) never runs. The 10 s line: `spawn: cleanup: N forgotten members cleared (M left
  for the game to unload; ...)`.
## Oni groups of their own (feat/oni-own-groups, 2026-12-10)

The rule of e95a2c05 (persons only of a roster's own kinds) left the Oni groups invisible again:
their members were Mongol entries with an Oni kind in a Mongol host roster. The owner wants them on,
so the Oni now get rosters of their own, made by the game.

### What the game does [static, from the exe; the live run settles the parts marked]

- **Who a roster's people are is decided by its members' kinds.** A member keeps a copy of its
  entry (0x30 bytes, `member+0x40`, the kind first: the constructor `+0x945020` copies it;
  MakeMember `+0xB93BC0` keeps no pointer to the entry). The encounter computes which character
  assets it needs from its rosters' **members'** kinds: `+0x8AD420` walks `[enc+0x740]`, each
  roster's `+0x220`, takes `member+0x40`, the kind's spawnable (`+0xB93AB0`) and sets the bits of
  its two asset names (spawnable `+0x48`, `+0x50`, resolved in the global table at `+0x14B1EF8`;
  `+0x76FD70`) in `enc+0x778` (and `+0x6C0` from the encounter's own data, `+0x8ACD80`). That is
  the game's residency path: an encounter streams what its members are. A person made outside it
  (the mod's `+0xB941B0` for a late member) needs the kind's assets to be there already: true for
  brute_oni, shieldman_oni and oni_archer in the open world [live: they were made], not for
  oni_berserker [live: "made NO person"].
- **A kind's character record** (`+0xB93AD0`, the spawn manager's hash, built once by `+0xB935A0`
  -> `+0xB931E0` from every spawnable): `+0` the spawnable, `+8` its template, `+0x10` an alternate
  (both weak slots: they empty when the template's package goes), `+0x18` a pool index. MaySpawn
  is "a record exists", not "loaded"; `spawnsys::KindLoaded` reads the template too.
- **The systemic pools' spawn** (`+0x9FA9F0`) puts the proxy at its place (`+0x93B990`) and
  instantiates it (`+0x5A3AB0` -> the template's vtable `+0x1C0`), getting the root object. Every
  game object (the roster is one: class 0x1AD, the same base as CStep) has its instance record at
  `+0x38` (`+0x9D4F40`, `+0x9D4D00`), the same for all objects one instantiate made.

### The design (OniGroups.h, OniGroupsGame.cpp)

1. **Hooks around the pools' instantiate** (`+0x9FAA79` before, `+0x9FAA83` after; 28 bytes from
   `+0x9FAA6F` checked): a thread flag while the instantiate runs, the spawn's place (`[rsp+0x70]`,
   row 3 of its 4x4), and after it the root's instance record, kept 5 minutes.
2. **The roster start's hook** (`+0xB4A890`, MoreEnemies.cpp): while an Oni group is due, a
   roster that starts inside a pools' spawn, or whose `+0x38` is a recent spawn's instance, whose
   entries (1 to 8) are all plain Mongols (each kind seen to spawn an archetype with an Oni swap,
   `legends::TargetFor`; learned from the rosters' members, `enemies::RosterKinds`), with an Oni
   kind loaded and allowed, `near` to `far` from Jin, becomes the group's own roster (`Judge`).
   Each entry gets an Oni kind: its counterpart (a brute brute_oni, an archer oni_archer, a shield
   shieldman_oni, a sword oni_berserker) if that one is usable, else the next usable (`PlanKind`).
3. **The start's MaySpawn answer** (`+0xB4A982`, the existing hook): for that roster, the entry
   MakeMember is given (`r14`, taken as `r9` next) is a copy with the Oni kind, and the answer is
   MaySpawn's for that kind (no: no member). The game's start then makes Oni members, its request
   their people, its encounter asks for their assets. Story rosters, camps and missions are never
   touched (not a pools' spawn).
4. **After the start** the mod only reads: members, persons, the living. A group with fewer
   entries than `size` gets the rest through the spawn system once the game made a person of its
   own, of the kinds proven there (OwnKind now also accepts a kind the game made a member with a
   person of in that roster). Members of a kind with no person after 20 s: that kind is not used
   again this run. No person at all in 60 s, its roster's end, or all its Oni down: the group ends.
   Nothing is ever defeated or retired by the Oni groups; the game owns the roster.
5. The bigger groups (`size`) and the hosts (`HostileRostersNear`, Overrun) leave a converted
   roster alone (`OwnsRoster`) until it ends.

### Logs

- `oni: own rosters ready (...)` at start, else why not (then no Oni groups).
- `oni: group N starts: systemic roster R (started in a systemic spawn | of a recent systemic
  spawn, instance I), E entries made Oni at its start (kinds ...), D m from Jin`.
- `oni: group N: own roster R (kinds ...): E member(s) made by the game's start, P person(s) so far`.
- `oni: group N: own roster R (kinds ...), P person(s) made by the game of E member(s): OniBrute,
  OniArcher; the first living D m from Jin` each time P rises.
- `oni: group N: own roster R: members of <kinds> still have no person after 20 s: those kinds are
  not used again this run`.
- `oni: a systemic roster R started (...), not made an Oni group: <reason>` (one in 10 s), and the
  10 s summary: groups, persons, the kinds (ready / not loaded / banned), the systemic spawns seen,
  rosters started in one or of a recent one, and the refusals by reason.

### Untested (the live run)

- Whether the pools' rosters start inside the instantiate or later (the summary's "rosters started
  in one N, of a recent one M"; both 0 with spawns seen means `+0x38` is not what links them: no
  Oni groups, nothing else changes).
- Whether the game's request makes the Oni people of an Oni roster, and the encounter streams
  oni_berserker's assets (its kind is banned if not).
- Whether converted systemic rosters reach the save (systemic groups respawn after a load; the
  rosters' snapshot component is not known to cover them).
- Oni and Mongols are both the hostile side: separate rosters and encounters, but they do not
  fight each other.

## Crash 8 (17:16:47.366, efa5fcc3 + feat/oni-own-groups): +0xB4C089, and the holds removed

[static] The stack is the roster's own end: `+0xB4AF1E` lets the roster's spawn request
(`roster+0x208`) go; its destructor (`+0xB49A40`) unlinks it from its roster with `+0xB4D0B0`
(`r10 = [request+0x28]` the roster, its requests at `roster+0xF8`, count `+0x100`), which calls
`+0xB4BC10(roster+0xF0)`; at its end `+0xB4C07F` reads `rax = [roster+0xF0]` and `+0xB4C089`
reads `[rax+0x228]` (a roster's member count). `rax` was `0x2BA00000252`: the roster's own
`+0xF0` was garbage: the roster's memory was not a roster's any more while its end ran. The world
was unloading (Jin dead, `death is final ... asked 225 time(s)`).

(2) The mod's hook at `+0xB4AE80` runs before the game's own end and only drops bookkeeping under
the spawn system's lock (`RosterEnded`, `Forget`); it reads and frees nothing of the game's.
(3) A member the mod left keeps no pointer of the mod's: MakeMember's constructor copies the 0x30
bytes of its entry into the member (`+0x40..+0x70`), so the mod's entry copies (`g_copies`) are
not referred to; `+0x68` is a value; `+0x70` is a person the game made. The Oni conversion of
feat/oni-own-groups is not in this branch (not checked here).

[inferred, medium-high] The one thing the mod did to rosters' lives: since e4720deb it took a
reference (`+8`) on every roster of an encounter with our people and kept it until the encounter
let the roster go. A roster the game tears down with its world loses parts with their owners
whatever its count; kept alive by our reference, its end later read them freed. The holds were
there only because rosters went null under the director, and they went null only after the
game's defeat of a member of ours (crashes 1 to 7), which the mod no longer calls. So **the
holds are removed**: the mod takes no reference on any roster. Kept: no defeat (`LeaveMember`),
the calm gate, the own-kind rule, the 3 s stable encounter, the settle, the backstop.

## Crash 9 (17:37:43.759, 4bc354fb, no defeat, no Oni): keep the lists null-free (option c)

[live] `+0xA49D23` again, in a fight 2.7 s after a challenge alerted 5 enemies, 200 ms after two
of our persons appeared; no defeat anywhere and no Oni. So the game itself ends and frees rosters
(its own people killed, the pools' streaming, encounters changing) and their weak slots go null,
while our people keep that encounter's director walking. The holds (e4720deb) prevented it in
play but crashed in teardown (crash 8).

[static] The game's own removal from such a weak list (`+0x8CCF70..+0x8CD00D`, a list of members):
for each later slot, `+0x842890(old+0x10, &slot)` takes the slot out of its object's list, the
next entry is moved in and `+0x8427A0(new+0x10, &slot)` registers the slot with it; the last
slot's registration is taken out and the count lowered. The encounter's lists are the same kind
(entries `+0x740`, count `+0x748`; `+0x758`, `+0x760`).

The fix (`WeakRemoveAt`, the same steps; both calls' bytes checked, persons off without them):

- When the game ends a roster (the mod's end hook at `+0xB4AE80`, before the roster can die) and
  its encounter has a person of ours alive, the roster is taken out of both lists. In calm play
  only: a world being torn down is left to the game.
- Each look (calm), any null still in such an encounter's lists (a roster that died with no end
  the mod saw) is taken out the same way.
- No roster is held. Logs: `roster R ended: taken out of its encounter E's lists`, `encounter E
  (people of ours): N null roster(s) taken out`, and the 10 s `spawn: encounter lists: ...` line.
- Not covered: a roster that dies without an end and is walked by the director within the same
  250 ms look (the backstop at `+0xA4B5F5` covers one of the walks).

## The game's bookkeeping (2026-12-10 evening, from the exe; the owner: "research how bookkeeping is done")

All [static], read from the player's exe (v1053.9.1110.1020), our own disassembly.

### Counted objects and weak slots

- Rosters, encounters, members, requests and entities share one base (`+0x7E03F0`): a count at
  `+8` (the holder adds 1, `add [obj+8],-1` and, at 0, `+0x7E0560` = vtable `+0x10` with 1:
  destroy and free), a magic at `+0xC`, and a **weak-slot holder at `+0x10`**.
- `+0x8427A0(obj+0x10, &slot)` registers a pointer slot with the object (the holder keeps one
  slot at `[+0x10]`, more in an array at `[+0x18]`); `+0x842890(obj+0x10, &slot)` takes it out.
  When the object dies, every slot still registered with it is set to 0. **Correction (crash 12,
  verified):** already when the object *ends* (`+0x848450`), whatever its count. A weak pointer is
  therefore valid or null, never stale, as long as every move of a slot is re-registered.
- Weak, not counted: an encounter's roster lists, `roster+0x250` (its encounter), `member+0x28`
  (its roster), `member+0x70` (its person), a request's `+0x28` (its roster).
  Counted (strong): a roster's member list `+0x220` (each member +1), `person+0x3E90` (its
  member, +1 in `+0x6A01B0`), `roster+0x208` (its request), `encounter+0x710` (its director).

### A roster's life

1. Made with its group (constructor around `+0xB49100`: list `+0x220`, count `+0x228`; only the
   constructor `+0xB4918C` and the end `+0xB4AF06` ever write the count).
2. Started (vtable `+0x60`, `+0xB4A890`): one member per entry of its data that MaySpawn allows
   (`+0xB93BC0`, `+0x5F5970`), then **one spawn request** (0xA0 bytes, vtable `+0x126E408`) kept at
   `+0x208` and linked into the roster's request list (`+0xB4D0B0`: `roster+0xF8`, count
   `+0x100`).
3. Its people: when the request's people exist, the roster's callback `+0xB4A530` binds person i
   to member i (`+0x6A01B0`), then tells the encounter (`+0x8B9430`, "rosters spawned and ready",
   which tests its lists for nulls).
4. Ended (vtable `+0x130` = `+0xB4AE80`): only through the end of an entity tree (`+0x849E30` and
   its loop `+0x84A150`, flag 8 at `+0xE2`), which the world's unload runs for each root entity
   (`+0x9A0AA0`). It lets its members go, empties its list, lets its request go (whose destructor
   `+0xB49A40` unlinks it with `+0xB4D0B0` -> `+0xB4BC10`), then the base end `+0x848450`.
   A member's defeat (`+0x9455A0` -> `+0xB4AB10`, state 3, recount `+0xB4DBF0` and its events) is
   not an end.
5. Freed when its count reaches 0: its destructor (around `+0xB496F0`) unregisters its own slots;
   its death nulls the slots registered with it (an encounter's list entries).

### An encounter's lists and director

- Adding: `+0x897020(encounter, rosters)` -> `+0x89BF30` for `+0x740` and `+0x758` (append if not
  there, `+0x6C3000` to grow, register the slot with `+0x8427A0`). 13 callers (script and mission
  code); `+0x897070` adds to `+0x948` and `+0x758` the same way.
- Removing: **never while the encounter lives**. The only code that takes the lists down is the
  encounter's destructor (`+0x893249..+0x8932A0`: unregister every slot, free the arrays; release
  the director `+0x710`). No compaction exists for these lists (the one the mod copied,
  `+0x8CCF70..+0x8CD00D`, is a different list).
- Readers: the ready test `+0x8B9430` checks for nulls; the director's walks (`+0xA4B5A0`,
  `+0xA49CE0` and the ~40 other `[+0x740]` readers) do not. The game's invariant is therefore
  that a roster of an encounter whose director runs does not die: an encounter and its rosters
  go together (the group's unload ends them all), and the director runs only for an encounter in
  play (`+0x8CD4E4`, from the walk of all encounters `+0x8CCBC8`: list `+0x34D8D50`, next `+0x670`).

### A person's ties

- `person+0x3E90` -> member (strong), `member+0x70` -> person (weak), `member+0x28` -> roster
  (weak), `roster+0x250` -> encounter (weak).
- The game's own people are made by their group's request and are part of the group's prefab
  instance: they end with the group's entity tree, at the same time as its rosters and encounter.
- `+0xB941B0(manager, member, 1, 1)` (behind `+0xB4BA50`) instantiates a person from the kind's
  template with no owner (`+0x5A3760(template, 0xE, no transform)`), adds it to the world as a
  root entity (`+0x8465D0`) and binds it. The game calls it for script actors (`+0x89FF0E`) and to
  refresh members that have a person (`+0x8C1057`); a script's actor is its mission's to end.

### The world's unload

`+0x9A0AA0`: while the world's root list (`[world+0x110]`) has an entry, end its tree with
`+0x849E30` (which unlinks it); a group's tree ends its rosters (`+0xB4AE80`), its people and its
encounter; objects are freed as their counts fall. A root entity outside any group is ended in
list order, whenever its turn comes.

### Our actions against it, and where we diverged (the crashes)

| Our action | The game at the same step | Divergence | Crashes |
|---|---|---|---|
| MakeMember + AddToList after the start | only in the start, before the request | the member is in no request: no person (harmless alone) | none (360 retirements, 0 crash) |
| The game's defeat of a never-appeared member | defeat is for members of a fight, not an unload | ended a roster (last undefeated) while our people kept its encounter's director going | 1-7 |
| `+0xB4BA50` person for a member | only script actors (owned by their mission) or refreshes | **our person has no owner group**: it outlives its group's unload, keeps its encounter (and director) going after the encounter's rosters died, and at the world's unload is ended in root order after what it was made from | 7b, 9 (director, nulls), 8 and 10 (unload, freed objects) |
| Placement (SetWorldMatrix, velocity, spin) | the warp's own calls | none found | - |
| Holds (+8 on rosters) | nobody holds a group's rosters past its unload | kept rosters past their owners' end | 8 |
| List compaction (WeakRemoveAt) | the game never removes from a live encounter's lists | writes the game never makes | (none seen; removed for compliance) |
| LeftMembers cleanup | - | bookkeeping only, no write | - |

**The compliant rule**: our person must leave with its group, as the game's own people do. When
the game ends any roster of the encounter our person stands in (the end hook runs at the start of
the roster's end, before anything is let go), our person is ended with the game's own end of an
entity tree (`+0x849E30`), and so is every one of ours when calm play stops (Jin down or dead, a
warp, out of play), before the world's unload can reach them in root order. The mod no longer
writes an encounter's lists, holds no roster and defeats no member.

## Crash 11 (18:27:06.760, 76796807): ours after all; the holds back; a listener

[live, from the minidump's stack] The crashing thread's frames hold the director `r13 =
0x3C7B3F01F40` and, pushed by `+0xA62500` (the caller's `rbp`), the encounter
`0x3C7AC498200`, with `encounter+0x670` (its link in the game's list of encounters) beside it.
That is the encounter of roster `...EC080`, in which two persons of ours were made at
18:27:00.213 (6.5 s before; the log's "its encounter 000003C7AC498200 is whole"). So it was ours.
No `ended with their roster` line came before it: a roster of that encounter died without an end
through the hook (or the hook's end was never reached): the rule "leave with the group" cannot
catch every death. Crashes 8 and 10 share one cause (our persons at the world's unload, with and
without holds), now handled by ending our persons when calm play stops; so the holds come back
(`RosterHolds`): a reference on every roster of an encounter in which a person of ours stands,
also on rosters the group lists later, let go in calm looks only once no member and no person of
ours is in that group and the encounter no longer lists the roster (or is gone). The 10 s line
says how many are held and how many roster ends the hook saw.

**The listener** (the owner: "once the game crashes, it catches the memory address"):
`crash_dump.txt` (`small`, `indirect`, `full`; no file: `indirect`) sets the minidump's memory:
`indirect` adds the memory near every stack and register pointer and the modules' data. Dumps go to
`D:\TsushimaVR-recordings\crash_dumps\tsushimavr_crash_<time>.dmp` when that folder is there (the
last 10 kept), else to the game folder as before. At the director's walks (`+0xA49D23`, director in
`r13`; `+0xA4B5F8`, in `r14`) the crash report logs, before the dump, the director, its encounter
and both roster lists with each entry's vtable (`crash: listener: ...`): the next crash there names
the null entry and its neighbours by itself.

## Crash 12 (19:00:46.564, test/combined-2026-12-10c abbc824a): a cross-listed roster ended

`+0xA49D23` reading `0x220`, rsi = `...B1E8` = slot [5] of encounter `0x25B8B390000`'s `+0x740`
list (`...B1C0`, count 8); the listener: `[0..3]` = `...D700 DE80 D980 DC00` (the four systemic
groups we multiplied; `+0x758` has only these four), `[4]` `...CF80`, `[5]` 0, `[6]` 0, `[7]`
`...E100`. Two persons of ours were made in `...D700` at 19:00:39.750 (the game was in its menu
from 19:00:20.4 to 19:00:40.3, so about 6 s of play before the crash).

What occupied [5] and [6], and who emptied them:

- **[live, the minidump]** The holds table in the mod's data (`RosterHolds`, filled by
  `HoldEncounterOf(...D700)` in the order of the encounter's list) holds `...D700 DE80 D980 DC00
  CF80 D200 D480 E100`: at 19:00:39.750 slot [5] was roster `0x25B8DE5D200` and [6]
  `0x25B8DE5D480`, both live rosters (the person was asked only after both lists had read whole
  for 3 s) and both held (+1 on their count; 0 holds failed).
- **[live, the minidump]** The horde's tracked-roster table (`g_rosterList`, 128 slots) has count
  126 and, where `...D200` and `...D480` were (indices 44, 45), the table's last two entries
  (`...BA50F00`, `...BA50C80`), exactly what two `Remove`s leave. Only `Forget` removes, from the
  roster end hook (`OnRosterEnd`, +0xB4AE80) or from `Look` for a roster whose vtable is gone;
  held rosters keep their memory, so it was the end hook: **the game ended both rosters** (their
  entity tree's end) between 19:00:39.75 and 19:00:46.56.
- **[live]** Nothing of the mod's ended them: the mod ends only its own persons with +0x849E30,
  and both of ours are still in `MadePeople` in the dump (person, roster `...D700`, encounter
  `...B390000`); no seamless stop, no calm-stop line, no defeat (never called since cab40329).
- **[live]** Their end did not end our persons: `RosterEnded` takes the persons of the ending
  roster or of **its own** encounter (`roster+0x250`); our persons are still in the table, so
  `...D200`'s and `...D480`'s own encounter was not `...B390000`. They were rosters of other
  groups that `...B390000` also lists in `+0x740` (not in `+0x758`).
- **[static, verified]** The end of an entity (`+0x848450`, the base end called at the end of the
  roster's end `+0xB4AE80`) clears **every weak slot registered with it at that moment**
  (`+0x84856E..+0x8485ED`: a plain slot is set to 0 and unregistered with `+0x842890`, a tagged one
  gets its callback), whatever its count. The destructor (`+0x7E0420 -> +0x572D20`) does the same
  for anything registered later. So "a weak pointer goes null when its object dies" (above) is
  wrong: it goes null when its object **ends**, and **the holds never kept a slot**: a held
  roster that ends still leaves a null in every list that names it. This is why crash 11 (no holds)
  and crash 12 (holds) are the same crash.
- **[static]** The two lists differ: `+0x897020` adds a group's rosters to both `+0x740` and
  `+0x758`; `+0x8970B0` (a data setter, registered at `+0x26DC13`) adds to `+0x740` alone. That
  is how other groups' rosters get into an encounter's `+0x740`.
- **[static]** The director's update (`+0xA47070`) calls `+0xA49CE0` every time; it walks
  `[encounter+0x740]` (count `+0x748`, end pointer taken once at the start) and reads each entry's
  `+0x220` with no null test. The director runs for an encounter in state 1 or 2 (`+0x5A8`; the
  dump: 1) whose entity is live (`+0x8CCC04..+0x8CD4E4`).
- **[hypothesis]** Why the game's own play does not trip on it: an encounter whose `+0x740` names
  another group's roster is not active while that group unloads (it unloads with the area, or
  only later). Our two persons were made 74 m from Jin in `...D700`, and in crashes 11 and 12 the
  crash came ~6.5 s of play after our persons appeared in that encounter: either our persons keep
  the encounter active (state 1/2) while the systemic streaming unloads the neighbouring groups,
  or the added pawns push the pools to unload groups sooner. Not settled; the fix does not depend
  on it.

The fix (`SpawnSystem.h` `WeakRemoveAt`, `WeakTakeOut`, `OurEncounters`; `SpawnSystem.cpp`):

1. **At a roster's end** (the end hook runs before the base end clears the slots), it is taken
   out of **every encounter where persons of ours stand that lists it** (both lists), not only out
   of its own encounter, the game's own way of taking an entry out of a weak list
   (`+0x8CCF70..+0x8CD00D`: later entries move down with their registrations, `+0x842890` out,
   `+0x8427A0` in; the last slot's registration out, the count lowered). So the base end finds no
   slot of that list to clear. Our persons still leave with their own group (unchanged).
2. **Each look** (4 per second, the game's thread), any null still in such an encounter's lists
   (a roster that ended with no end the mod saw) is taken out the same way.
3. **Second net** at `+0xA49D20` (mid hook): a null slot goes on to the walk's next roster
   (`+0xA49E61`), as a roster with no members does; logged (first, then at most every 10 s). The
   backstop at `+0xA4B5F5` stays. Neither is the fix: they cover a roster that ends and is walked
   before the next look.
4. The weak calls' bytes are checked (`+0x8427A0`, `+0x842890`); without them no person is asked.
   The encounters are found through our persons' rosters (`MadePeople` -> live roster -> its weak
   `+0x250`), an encounter only while its object reads live (the magic at `+0xC`, a count above 0).

Logs to watch live: `spawn: roster R ended: taken out of encounter E's lists (N slot(s); its own
encounter O), where persons of ours stood` (the fix working, O differs from E for a cross-listed
roster), `spawn: encounter E (persons of ours): N null roster slot(s) taken out`, the 10 s line
`spawn: encounter lists: A ended-roster slot(s) and B null slot(s) taken out ... (F faults); the
walk's second net passed C null(s) (on)`, and `spawn: the director's walk (+0xA49D20) passed over
a NULL roster slot` (the net fired: something slipped past 1 and 2; F and C should stay 0).

**No holds taken any more** (separate commit, revertable on its own): the holds rested on "a slot goes
null when its roster dies". Crash 12 shows it goes null at the end (the held ...D200 and ...D480).
The holds never prevented the null. They only kept ended rosters' memory past their owners, which was
crash 8's path at the world's unload. `LetGoHolds` still lets go of any hold left over.

## Crash 13 (19:29:00.640, 10baf8d6): the unload met a roster destroyed before its end

`+0xBCFC1D` reading `0x20`, 1.2 s after Jin's final death. Stack `+0xBCFC1D <- +0x849E7D <-
+0x9A0AA9`: **the game's own unload**, not our code. `+0x9A0AA0` ends each root entity of a
world (its list at `[world+0x110]`, node `+8` = the entity) with `+0x849E30`. That calls
`+0xBCFBE0`, which reads the entity's vtable and calls `[vtable+0x20]`. The entity
`0x40D23DF3980` had a null vtable.

- **[live, the minidump]** `...3980` is freed memory of a **roster**: its first 0x28 bytes (vtable,
  count, magic, weak holder) are zero, but the rest is a roster's. `+0x250` is encounter
  `0x40D239AF000` (vtable `+0x120E868`), the same encounter as the live roster `...3700`. Its
  unload list node is `0x40D21BC66F8` (`[node+8]` = `...3980`).
- **[live + static, verified]** **It was never ended.** Its flags `+0xE2` = `0x24`. Bit 8 is set
  by `+0x84A161` right before an entity's end (vtable `+0x130`). `...3700`, ended and kept,
  reads `0x39`. Its `+0x90` link is still set, and the base end clears it at `+0x8484EA`. So the
  roster was destroyed (count 0: `+0x7E0560` -> vtable `+0x10` = `+0xB499E0`, size 0x270) while
  never ended, and the unload list still named it.
- **[live, the log]** The horde's roster table went from 128 to 126 between 19:27:21.9 and
  19:27:45.4, while `roster ends seen` stayed 6. `Look` drops a roster whose vtable is gone, so
  two rosters were destroyed with no end. In the same window, persons of ours were made in that
  area (`...3E80` at 19:27:35, `...6E00` at 19:27:38, 4 more not logged), "2 unsound (kept)"
  appeared, and our compaction took out 2 null slots. A destructor clears the weak slots too
  (`+0x572D20`).
- **[live]** Our code did not end it. Our only `+0x849E30` calls are on our 14 persons, at
  19:28:54.670 when calm play stopped. The holds were gone in this build (a5674551), so no
  reference of ours was released either.
- **[inference]** Crashes 8 and 10 (the unload) and 9 and 11 (in-play nulls with no end seen) all
  fit the same event: a roster released to count 0 without its end. With holds (crashes 8 and
  12), the count could not reach 0, but the unload then ended a roster whose owner had already
  let its parts go.
- **[open]** What releases it (an extra release somewhere, in the game or triggered by our
  additions) is not found yet. The guard below logs the return addresses at the moment it
  happens.

The fix (`OnRosterFree`, `RescuedRosters` in `SpawnSystem.h`; the hook in `SpawnSystem.cpp`):
a mid hook at the roster's destructor `+0xB499E0` (bytes and vtable slot checked). A roster at
count 0 whose ended bit is clear is **not destroyed**. Its count is set back to 1 (the mod's own
reference) and the destructor returns at once (`rax` = the roster). It is kept in
`RescuedRosters` (128) and stays a whole roster, so encounter lists and the unload never meet
freed memory. The mod lets go of its reference (the game's release, on the game's thread, each
look) once the game has ended it (bit 8: its group's end or the unload). That is the game's own
order: end first, then free. An ended roster is destroyed as usual, and so is any object that is
not a roster. With persons off (`more_enemies.txt` `person 0`, the shipped default) the hook
returns at once and does nothing: every roster is destroyed as in the unmodded game.

Logs: `spawn: roster R was being DESTROYED without ever being ended (flags F, encounter E): kept
until the game ends it (N so far; thread T; callers +0x... )` (the first 4, then one every 10 s),
the 10 s line `spawn: rosters destroyed before their end: N kept (K still kept, L let go after the
game ended them, M NOT kept: table full); guard on`, and at start `spawn: the roster destructor's
guard (+0xB499E0 ...) installed`. The callers name what releases the roster too early. Fix that
next, at its source.


## The heap corruption (2026-12-11 17:02 and 17:23, 2026-12-12 10:08): the save component's member bytes

Three crashes died in the small-block allocator's pop (+0xE944B5 / +0xE949B5): a freed block's
first 8 bytes had been overwritten. Every crashing session had members of ours in the game's
rosters. The roster's entity carries a save component (0x13, found with
`+0x92DCA0(entity, 0x13, +0x7035C0())` after the entity's kind byte matches, as `+0xB4A640` does)
with two arrays, sized to the member count **once** by `+0xB49CA0` [static]:

- the save slots at +0x20 (array +0x30, count +0x38, capacity +0x44; 16 bytes a member:
  {the container, the team, a handle}). Its unchecked write `+0xCA3E50` (from `+0xB4D920`) already
  had a net that skipped it (14 to 122 a session);
- **the member bytes at +0x48** (count +0x50, capacity +0x5C; 2 bytes a member: the state, then the
  `+0xC6` flag). Nothing covered them. Two unchecked writes:
  - `+0xB4DBF0` (from `+0xB4AB10`, the member state setter, so at **every death**, and from
    `+0xB4A320`, `+0xB4A610`, `+0xB4AD80`) writes the state of **every** member `i < [roster+0x228]`
    to `[arr + 2i]` (`+0xB4DCCB mov [rdx+rbx],al`), with no look at +0x50;
  - `+0xB4A640` (from `+0x945CA0`) writes one member's flag to `[arr + 2i + 1]` (`+0xB4A6CA`), with
    `i = -1` when the member is not in the list.

The arrays grow by powers of two from 8 (`+0x6FF040`), so a member of ours past the capacity
writes into the next heap block. That matches the bad links [guess, strong]: 17:02's
`0x3009400A800` is that session's heap pointer `0x3C29400A800` with only byte 4 zeroed (a state
byte, an even offset); `0xD900` is a link with its even bytes (states) and two odd bytes (flags)
written over. The third value (-1 in bin 0x200) is not explained by these bytes [guess: another
writer, or the same list once broken].

The fix (`SaveArrayGrowTo`, `SaveArrayGrowForIndex`, `SaveSlotsCapacity` in `SpawnSystem.h`; the
game side in `SpawnSystem.cpp`):

1. after each member of ours (`Spawn`, next to the +0x180 growth), both arrays grow to the member
   count with the game's own grow calls (`+0x6FF040` for the bytes, `+0x5AC600` for the slots, at
   the game's capacity rule), new entries as `+0xB49CA0` makes them (bytes 0, slots
   `{container, -1, -1}`), and the component is marked dirty (bits 1 and 2, `+0x92D020`). An array
   the game has not sized yet (count 0) is left alone: `+0xB49CA0` sizes it to the whole count;
2. nets at the state write (`+0xB4DCBF`), the flag write (`+0xB4A6B4`) and the existing save-slot
   write (`+0xB4D9A6`): an index past its array grows the arrays first (a reload can read a
   shorter array back from the save, `+0xB4BAA0`), and the write is skipped only if they could not
   grow (or the index is no member's, such as -1).

Every call and layout used is checked byte for byte at start. Logs: at start `spawn: the roster
save component's per-member arrays (member bytes +0x48, save slots +0x20): grown ... ready; the
nets at the state write (+0xB4DCBF) installed and the flag write (+0xB4A6B4) installed`; each grow
or skip (the first 4, then one in 10 s) `spawn: the save component C of roster R (N members, index
I) at <where>: member bytes 3 -> 5, save slots 3 -> 5 (K so far; thread T)`; every 10 s `spawn:
save component arrays: N grown after members of ours (...); grown at the game's writes: state 0,
flag 0, save slot 0 (0 expected); writes past them skipped: state 0, flag 0 (0 expected); 0 grow
faults (ready; nets on, on)`. The old line's `save-slot writes past their array skipped` should
now stay at 0.

Checked for other per-member arrays [static]: every function that reads the member count
(+0x228) next to the member list (+0x220) and allocates (`sweep`), and every "index of a member in
the list" loop (`+0xB4A060`, `+0xB4A410`, `+0xB4A640`). The only arrays indexed by member index
are the roster's +0x180 slots (grown since crash 13) and these two. `+0xB4A060` reads the flag byte
unchecked (a read, left as it is); `+0xB4A410`'s callers go to `+0xB4A6F0` (the +0x180 and
save-slot nets) and `+0xB4BA50` (the member list itself). Other users of +0x228 copy members into
their own lists.

### The third crash (2026-12-12 10:08:53, +0xE949B5): not explained yet

What the dump shows [verified, from tsushimavr_crash_20261212_100853.dmp]: the allocator's bin table
(the global at +0x199E338) sends the 0x1DF-byte request (made while the reload builds its entities:
+0x9A18DB, +0x9D5C85, +0x81FA89, +0x9D2504) to the descriptor at 0x2E0CC005108. It holds 0x200-byte
blocks, has 127 of 127 blocks carved, and 84 live before this pop, so 43 should have been free. Its
free-list **head** (+0x10) is -1. The fault is the read of that head, not of a link deeper in the list.
So a block that an earlier pop handed out had -1 in its first 8 bytes. The slab pages themselves are
not in the dump. The other bins' heads in the dump look sane.

Ruled out [static unless marked]:
- **The spawner's per-member arrays.** In that session the largest roster had 15 members (indices up
  to 14, log). The member list (8 bytes a member), the +0x180 slots (16 bytes, sized exactly), the
  save slots (16 bytes, capacity 16) and the member bytes (2 bytes, capacity 16) all stay below 0x100
  bytes, so none of them is in the 0x200 bin. Writing a whole -1 qword is also beyond the member
  bytes: a state can be 0xFF (+0x945730 returns -1 for a member with no roster and no person), but
  the flag bytes are only 0 or 1.
- **The pool constructor (+0x9F2070) the mod raises.** Its -1 stores go to its own 8-entry ring at
  +0x1080, which is masked with `& 7`. Its slots (+0x1048) and its +0x1060 array are allocated with the
  raised count.
- **The game's indexed -1 qword stores.** Of the 62 in the exe, the ones near rosters (+0xB638C0) fill
  their own temporary lists, which grow before each push.
- **The real-hit tag free (+0x4BE270 from RealHit CleanUp).** The request is zeroed before every hit
  and +0x84BA70 clears +0xC0, so there is no double free.
- **The ragdoll's pose writes.** They go into the game's own job buffer, inside its hook. They are
  refused when a joint is NaN, and two NaN floats are the only float pattern that makes a -1 qword.

Still open [guess]: a chain from an earlier break in another bin (a bad link hands out memory inside
a 0x200 page, and its new owner writes -1 there), or a writer outside the spawner. The decapitation
at 10:08:48.8, the corpse ragdoll up to 10:08:51.8 and the reload's teardown all came within 5 s
before the crash. To catch it, the next step is to check the 0x200 bin's free list (and the 0x10 and
0x20 bins) from the HeapNet on fix/crash-death at each mod event, so the first bad link is stamped
with the event before it.

### The heap tripwire (HeapWatch.h): to name the third crash's writer

The game's small-block heap is mimalloc v2 [static: the 32 MB segments, the 0x50-byte page
descriptors at +0x108, the "expand 32-byte k" random state in the dump]. Each thread has its own
heap; the main one is at +0x199E338, and its +0xB20 holds the owner's TEB. **There is no lock per
bin.** A page's free and local free lists belong to the owner thread alone; other threads' frees
go to the page's thread-free list (+0x28). So the tripwire reads the lists only on the owner
thread, where nothing can move them between two reads. A bad value is confirmed by a second read
of the same place before it is reported.

What it checks: every page in the main heap's 75 queues (up to 64 a queue, 2048 in all), and the
head plus 3 links of each page's free and local free lists. A link is good when it is 0, or an
8-aligned address in the page's segment whose slice descriptor (minus its +4 offset) is that page.
That is the game's own page-of-a-pointer, at +0xE94CB6.

When it checks:
- at each mod event, when the event runs on the owner thread (at most once a millisecond);
- every 500 ms from the spawn system's tick.

Events on other threads (the pose jobs) are only recorded. The ring keeps the last 16 events with
their thread and time.

The events: a member added, a member left, persons let go at calm stop, a roster of ours ended,
a pool raised, the dead pool resized, an item grant blocked, a notice stamped out, a stray pause
let go, Jin downed, died or back, a new world, the mod's head written, the game's head row
taken, a flying head taken, the seam collapse written, a ragdoll taken, its pose written, and a
ragdoll released.

The switch: `heap_net.txt` with `watch 0` turns it off. It is on without the file.

Logs:
- at start: `heap watch: on (the main small-block heap at +0x199E338 ...)`
- every 10 s: `heap watch: on; N checks at the mod's events, S sweeps (500 ms), R events on other
  threads recorded only; the last check read P pages and L links; 0 bad link(s) found (0 expected), 0
  unreadable, 0 not confirmed by a second read`
- on a break (once per bin, then one in 10 s): `heap watch: BAD free list: the bin of 0x200-byte
  blocks, page P (U used): its free list's head is 0xFFFFFFFFFFFFFFFF (not an address); found at
  <event or the 500 ms sweep> (thread T). The mod's last events, latest first: ...`
