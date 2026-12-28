# Talking to the people of a freed village (WP5)

The owner, 2026-12-18: "dialogue systems (traders, smiths, recruiters) to spend resources". The plan is
[MACRO-LOOP.md](MACRO-LOOP.md) section 6 and WP5; who stands where is [VILLAGES.md](VILLAGES.md); voices
(v2) are [DIALOGUE-VOICE-RESEARCH.md](DIALOGUE-VOICE-RESEARCH.md).

**State (2026-12-28):** wired into the game and self-tested. **Untested in the headset.** Walk up to the headman,
recruiter, smith or trader of a freed village, look at them and press the right trigger: the Talk page opens, and what
is picked happens at once in the running economy ([MORALE.md](MORALE.md)), the smith's purse or the tales. Hire stays
greyed ("nobody to send yet") until the followers are there. Nobody is seen at the spots yet: that is other work.

| File | What it is |
|---|---|
| `src/game/DialogueGame.cpp` | the game side: who is in reach, the prompt, the facts, the payments, the log |
| `src/game/DialoguePlay.h` | its rules, pure: `dialogue.txt`, the spots, the facts from the book, one talk (`Session`) |
| `src/game/Walkup.h` `TalkGate` | whose the right trigger is |
| `src/game/DialogueLines.h` | every line, with when it is true |
| `src/game/Dialogue.h` | facts, the graph, the requests, prices, memory |
| `src/game/InGameMenuTalk.h` | the page (`Page(view, facts)`) |
| `tests/dialogue_selftest.cpp` | the checks; `--talk 20` prints talks to read |

## The graph

One graph for the four roles; each answer is one word, four at most besides Leave. An answer in **bold** asks the game side
for something and moves on only when it was done.

```
Headman    root --**Collect**--> paid --**News**--> news --**Mark**--> marked
                 --**Feed**-----> fed --**Feed**--> fed ...
                 --**News**-----> news
                 --People-------> folk
Recruiter  root --**Hire**--> hired --**Hire**--> hired ...
                 --Trial-----> trial --**Mark**--> marked      (the region's trial is open)
                 --Ask-------> folk
Smith      root --**Forge**--> (the talk ends, the smith's page opens)
                 --Ask-------> folk
Trader     root --Buy---> the shelf: up to 3 goods --**good**--> bought --Buy--> the shelf
                 --Swap--> what to give (3 of it) --> what for --**good**--> swapped --Swap--> ...
                 --Ask---> folk
Everyone   Back to root, Leave to the end; a request refused --> failed (nothing changed hands)
           a raid --> raid (only Leave); beaten off --> root; lost --> lost (only Leave)
           their part of the village closed without a raid --> shut (only Leave)
```

- **Who is there:** the headman from Freed, the recruiter from Restored, the smith and the trader at Thriving
  (`RoleOpens`). `Open` returns false for a village the Mongols hold. During a raid they answer in one line.
