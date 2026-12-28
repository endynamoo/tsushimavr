# Food and morale: how a freed village lives

The owner, 2026-12-22: "Hiring fighters should take food, its what the strawmen fought for, but this means
we should develop a morale system too, just something that goes up if theyre needs are being met and they
have food,water,shelter,and supplies."

**State (2026-12-22):** wired as far as the economy is (production, needs, saving, the War page, the log) and
self-tested. **Untested in the headset.** Hiring itself waits for the followers (WP6), and the Talk page is not
opened by anything in the game yet ([DIALOGUE.md](DIALOGUE.md)); until then food is given from the War page.

| File | What it is |
|---|---|
| `src/game/Morale.h` | the rules and the tuning table (pure) |
| `src/game/Economy.h`, `EconomyPlay.h` | where Food comes from; reloads |
| `src/game/EconomyGame.cpp` | the wiring, the War page's line and its **Feed** row |
| `src/game/Dialogue.h`, `DialogueLines.h`, `InGameMenuTalk.h` | what they say of it, the needs beside the talk |
| `tests/morale_selftest.cpp` | the checks; `--play` prints villages hour by hour |

## In one minute

- **Food** is a new good, the mod's own. Rice villages make most of it. It hires fighters, and it can be given
  to a village.
- Each freed village has **one morale**, shared by its people and the fighters hired from it. It is shown as one
  word: **Hungry, Worn, Wary, Steady, Loyal**. The number behind it is only in the log.
- It goes up while their four needs are met. It slips slowly when one is missing, never under a floor.
- **A player who ignores all of it** still has every village at Steady within about three hours of play, still
  collects at full rate or better, and can hire. **One who feeds a village** gets Loyal: cheaper fighters, more of
  them, who hold better, and a little more from the village.
- Nothing happens while the player is away: everything runs on play time (no pause, menu, cutscene or load).

## The four needs

| Need | Met | Short | Missing | What decides it |
|---|---|---|---|---|
| **Food** | enough, or plenty | short | none | a larder: their own fields fill it, mouths empty it, the player can add |
| **Water** | clean | cloudy | foul | the Mongols foul the well when they are driven out or beaten off; it clears by itself in 20 minutes |
| **Shelter** | sound | patched | none | the book's restore stage (2 or more, 1, 0) |
| **Supplies** | enough | low | none | what lies in the store, in minutes of the village's own work (45 or more, 15 or more, less). Collect empties it |

**Up:** 6 an hour for each need met, none while they have no food. **Down:** 2 an hour for each need missing.
Short does neither. Left alone they climb to 75 (Steady) and stop; past that takes **plenty** in the larder
(10 Food). Rice country gets there in its own time, anywhere else sooner if someone brings it. The Mongols taking
the village empties the larder and puts morale back to 40 if it was higher.

Collecting makes Supplies "none" for the next 15 minutes of play. That is one of four needs for a quarter of an
hour, so it costs a village almost nothing; emptying it is not punished.

## Numbers, all [guess]: for the owner to judge

`Morale.h Tuning`, in one table:

| Mood | From | Fighters at one time | Food each | Holds (WP6) | Work |
|---|---|---|---|---|---|
| Worn | 0 | 1 | 12 | 70% | x1.00 |
| Wary | 35 | 2 | 10 | 85% | x1.00 |
| Steady | 55 | 3 | 8 | 100% | x1.05 |
| Loyal | 80 | 4 | 6 | 120% | x1.15 |

**Hungry** is not a level: it is said, whatever the level, when there is no food. Hungry people still hire on, at
their level's price: a bowl is what they come for. Work is never under x1.00.

| Rule | Value |
|---|---|
| A village just freed | morale 40, empty larder, foul well |
| Floor | 25 |
| Eats an hour (Freed, Restored, Thriving) | 3, 5, 7, and 1 for each fighter hired from it |
| Grows an hour | 1, 5, 8; rice country 3 more |
| The larder | holds 20; 10 is plenty |
| One **Feed** | up to 10 Food |

**Where the player's Food comes from** (`Economy.h`):

| Source | Food |
|---|---|
| Rice village | 12 an hour, scaled like its Supplies: Freed x0.5, Restored x1, Thriving x1.5, fortress, Plunder and work bonuses |
| Every other village | 2 an hour, scaled the same |
| A camp or fortress that falls | 6 x (fort + 1), x2 when Unseen |
| A raid beaten off | what waits there, x1.5 |

