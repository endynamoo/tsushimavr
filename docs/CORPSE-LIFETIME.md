# How long a dead person stays: what takes him, and how to outlive him (2026-12-22)

For the mesh slicing ([MESH-SLICING.md](MESH-SLICING.md), [BODY-PIECES.md](BODY-PIECES.md)): a sliced body needs his
model and his joints (the palette, `[person+0x278]`) for as long as the pieces lie there, and the game frees both.

Marks: **[static]** read in the exe, v1053.9.1110.1020; **[log]** seen in the mod's logs; **[guess]** neither.
Nothing here has been tried in the headset. The probe (`corpse_probe.txt`) is built for that.

## The answer in short

- There is **no corpse timer and no corpse count** for people in an ordinary fight. **[static]** none found; **[log]** bodies
  lay for more than ten minutes.
- Most bodies the mod "lost" went because **the player died and the world was reloaded**: 65 of 102. **[log]**
- Otherwise a body goes when **his group or encounter ends**, or when he has been **put in the game's cleanup queue
  and is 70 m or more from the camera and not in sight**. **[static]**, and **[log]** for the 70 m.
- 13 bodies went close to the player and soon because **the mod itself ends the persons it added** when their group ends. **[log]**
- Every way out passes **one function, `+0x698720`**, and at its first instruction he is still whole. The mod already
  hooks it. That is the reliable notice. **[static]**

## The mechanism

### 1. One way out

| | |
|---|---|
| `+0x849E30` | Ends an entity and its children. Sets flag 8 at `+0xE2` (`+0x84A161: 0C 08`, or al,8), calls vtable `+0x130`, drops the reference at `+8`; at 0 it destroys him (`+0x7E0560`) **[static]** |
| `+0x698720` | That vtable slot for a person: out of the world. The only place that lowers the pawn count (`+0x69893F`) **[static]** |
| `+0x586655..+0x586679` | In the destructor (`+0x68C350`, `+0x68B4E0`, `+0x5864B0`): `[person+0x278]` is freed and zeroed **[static]** |

So the palette dies right after the notice, on the same thread, when nobody else holds a reference. A model swap also
frees and remakes the palette of a living or dead person (`+0x58F954`) **[static]**: a changed pointer alone is not a death.

### 2. The queue

`+0xB94810(person, defer, class)` is the game's one "unspawn" **[static]**. Without `defer` he ends now. With it he goes into the
cleanup's second list (`+0x14AFE28`, count `+0x14AFE30`; entry: thing, deadline, distance). The distance comes from a
table by class (`+0x1271C30`): 70 m, 10 m, 2 m, 30 m. Class 0, 70 m, is the ordinary one.

The tick `+0x710F60` walks the list. For each entry whose time has come it asks `+0x70F950` **[static]**, in this order:

1. Hidden (`+0xE2` bit 1): he goes.
2. His own rule `[person+0x690]`: **2 = never**. 0 = only out of sight (the default). 1 = in sight too, if more than 35
   characters are in the world (`+0x14AF428`) and he is 3 s past his time.
3. Nearer to the camera than the entry's distance: he stays.
4. Somebody has him in hand (`+0xB0E280`): he stays.
5. Outside the view, **the view widened by that same distance on every side** (`+0x803140`): he goes.
6. Otherwise, hidden behind something (`+0xB02790`): he goes. In plain sight he stays.

Two pauses: `+0x17B5028` not 0 stops both lists; `[[+0x3497D90]+0x34] == 3` stops the second.

Because of 5, **turning away does not remove a body near the player.** Riding away does.

### 3. What queues him, or ends him at once

| What | Where | How it ends |
|---|---|---|
| His encounter goes out of play: state `[enc+0x708]` from 2 to 0 or -1 | `+0x8C0F10`, `+0x8C118D` | Everyone in it is queued **[static]** |
| Its state is set to 1 | `+0x8C0F10`, `+0x8C10F1` | Everyone ends **at once**, near or not **[static]** |
| The encounter's **dead timeouts**, `[enc+0x690]` and `[enc+0x694]` | `+0x8CAD00` | After the first he is queued; after the second he ends **at once, in sight**. Both start as "never" (FLT_MAX, `+0x890181`). They count only while the encounter is out of play or its director's state is 3 **[static]**. Which encounters set them is **not known**: the probe logs them |
| His group ends | `+0xB4AE80` | Everyone in it is queued; persons in its own tree end with it **[static]** |
| The mod's added persons, when their group ends | `SpawnSystem.cpp`, `RosterEnded` | At once **[log]** |
| An encounter of a kind that refills its places | `+0x8CC660` | The old one gets rule 1 **[static]**. Which encounters are of that kind: not known |
| The world is unloaded: death, load, travel | `+0x9A0AA4` | Everything ends **[static]**, **[log]** |