- **Greyed or not there:** an answer that could work later is greyed and says why ("Hire: 6 Food short", "Hire:
  nobody else is willing yet"). Feed is there whenever the village could be fed, greyed with nothing to give.
  One that says what is already so (Mark, when it is marked) or that this build cannot do is left out.
- **A second visit to the root** in one talk says "What else?", never another greeting.
- **A raid in the middle** takes the page at once. A payment still out is answered as usual: refused, nothing
  is taken; made, the page shows what was handed over under the raid's line.
- **No answer from the game side in 5 s:** the talk goes to `failed` and says to check what you carry.

## Which line is said

1. Only lines that are **true**: every bit in `need` holds, none in `bar`. A fact that is not known sets no bit,
   so nobody guesses (raids -1: nobody mentions raids). How they live (hungry, fed, foul water, no roof, worn,
   loyal) is such a fact: the hungry and the fed do not say the same things.
2. Not one **this person** said in the last 6 talks, and rather not one **anyone** said in the last 4.
3. Of those, the one most **about now**: the first meeting, then a raid or a death since last time, then the
   particular (a full store, a camp near), then the usual (phase, region, temper). What this person has told
   once goes behind everything they have not told yet, unless it is news again.
4. A tie falls by who is speaking, so two villages in the same state open differently. Each person has one of
   three tempers (dry, tired, blunt), fixed by who they are.
5. Everything true said lately: the one said longest ago.

`Memory` holds this (who was met, how often, what was said, the raids and deaths as of then). It is one small
text (`Save` / `Load`), one per save slot.

## How to add a line

Add a row to `kLines` under its role and slot:

```cpp
{kH, Slot::Greet, kRestored | kWeavers, 0, "Three looms are running. I keep going to look."},
```

- `need` everything the line claims. A raid count needs `kRaidMany`, a place's name `kNear`, days `kDays`
  (the test enforces these).
- At most three rows of 42 letters with the longest names in; plain ASCII; it ends in a full stop or a question mark.
- The player is "you": no he, she, lord, name or trade. Tsushima in 1274: no tea, cotton, weeks, temples or
  clans by name (the test holds the list).
- Do not describe what the player can see and find false. Say what someone did.
- Whatever is true, a slot must have a line left (`need` 0, or one for each phase), or the page comes up empty.
- Run `dialogue_selftest` (it fails for a line that is never said) and read `--talk 20`.

A changed text counts as a new line in the memory, so nothing needs a version.

## Prices: a proposal, all [guess]

The plan left the trader open. `Prices` and `kGoods` in `Dialogue.h`; the hire price is `Morale.h`'s:

| Rule | Value |
|---|---|
| Hire | **Food only** (the owner, 2026-12-22): 12, 10, 8 or 6 each by the village's morale; a quarter off after a clear that lost nobody (Warband). How many will come goes by morale too (1 to 4) |
| Feed | up to 10 Food at a time, nothing asked back |
| The shelf | 3 goods, changing every 2 h of play. Steel is always one; the others turn. Never what the village makes itself |
| Bamboo | 3 for 15 Supplies |
| Cloth, Linen, Ore, Leather | 2 for 20 |
| Steel | 1 for 20 |
| Silk, Silver | 1 for 30, from chapter 2 |
| Gold | never sold or swapped: only the mint makes it |
| Swap | 3 for 1 in a tier: Bamboo, Cloth, Linen / Ore, Leather (Yew and Wax tree wood can be given, not taken) / Steel, Silk, Silver |

Nothing is bought back for Supplies, so no round of trades gains anything, and no good is cheaper than the
village that makes it: riding the circuit stays the better way (`dialogue_selftest` Trades).

## In play

### Who stands where

`villages.txt`'s `vendor` lines first, each one person at its spot (`off`: nobody). A role with no line of its own
stands where the plan says, unless the village's line names its roles and leaves it out:

| Role | Without a line | From |
|---|---|---|
| Headman | the village's centre (the map's own point for it) | Freed |
| Recruiter | 6 m east of it | Restored |
| Smith | the game's swordsmith within 100 m, else its tailor, else 6 m west of the centre | Thriving |
| Trader | the game's merchant within 100 m, else 6 m north of the centre | Thriving |

**The shipped `villages.txt` has no vendor lines**, so today everyone stands at these default places, and the headman of
every freed village can be spoken to without editing anything. Put a spot closer to a house with the editor
([VILLAGES.md](VILLAGES.md)).

- **The prompt**, on the banners' strip: "Headman: right trigger to talk", within 3 m of a placed spot or 8 m of a default
  one at the centre (a map point is not an exact place), looked at within 40 degrees. With a blade in the hand it says to
  put it away. None in a fight, in the saddle, with the bow or a gadget out, or with `menu_button.txt game`.
- **The trigger** is the talk's from the least squeeze until it is let go. Loot, a door, a way through, an activity and the
  horse in reach go first. A prompt of the game's that no row of `Walkup.h` names does not (its merchant's, for all we know:
  the talk and vendor text ids are still unknown); a hand's touch still does that one. The log names its text id.
- **On coming near** a banner says where the headman is, once a village and again after 15 minutes: "Azamo: the headman is
  40 m north. Walk up to talk".
- **It ends** with Leave or B (a farewell on the strip), a fight, a cutscene, a load, 4 m more than the reach away, or 8 s
  after a raid's or a lost village's one line: a raid does not wait for a reader.

### When it is paid, and why at once

The War page's Collect waits until the menu closes, because that page stops the game's time, and with it the game's thread,
which makes every payment (bout 400, 17:16:04.909: "0.0 second renders/s" under a full stop). A talk goes on from what
was just paid (collect, then feed; swap, then buy), so it cannot wait. The Talk page holds the game at a near stop
instead (`KeepPlayView`, x0.01), as the Samurai page does: there the game's thread kept coming 40 times a second (bout 410,
12:08:25.018: "40.0 pairs/s"), and the headset keeps the play view in native stereo. Under a full stop it goes to the flat
floating screen after half a second (bout 400, 17:15:46.426: `play -> menu, map or loading (camera not posed for a while)`).

So a press is carried out at the game's next image, **once**:

1. The menu's thread puts the request in a queue of one; until it is answered no other can be asked (`Session::Press`).
2. The game's thread takes it out (`Take`), reads every fact again and asks `Refusal` again.
3. The payment looks a last time in the one step that makes it: the book's own lock for the stock (`Book::TakeStock`), the
   purse's for a trade (`GearGame.h TradeMaterials`), the larder's for Food. The bank may say no (the game's own counts
   refuse a full count or a kind never had): the goods come first, so nothing was taken for them, and a part that had
   moved is put back (`GearForge.h TradeThrough`, `GiveThrough`). A village not paid in full keeps its stock.
4. A load in between drops it unpaid. A game that stands still for 5 s has it taken back out of the queue: "the game does
   not answer: nothing was paid". When the page is gone by the time it is paid, a banner says what came of it.

