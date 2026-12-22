# Talking to the people of a freed village (WP5, the pure half)

The owner, 2026-12-18: "dialogue systems (traders, smiths, recruiters) to spend resources". The plan is
[MACRO-LOOP.md](MACRO-LOOP.md) section 6 and WP5; who stands where is [VILLAGES.md](VILLAGES.md); voices
(v2) are [DIALOGUE-VOICE-RESEARCH.md](DIALOGUE-VOICE-RESEARCH.md).

**State (2026-12-22):** the rules, the words and the page are built and self-tested. **Nothing in the game
opens a talk yet**: no hook, no switch file, nothing seen in a headset. What the talk is about is real: the stock,
the Food and how the people live are the running economy's ([MORALE.md](MORALE.md)).

| File | What it is |
|---|---|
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

## What the game side has to do

Not built. In the order a talk needs them:

1. **The page.** Add `kPageTalk` with `AddPage` after the seven. `InGameMenu.h`'s machine already keeps it off
   the first page and closes the menu on Back and B (`HiddenPage`), but `InGameMenuGame.cpp OpenLocked` still
   cuts its own list to `kMaxPages`: that must skip hidden pages the same way, or Talk is the page dropped.
2. **The start.** The walk-up (or the prompt at a `vendor` spot) fills `Facts`, calls `Open`, then
   `ingamemenu::OpenPage(kPageTalk, ...)`. False from `Open`: show no prompt.
3. **Facts**, on opening and a few times a second while the page is up (then `Update`):

   | Field | From |
   |---|---|
   | phase, name, timesLost | the territory book (`PhaseOf`) |
   | plan, waiting, perHour, full | `FillEconomy(stockMs, villages::PlanOf(...), fortresses freed, Plunder)` |
   | purse | the craft bank or the ledger, whichever pays |
   | food, needs, mood, feedLot, foodEach, hiresLeft, fighters | `economy::PeopleOf` and `FoodCarried` (EconomyGame.h), through `FillFolk` |
   | waitingFood, foodPerHour | `FillEconomy`, with the rest of the stock |
   | chapter, regionFree, trialOpen | `campaign::Update` |
   | heldNear, nearName, nearDir, nearM, nearFort | the raids' threat reach (`raids.txt threat`), nearest first |
   | raids | raids beaten **at this village** since it was freed: the book does not count these yet; leave -1 |
   | daysFree | days of the game's clock; leave -1 while there is no reader |
   | party, fallen, warband | WP6; party -1 greys Hire ("nobody to send yet") |
   | can | `AskBit`s of the requests this build carries out |

4. **The requests** (`Choose` gives one; carry it out, `Update` with fresh facts, then `Resolve(seq, result)`).
   Call `Refusal(request, facts)` with facts read under the book's lock **right before paying**; not empty:
   `Resolve` with `ok` false and that text. `ok` false must mean nothing changed hands.

   | Request | Do | Result |
   |---|---|---|
   | Collect | `economy::Collect` in one step with the book's stock, then pay it in | `got`: what was paid |
   | Trade | take `pay`, give `get`, both or neither | |
   | Feed | `FeedVillage(id, &given)` | `food`: what was given |
   | Hire | `HireFrom(id, request.food)`, spawn one follower (WP6); `FighterGone` and `GiveFood` if the spawn fails | |
   | OpenSmith | open the Equipment page's smith view | ends the talk |
   | MarkCamp | mark `place` on the map and the War page | |
   | News | read the held places near again | |

5. **The memory:** `Load` with the slot's territory book, `Save` when a talk ends.
6. **Closing:** Leave and B close the menu (`Action::Close`): then call `Choose("leave", ...)`. When
   `view().ended` for another reason (the smith's page opened, the player was moved away), close it.
   `view().text` is then the farewell: a banner, or a voice line in v2 (`view().voice` says which kind fits).
7. **The log:** `AskLine` and `ResultLine`, one each per press:
   `dialogue: headman of Azamo: "Collect" asked (#1 Collect): gives 34 Supplies`, then
   `dialogue: headman of Azamo: #1 Collect -> 34 Supplies`.
8. **The switch:** `dialogue.txt`, registered like the others (ShippedDefaults.h, LauncherCore.h, uninstall.ps1).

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