The game's limited lists (`CLimitUnspawnManager`, `+0x3497A18`) hold dropped weapons and gadgets, not people **[static]**.

## What the logs say

`tools/corpse_losses.py` makes this table from any logs. Over bouts 360 to 409: 343 deaths, 102 losses noticed.

| What the log shows at that moment | Losses | Since death (s), middle | Last seen from the player |
|---|---|---|---|
| **Reload**: the player's pawn was replaced within 1 s | 65 | 4.6 to 638, 40 | 1 to 76 m |
| **Group**: his group ended within 0.5 s | 13 | 0.4 to 179, 36 | 3 to 29 m |
| **Load**: a menu or load had just ended (a travel, most likely) | 3 | 518 to 537 | not read |
| **Far**: last seen 60 m or more away | 7 | 74 to 82, 74 | **65 to 73 m** |
| Nothing of these | 14 | 71 to 439, 245 | not read |

The three bouts with the slicing's question:

| Bout | Time | Since death (s) | From the player (m) | Pawns | The blow | Head off | Shown |
|---|---|---|---|---|---|---|---|
| 405 | 18:14:36.4 (4 bodies) | 32 to 55 | near | 18 | 2 the mod's, 2 the game's | 2 of 4 | Reload, 3.6 s after the player died |
| 405 | 18:19:42.8 (2) | 207, 261 | not read | 18 | the mod's | 1 of 2 | Reload |
| 407 | 18:35:40.1 (3) | 8 to 50 | near | 18 | the game's | 1 of 3 | Reload, 4.6 s after |
| 407 | 18:51:16.9 to 18:51:27.2 (8) | 74 to 439 | 65 to 67 where read | 20 down to 5 | 5 the mod's, 3 the game's | 7 of 8 | **The cleanup**: one by one, riding away |
| 409 | 19:19:23.2 (2) | 23, 40 | near, 34 | 3 | 1 each | 1 of 2 | Reload, 3.7 s after |
| 409 | 19:20:25.9 (3) | 0.4 to 3.9 | 3 to 9 | 15 | the game's | 0 | **The mod's own group end**, 36 ms before |
| 409 | 19:21:21.1 (4) | 17 to 36 | 22 to 29 | 14 | the game's | 0 | The mod's own group end, 41 ms before |

So bout 409's bodies did not go sooner because of a different game rule: its losses are a reload and two group ends.

**Supported by the data**

- Distance, for bodies not lost to a reload or a group end: wherever it was read, it was 65 to 73 m. None was read nearer.
- A reload takes everybody, whatever the distance, the age or the blow.
- A group's end takes the mod's added persons at any distance.

**Not supported, against what was asked**

- **Time since death:** 0.4 s to 638 s. No common time, so no timer shows.
- **How he died:** the mod's hits and the game's kills are both in every large group.
- **Head off:** the mod follows a body without his head for longer, so those losses are over-counted. No rule can be read
  from it, and none is in the code.

**Cannot be answered from these logs**

- **Camera direction:** not logged for a body.
- **Living and dead near him:** only the pawn count of the whole world is logged.
- **Spawns and raids just before:** the group ends show; whether a raid or a spawn caused them does not.
- **The 14 without a reason:** no distance was read in the last 3 s. Seven of them (407 and 376) went within seconds of
  bodies that did go at 65 to 73 m. Bout 370's three at 10:07:24 to 10:07:34, with the player on foot, are unexplained.
- Bodies the ragdoll let go of ("asleep and over 20 m") are followed no further, so most ends are not in the table.

## Ways to hold or outlive him, the safest first