Goods go through `gear::GiveMaterials` and the forge's purse: the mod's ledger, or the bank set with `SetForgeBank`. Food is
always the mod's own. Nothing here writes the game's memory or its save itself.
There is no page without a headset ("Play flat"): the menu is the headset's.

### What each request does

| Request | Does | Refused when |
|---|---|---|
| Collect | `economy::CollectFrom`: the stock out of the book, into the purse, remembered over a reload as the War page's | raid, lost, nothing waiting, gear off |
| Trade | `gear::TradeMaterials` | too little to pay with, no room for it, the bank refuses the kind |
| Feed | `economy::FeedVillage` | no Food, larder full |
| News | the held places near, read again | |
| MarkCamp | picks the place's tale, as the War page does (guiding wind and all) | offered only for a place on an open tale (dug in, `quests.txt` on) |
| OpenSmith | turns the panel to Equipment, whose pieces have the smith's work | `perks.txt off` |
| Hire | `HireOne` in `DialogueGame.cpp`, **the one call site**: Food taken, then `Hiring::hire(village, 1, food, &why)`; all given back when it says no | until `SetHiring` was called: "nobody to send yet" |

Not known, so nobody speaks of it: raids beaten at this village, days since it was freed, night, and the regions' trials
(no trial can be fought yet).

### The memory

`<slot>.talk` beside each of the territory book's files, written and read with it (`BookWatcher`), so a load takes it back
or forward with the save. It holds its own play clock ("you were gone long", the trader's shelf). A save from before has
none: nobody is known. A talk that is on when a load comes is over first, and writes nothing into the other game's.

### dialogue.txt

Shipped on. `off`; `no_news` (no banner for the headman); `reach <m>` 1 to 10 (3); `centre <m>` 3 to 30 (8);
`facing <deg>` 10 to 180 (40); `stop <x>` 0.001 to 0.25 (0.01).

### Log lines

```
dialogue: in Azamo (Freed): headman at (...), the village's centre; recruiter ..., not there yet; ... you are at (...)
dialogue: the headman in reach: 6.2 m from the village's centre, 12 deg off: the prompt
dialogue: the headman in reach (5.1 m) but not looked at (80 deg off): no prompt
dialogue: headman of Azamo: talk 3 begins, 6.0 m from the village's centre: Freed; waiting 34 Supplies; you carry ...
dialogue: headman of Azamo: "Collect" asked (#1 Collect): gives 34 Supplies
dialogue: headman of Azamo: "Collect" -> 34 Supplies (#1)
dialogue: headman of Azamo: the talk is over after 14.2 s, 3 answer(s): left
```

### To check in the headset

A freed village is needed. Without one: `dev` in `fortress_react.txt` adds **Win** to the War page (the nearest place won);
back up the save first.

1. Ride into the village. A banner says where the headman is. Go there and look around: the prompt comes up on the strip
   and the right hand ticks. (Is the spot reachable, and 8 m right? The log has both places.)
2. Right trigger: the Talk page, the village still in view behind it, no floating screen. Pick **Collect**: the goods show
   on the page at once. The Materials page has them, once.
3. **Feed**, **News**, **Leave**: the farewell on the strip. Talk again: other words, and Collect is greyed.
4. Save, talk and collect, then load that save: the headman says what was said before it, the Supplies are not paid twice.
5. A Restored or Thriving village: the recruiter (Hire greyed, "nobody to send yet"), the smith (**Forge** opens
   Equipment), the trader (buy Steel for 20). Where the game's own merchant stands: which prompt won?

## The page

![The headman, first draft and now](menus/menu-talk-headman-before-after.png)

Drawn with the mod's own menu code (`menu_ink_selftest --preview`, `tools/menu_ink_image.py`). "Before" is this
page's own first draft; there was no Talk page before. Looking at that draft changed:

| What fell short | Now |
|---|---|
| Two buttons said Back and did different things; Leave was there twice over | The foot's button is Leave, always in the same place; Back is only a step back in the talk |
| The person was as small as a piece of gear | A larger portrait, the same size on every turn of a talk |
| Three rows of small facts under the words | What the business stands at moved under the name (what is made an hour, "With you: 1 of 4"); one line stays |
| The shelf said "20 Sup." | "for 20", and the lit one in full: "2 Leather for 20 Supplies. You have 0." |
| Cloth and Linen were the same picture | Each its own |

**How they live** stands under the answers at the headman and the recruiter: the mood in one word, then the four
needs, each with an icon and a word (dimmed when missing). It is not shown in a raid or in a lost village.

![A village just freed, nobody has eaten](menus/menu-talk-hungry.png)
![After Feed](menus/menu-talk-fed.png)

The words are the page's largest running text (0.86 degrees high, the other pages' lines 0.72). Not yet read in a
headset. Pictures of every turn: `menus/menu-talk-*.png`. The four portraits, the header, and the bamboo, linen,
leather, silk, silver, gold, food, water, shelter, store and people icons are painted by `tools/menu_art_bake.py`; its new `--add NAME` paints only the
named pictures and keeps the rest.
