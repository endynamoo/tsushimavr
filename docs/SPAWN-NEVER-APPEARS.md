# Why the mod's members never appear (2026-12-10, fix/spawns-never-appear)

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