| | Way | Stops | What can go wrong |
|---|---|---|---|
| 1 | **No hold.** The mod draws the pieces from its own copies of the vertices, indices and joints, and stops using his at the notice | All, except what the draw still borrows (below) | A draw with a freed texture, if the borrowed part goes first. Memory: the mod's own, bounded by its count |
| 2 | **His own rule**: `[person+0x690] = 2` for the few sliced ones, back to 0 when done. The game's scripts do exactly this (INHIBIT_DEFER_UNSPAWN, `+0xCF1280`) | The queue only | He still counts as a pawn: few are safe, many would keep new groups from coming. Not stopped: a reload, a forced timeout, a group's end. Saved with him? Not known |
| 3 | Move his queue entry's time forward, as `enemy_weapons.txt keep` does for weapons | The queue, once he is in it | A look between the entry and the write can take him first |
| 4 | Raise the encounter's dead timeouts | Those timeouts | Changes a whole encounter, not one man |
| 5 | Pause the cleanup (`+0x17B5028`) | Both lists, for everyone | Nothing is ever cleaned: memory and pawns grow until no enemy comes |
| 6 | Hold a reference (`+8`) on him | The free, not the end | He is out of the world and not drawn, and is destroyed late. Holding groups past their end was behind earlier crashes (SPAWN-NEVER-APPEARS.md) |
| 7 | Skip `+0x698720` or `+0x849E30` | Everything | An unload that never ends, or a crash on load. Never |

**No way holds a body over a reload, and none should.** All pieces must end there.

### What is missing in way 1

The vertices, indices and joints can be copied. The draw also needs his **materials, textures and their descriptors**.

- His destructor frees his own lists (his bindings at `+0x300`, the palette) **[static]**. In the part read (not its base class, `+0x9393D0`) nothing frees a texture.
- They belong to the model's shared data, which other men of his kind use too, so they should stay while such a man
  or the area is loaded **[guess]**. Nobody has proved it.
- A copied constant block still holds **indices into the game's descriptor heap**. A slot reused after his end shows another
  man's texture, or worse **[guess]**.

What settles it: in a probe build, note the D3D12 textures and descriptor slots one sliced body's draws use, and log
which are released or rewritten in the 10 s after his GONE line. Until then, way 1's pieces must stop being drawn at the notice.

## The recommendation

1. **Now:** pieces live while he lives, and end at the notice (`+0x698720`), not at the next image. In an ordinary fight that is
   already minutes, because he stays until the player is 70 m away.
2. **Then**, if the headset test shows the queue takes bodies the player can still come back to: way 2, at most 4 bodies, let go
   at 70 m or when the pieces are done.
3. **Way 1 in full** (pieces that outlive him) only after the texture question is settled.
4. **The mod's own part:** `SpawnSystem`'s group end takes added persons in sight, 3 m from the player. Queueing the dead ones through the
   game's own `+0xB94810` instead looks right, but that end was put there against crashes 8 and 10, so it needs its own test.

For the ragdoll (not changed here): `RagdollGame.cpp` finds a freed palette at the next image. It should let go in the notice.

## The probe

`corpse_probe.txt` in the game folder (a developer switch, off without the file, reads only). Words: `range 30` (m),
`every 5` (s), `off`. Code: `src/game/CorpseProbe.h` (rules), `CorpseProbeGame.cpp`, and one call in `DebugTools.cpp`'s existing
hook. It does not run if any of nine places in the game's code differs.

- A line when he dies, then one at each change (at most one a second) and one every 5 s: distance from the camera, why he is
  still there, his rule and flags, his encounter's state, its director's, both dead timeouts, the characters in the world.
- One line when he goes: what took him (from the game's own stack at the notice), what changed first and when, and his last fields.
- It follows 24 bodies. It does not read whether he is in view; it says "only the view keeps him" when all else lets him go.

### Headset test (10 minutes)

1. Put an empty `corpse_probe.txt` in the game folder and start the game. Expect `corpse probe: on (read only) ... the game's code is
   as read; the notice of a body's end is ready`.
2. Fight one roaming group on the road and kill all of it. Expect a `dead:` line for each.
3. Stay within 10 m for a minute, looking away and back.
4. Ride straight away for 150 m, then come back.
5. Kill one more group and let the last one kill you.
6. Clear a small camp, stay in it until it says it is freed, then ride away.
7. Send the log. Then take the file out.

| In the log | What it means |
|---|---|
| Step 3: no GONE | Near bodies are safe; the pieces need no hold in a fight |
| Step 3: GONE `his encounter's own dead timeout` | That encounter takes bodies in sight. The number is in `forced after`. Way 2 does not help there |
| Step 4: GONE `the game's cleanup`, first change `his encounter's state` or `queued` | The queue, as read. Way 2 would hold him |
| Step 4: `queued` already seconds after the last death | The notice comes early: the mod has minutes to copy what it needs |
| Step 5: GONE `the world was unloaded` for all | As expected. Pieces must end there |
| Any GONE `the mod ended him with his group` near the player | The mod's own end takes bodies in sight: fix that first |
| GONE `a caller not known yet` | A way out not in this document. The next line has the addresses |
| `found gone (no notice came)` | The notice is not complete. Nothing may rely on it until that is explained |