So a restored rice village pays for one fighter in about an hour, and a camp for half a fighter or more.

What `morale_selftest --play` shows, collecting every hour, restored in the second hour and thriving from the fifth:

| Village | 1 h | 2 h | 3 h | 5 h | 8 h |
|---|---|---|---|---|---|
| Left alone | Hungry 35 | Wary 54 | Steady 73 | Steady 75 | Steady 75 |
| Fed once at the start | Wary 48 | Steady 71 | Steady 75 | Steady 75 | Loyal 100 |
| Rice country, left alone | Wary 48 | Steady 71 | Steady 75 | Loyal 99 | Loyal 100 |
| Four fighters hired in the second hour, never fed | Hungry 35 | Hungry 33 | Hungry 31 | Hungry 27 | Hungry 25 |
| The same, fed every 3 h | Wary 48 | Steady 65 | Hungry 75 | Steady 75 | Steady 75 |

## Where the player sees it

- **War page, map view:** one line for the village Collect is about, "Azamo: Hungry. Food none, water cloudy" (the
  two worst), and a **Feed** row while the onryō is in that village with Food its larder has room for. The row's
  number is the Food carried. Like Collect, it is done as the menu closes. With three such lines the class line
  gives way, and the test rows (Fortify and the like) give way when the rows are full.
- **Talk page:** the mood and the four needs with an icon and a word each, beside the headman and the recruiter.
  The headman takes Food (**Feed**), the recruiter's price is in Food.
- **Materials page:** "Food: 14 (for villages and fighters)".

![A village just freed: nobody has eaten](menus/menu-talk-hungry.png)
![After Feed](menus/menu-talk-fed.png)
![The War page: the third line and the Feed row](menus/menu-war.png)

Every state has its own word and the missing icons are drawn dimmed, so nothing depends on colour alone.

## Saving and reloads

- `<slot>.folk`, beside the slot's territory book: the Food carried and each village's morale, larder, well and
  fighters. Read and written with the book, so a load takes them all back together. The game's save has nothing of it.
- Craft items do not go back with a load, Food does. So a village that was collected after the save being read
  starts empty (as before) and its Food is given again: `PaidMemory::FoodPaid`. Never twice, never lost, and
  dying earns nothing.
- A save from before this has no `.folk`: no Food, and each village starts as if just freed, with a clean well.

## For the followers (WP6)

Built 2026-12-28 ([FOLLOWERS.md](FOLLOWERS.md)): `followers::Hire` makes these calls, and takes the Food for each
fighter only as they arrive on your side. Nothing else should call `HireFrom`.

`EconomyGame.h`, on the game's thread:

| Call | When |
|---|---|
| `PeopleOf(id, &folk, &sight)` + `FoodCarried()` | for `dialogue::FillFolk`: price, how many are willing, the needs |
| `HireFrom(id, price)` | before spawning: takes the Food and counts the fighter, both or neither |
| `FighterGone(id)` | a fighter died, was sent home, or never spawned |
| `GiveFood(price)` | only when the spawn failed |
| `morale::BandOf(folk.Level()).holdPercent` | how well one from there holds: when to fall back, how close they stay |

## Switch

In `economy.txt`: `no_morale` turns the people off (needs stand still, no Feed, work x1.00). Food is still made and
carried. `off` turns all of the economy off.

## Log lines

- `economy: morale on: a village's people need food, water, shelter and supplies ...`
- `economy: morale: Azamo Wary 43 (food short: 2.4 of 20, +5 -6 an hour, 1 fighter(s); water foul, 12 min; shelter
  sound; supplies none)`: when a mood or a need changes, and in the economy's summary with `Food carried: 14`
- `economy: morale: Azamo: FED 10: Food carried 14 -> 4; Azamo Wary 40 (...)`
- `economy: morale: load 3: ...: 2 village(s), Food carried 14`

## To check in the headset

1. Free a village. War page: "Hungry. Food none, water foul".
2. Collect a rice village or take a camp, look for Food on the Materials page.
3. Stand in the hungry village, War, **Feed**, close the menu: the banner "Given: 10 Food", then the line says Wary.
4. Save, feed, die: the Food is back and the larder as it was.
5. Is an hour the right pace? Does Hungry read as a nudge or as nagging?
