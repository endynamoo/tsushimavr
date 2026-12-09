# Overrun: the map's towns and castles drawn occupied (display only)

overrun.txt `map` (with `towns`; off unless named, until a headset test). Static research only,
2026-12-09, on the game's own executable (read only: capstone over `.text`). No game data is in
this repo: only addresses, names and method. Builds on
[CRUNCH-OCCUPATION-RESEARCH.md](CRUNCH-OCCUPATION-RESEARCH.md) ("How the map shows it").

## The question

`OCCUPIED_STATE` (`+0x962080(dest)`) is what the story's scripts (the script property), the
danger icon and fast travel read. Hooking it would change what they see. Is there a path where
only the map's drawing sees "occupied"?

## The answer: yes, at the marker refresh

1. **Who calls `OCCUPIED_STATE` directly** (every `call`/`jmp` to `+0x962080` in `.text`):
   `+0x9614E0`, `+0x961560` (danger icon), `+0x9624F0` (fast-travel arrival point), `+0x962630`,
   `+0x966E20`, and three times the **marker refresh** `+0x963930(dest)` (at `+0x963A34`,
   `+0x963CC5`, `+0x963D64`). The script property reaches it through its descriptor, not a call.
   The danger icon is called from `+0x51CA10` and the fast-travel code `+0xCAB6E0`; fast travel's
   point from `+0x8EF270` and `+0xCAB6E0`. None of them goes through the marker.
2. **What the marker refresh does with the answer** (marker object at `dest+0x228`):
   - `+0x963A34`: the answer is kept in edi. With the kind table's "shows occupation" byte
     (`+0x34EA21C`) and the game's check `+0x8E87A0(0xFA)`, a 1 sets the marker's flag
     `+0x23C` bit 2 (`+0x96A020`). The label is `LABEL_OCCUPIED` (`dest+0x168`) when it is set
     and the answer is 1, else `label` (`dest+0x160`) (`+0x96EA20`).
   - `+0x963CC5`: for a discovered place (`dest+0x248 & 0x18`) whose current mission kind is a
     camp's (20..22) **or whose location kind is 0 (Town)**, an answer above 0 sets the marker's
     `+0x240` bit 8 (`+0x96A000`), else clears it (`+0x969E00`). This is the game's own "occupied
     town" mark.
   - `+0x963D64`: the danger flag (`+0x240` bit 4): **not touched**.
   - The refresh first clears `+0x23C` bits 0x1A (`+0x969E20`), so each refresh starts from the
     game's state: an override has to be given at every refresh, not written once.
3. **Where the marker's flags go:** every setter (`+0x96A020`, `+0x96A000`, `+0x969E00`,
   `+0x969E20`, `+0x96EA20`) ends in `+0x96B450`, which queues the marker (under a lock) for the
   UI. The only readers of `marker+0x23C` / `+0x240` in the marker's code are `+0x96CC40` and
   `+0x96D1C0`, which copy them into two UI pins: `marker+0x228` (`+0x6F45F0` / `+0x6F4580`, a
   module also fed by the map at `+0x7F5940` / `+0x7FBC70`) and `marker+0x218` (`+0x7FA870` /
   `+0x7FA830`, the map module, `+0x7Fxxxx`). The script natives at `+0xCF2A20`, `+0xCF2A30`,
   `+0xCFFF10`, `+0xCFFF20` only **set or clear** these flags; no native reads them back. So
   nothing in the game's logic decides by them. [static, high on the reads; medium on "nothing
   else": a field offset scan cannot prove a reader in another class never aliases]

## What is built

Two mid-function hooks inside the marker refresh, right after its `OCCUPIED_STATE` calls
(`+0x963A39` and `+0x963CCA`; rbx is the location, eax the answer). For a garrisoned town or
castle (overrun's list, refreshed each load) the answer is made 1 there only. Then the game's own
refresh `+0x963930(dest)` is called once for each listed place, so the map redraws at once. Taking
the word away (or overrun off) empties the list and refreshes them again: the game's own look
returns. A new load empties the list without a refresh (the old locations may be gone).

Every code byte the hooks rely on (the refresh's start, both call sites with their next
instructions) is compared before hooking; on a mismatch nothing is hooked and the log says so.
The hooks are only made when `map` is first used.

## What is not known (the headset test)

- Whether a **castle** (kind 25) shows anything: the town path (`+0x963CC5`) checks kind 0 only,
  and the first path needs the kind's "shows occupation" byte. A castle may stay as it was.
- Whether `LABEL_OCCUPIED` is set on towns (if not, the label stays the plain one).
- What bit 8 looks like on the map (expected: the occupied red / the danger tint of a held town).
- The log's summary counts the refreshes drawn occupied (`map N markers, M refreshes`).
