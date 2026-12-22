# The onryō's paths: four classes, one a jutsu school (design and v1, 2026-12-18)

> **Status:** design, and a first version behind `classes.txt` (shipped off) on `feat/jutsu-classes`.
> Nothing here has run in the game yet. Every number is a starting value for the headset to tune.

The owner, 2026-12-18 (verbatim): "Class attack sounds goes on and let's build classes based off jutsu
schools in a way that blends with the lore".

Related: [JUTSU-TREE.md](JUTSU-TREE.md) (the four schools, the arts, Tama), [JUTSU.md](JUTSU.md),
[SAMURAI-CREATOR-RESEARCH.md](SAMURAI-CREATOR-RESEARCH.md) (the Samurai page, the class voices and
efforts), [MACRO-LOOP.md](MACRO-LOOP.md) (the three play styles and their rewards),
[KI-LEVELS.md](KI-LEVELS.md), [SPIRIT-CREATOR.md](SPIRIT-CREATOR.md) ("Create your samurai", then Rise).

---

## 0. For the owner (the short version)

The onryō comes back from death carrying one thing: its grudge. **A class is the shape the grudge
takes**, one for each school of the arts. Every art stays open to every class (a class is a calling,
not a cage); the class makes its own school's arts cheaper and stronger, gives one signature passive,
and dresses and voices the samurai as the Legends class that fits it (the player can still change the
look and the voice afterwards).

| Class | Meaning | School | Strengths | Passive | Look (default) | Voice and attack sounds | Style |
|---|---|---|---|---|---|---|---|
| **Yaiba** 刃 | "the blade": the grudge kept in the sword | Combat 武 | Urami, and Mushin, Iai and Raiken, cost x0.75 Ki | **Ichigeki** 一撃 "one strike": Ki from standoffs won and decapitations x1.5 | Samurai, Blood | Samurai | duelist, the solo fighter |
| **Raika** 雷火 | "lightning fire": the grudge called down from the sky | Elements 天 | Onibi and Ikazuchi cost x0.75 and strike x1.25; arrows and bombs cost x0.75 | **Hinoko** 火の粉 "sparks": Ki from every kill x1.5 | Hunter | Hunter | spirit caster at range, the siege-breaker |
| **Kannagi** 巫 | "the medium": the one the dead speak through | Spirit 霊 | Gofu, Hitodama, Tsukumo, Bunshin and Genjutsu cost x0.75 (Gofu, Hitodama, Tsukumo, Bunshin x1.25 power); the gourd x0.75 | **Tamayobi** 魂呼び "calling the soul back": out of combat, Ki returns twice as fast | Ronin | Ronin | warden and summoner, the squad leader |
| **Kagerō** 陽炎 | "the heat haze": seen, never caught | Stealth 影 | Sumigakure costs x0.75 and lasts x1.25; Kage-Kubi, smoke and kunai cost x0.75 | **Utsuroi** 移ろい "fading": every pace is noticed x0.85 | Assassin (on the heroine's body: Samurai, Ink) | Assassin | stealth, the shadow |

**Starting jutsu** (the owner, 2026-12-18: "Classes work but I dont see what the difference is besides
the looks, are the starting jutsus different?" ... "Yes do both, starting jutsu per class"): each class
starts with one rank of its own school's art already learned, free, once a save (section 2.5):
Yaiba **Urami II (Tatari)**, Raika **Ikazuchi II (Inazuma)**, Kannagi **Hitodama II (Shiryō)**, Kagerō
**Reigan**. A click on the Class row shows the class on the page's left side: its school, what the
school's jutsu get, its passive in plain words and its starting jutsu (section 3).

**Switching:** the Samurai page's new **Class** row (one word), free, any time in v1. At the spirit
start ("Create your samurai") the row is on the same page, so the first class is chosen before Rise.
A class is kept per save slot with the look. Picking a class sets its look and voice; the Look and
Sounds rows still change them afterwards. "None" is a choice too (no class: every school as today).

**Decisions for you (one line each):**
1. The four names and the four passives (section 2), and "a class is the grudge's shape" as the lore.
2. No penalty out of school in v1 (`other 1`): or should other schools' arts cost more (e.g. x1.25)?
3. Switching: free and any time (v1), or only out of combat (like the tree's Reset), or at a shrine?
4. Ship it on for the beta after one headset run?

---

## 1. The lore: what a class is

The onryō rose on the beach at Azamo with nothing but its grudge (urami 怨). The schools of the arts
(JUTSU-TREE.md 2.1) are the ways that grudge can reach the living: the blade (Combat), the sky
(Elements), the dead (Spirit) and the shadow (Stealth). A class is the way it reaches most easily: the
first thing the onryō remembers when it rises. It does not close the other ways; it makes one of them
the onryō's own.

Each name is an ordinary Japanese word with a meaning that fits its school, short, a word in the
button's font; none is taken from another game's ability list or the base game:

- **Yaiba 刃**, the blade's edge. The onryō whose grudge lives in steel: it answers a challenge (a
  standoff) and a severed head with more of itself.
- **Raika 雷火**, a fire set by lightning. Both Elements arts in one word (Onibi's ghost fire,
  Ikazuchi's thunder): the grudge falls from above, and every death feeds the fire.
- **Kannagi 巫**, the medium between the living and the dead (an old word, used for any gender). The
  dead come to the onryō's call: its wards (Gofu), its healing souls (Hitodama), its spirit kunai
  (Tsukumo) and its shadow double (Bunshin). Its passive is named for **tamayobi**, the old rite of
  calling a soul back into the body.
- **Kagerō 陽炎**, the heat haze over a summer field: you see it shimmer, you never catch it. Ink and
  smoke (Sumigakure), the neck from behind (Kage-Kubi).

Player text is "you", "the onryō", "your samurai"; never a gendered word and never the base game's name.

## 2. The four classes in detail

Numbers are `classes.txt`'s defaults: `cost 0.75` (the school's Ki), `power 1.25` (the school's
jutsu), `other 1` (no penalty elsewhere). A cost is the Ki pool's own (`ki.txt cost <ability>`,
`ki::Config::costs`), so a two-hand cast still adds its quarter on top (x0.75 x1.25 = x0.94), and a
player's own `ki.txt` cost is scaled, not replaced.

### 2.1 Yaiba 刃 (Combat 武): the duelist

- **School:** Urami 1 -> 0.75 Ki. The Combat school's other abilities (JUTSU-TREE.md 4.3 "also
  yours"): Mushin 1 -> 0.75, the Iai Flash's per-kill cost 1 -> 0.75, Raiken 1 -> 0.75.
- **Power:** none in v1. Urami's power is a threshold (two hands: the burst at 2 marks, not 3), not a
  number to scale; v2 could make Yaiba's Urami burst at 2 marks with one hand.
- **Passive, Ichigeki 一撃 "one strike":** `gain standoff_win` x1.5 (1 -> 1.5 Ki), `gain
  decapitation` x1.5 (0.5 -> 0.75).
- **Look:** Samurai, Blood (`samurai_blood`, both bodies). **Voice:** Samurai, and with `classsounds
  on` its attack efforts.
- **Macro loop:** the solo fighter's rewards (MACRO-LOOP.md 1.2), **Swift** and **Unbroken**. v2: Tama
  x1.5 for standoffs and duelists (`skill_tree.txt` deeds `standoff_win`, `elite`).

### 2.2 Raika 雷火 (Elements 天): the storm caster

- **School:** Onibi 1 -> 0.75, Ikazuchi 2 -> 1.5. The Hunter's tools: an arrow 1 -> 0.75, a bomb 1 -> 0.75.
- **Power x1.25:** Onibi's ball is a quarter bigger (`onibi` size), Ikazuchi's bolt does a quarter
  more damage (two strikes -> 2.5; two hands 5).
- **Passive, Hinoko 火の粉 "sparks":** `gain kill` and `gain clean_kill` x1.5 (0.25 -> 0.375).
- **Look:** Hunter (both bodies). **Voice:** Hunter.
- **Macro loop:** the fortress waves (MACRO-LOOP.md 3): many enemies, kills refuel the casts. v2:
  Tama x1.5 for raids held and fortresses freed.

### 2.3 Kannagi 巫 (Spirit 霊): the warden

- **School:** Gofu 1 -> 0.75, Hitodama 1 -> 0.75, Tsukumo 2 -> 1.5, Bunshin 2 -> 1.5, Genjutsu 2 ->
  1.5. The gourd (the healing drink) 1 -> 0.75.
- **Power x1.25:** Gofu 3 -> 4 talismans (two hands 5 -> 6), Hitodama's heal 25% -> 31%, Tsukumo 3
  -> 4 kunai and a quarter longer, Bunshin 3 -> 4 echoes. Genjutsu: none (a threshold).
- **Passive, Tamayobi 魂呼び:** out of combat, `regen` x2 (0.05 -> 0.1 Ki/s, up to `regen_to`; the
  tree's Inori raises that ceiling, so the two add up).
- **Look:** Ronin (the hero's model); Guardian on the heroine's (her only Ronin piece is a hat:
  FEMALE-SAMURAI.md 7.6). **Voice:** Ronin.
- **Macro loop:** the squad leader (MACRO-LOOP.md 7, followers). v2: **Warband** rewards, and when
  followers exist, one follower more (the perk Command's lever) instead of a Ki passive.

### 2.4 Kagerō 陽炎 (Stealth 影): the shadow

- **School:** Sumigakure 1 -> 0.75 (or a smoke bomb, as today). Kage-Kubi 1 -> 0.75, a smoke bomb
  1 -> 0.75, a kunai 0.2 -> 0.15. The earned Stealth arts (Kagefumi, Reigan, Nukegara, Shijima) are
  in the school too: x0.75 once built.
- **Power x1.25:** Sumigakure's ink lasts a quarter longer (8 -> 10 s; two hands 12 -> 15).
- **Passive, Utsuroi 移ろい "fading":** `notice`, `notice_creep`, `notice_stand` and `notice_run`
  x0.85 (sneak.txt, after the tree's own words: the tree's Nukiashi then the class, so they stack).
- **Look:** Assassin (the hero's model); Samurai, Ink on the heroine's (she has no Assassin set).
  **Voice:** Assassin.
- **Macro loop:** **Unseen** (MACRO-LOOP.md 1.2, 8). v2: Tama x1.5 for assassinations.

### 2.5 The starting jutsu (2026-12-18)

Every tier-0 art (Urami, Onibi, Ikazuchi, Gofu, Hitodama, Tsukumo, Bunshin, Genjutsu, Sumigakure) and
Mushin, Iai, Raiken and Kage-Kubi are every player's from the start (JUTSU-TREE.md 4.3), so giving one
of them would change nothing. The gift is the school's first rank that is not: the first upgrade of
its signature art where the school has no tier-1 art, the first tier-1 art that casts in this build
where it has.

| Class | Starting jutsu | Tier, its price | Why |
|---|---|---|---|
| Yaiba 刃 | **Urami II, Tatari**: a burst passes a mark on | 2, 2 Tama | Urami is Combat's only tree art; Tatari makes the duelist's grudge spread from the first fight. |
| Raika 雷火 | **Ikazuchi II, Inazuma**: the bolt jumps to 2 more | 2, 2 Tama | the storm caster's crowd answer; Elements has no tier-1 art. |
| Kannagi 巫 | **Hitodama II, Shiryō**: more healing for each enemy slain near | 2, 2 Tama | the medium calls the souls of the slain (the passive's tamayobi); Spirit has no tier-1 art. |
| Kagerō 陽炎 | **Reigan**: every enemy near glows through walls | 1, 1 Tama | Stealth's one tier-1 art that casts in this build (Kagefumi, Nukegara, Shijima are coming later). |

- **When:** the first time a class is walked on a save, once the menu is closed (Rise at the spirit
  start, or the Samurai page closed), the class unchanged for 3 s and 3 s after the game read a save
  slot (so a load's own class and record are in first). Clicking through the row to read the
  classes gives nothing until the menu closes.
- **How:** through the tree (`SkillTree.h GiveClassGift`): the rank is the node's from then on, no
  Tama spent and no tier gate asked; kept in the tree's save as a gift word
  `class:<class>:<node>:<rank>` (the save's format unchanged; an older build keeps the word). It is
  never counted as spent, so a respec gives nothing back for it and keeps it; the next rank costs
  what it always did.
- **A new game:** the tree's state is still the last save's until the new game's first save (a new
  game reads no record), so at the spirit start the class gift carried from the last save is taken
  off (`SkillTree.h ClearClassGift`, logged) and the new save's own waits for the "Create your samurai"
  page to be shown and closed (Rise), or 40 s when no page comes.
- **Once a save:** a second class on the same save gives nothing (logged: "this save's class gift
  was already given ... switching classes gives no more"). Already learned (bought before): nothing
  changes and nothing is kept. `skill_tree.txt off` or `all`: nothing to give.
- **The loadout:** its art goes on a free slot when there is one (the first-run loadout is full, so
  usually it waits on the Skills page, logged). A banner and the Learned chime say it.

## 3. Switching, the page and the save

- **The row:** the Samurai page's first view gets **Class** between Head and Look (7 rows; with the
  spirit start's Rise, 8: the column's most). Its label is `Class: Yaiba` (the button's word is
  "Class", `InGameMenu.h` OneWord); its icon is the school's (`school_combat`, `school_elements`,
  `school_spirit`, `school_stealth`: already in the menu art), `samurai` with no class. Each click is
  the next class: none, Yaiba, Raika, Kannagi, Kagerō, none.
- **The line:** `Class: Yaiba 刃, the blade (Combat)`, or `Class: none (click Class to choose a
  path)`. The status after a click names the class's strengths in one line.
- **The class's lines:** after a click on the Class row the page's left side is the class (until
  another row is clicked or the page is opened again; `Classes.h ClassLines`, each line at most 48
  bytes, room for the spirit start's line):

  ```
  Yaiba 刃, the blade: the duelist.
  School: Combat 武.
  School jutsu: 25% less Ki, 25% stronger.
  Ichigeki 一撃: 50% more Ki from standoffs won
  and decapitations.
  Starting jutsu: Urami II (Tatari).
  Free, once a save: yours when the menu closes.
  Click Class for the next path.
  ```

  Once given: `Starting jutsu: Urami II (Tatari), given.` / `Learned: it is on the Skills page.`;
  another class later: `Not given: one a save; Yaiba's came first.`; bought before: `Already learned:
  nothing more to give.`; no tree: `Every art is yours already: nothing to give.` The percentages
  are `classes.txt`'s cost and power; `other` above 1 adds `Other schools' jutsu: 25% more Ki.`
- **The look and voice:** a click sets the Look row to the class's set and the Sounds row to its
  voice; on the heroine's body the voice stays a woman's, the Hunter's (`classes.txt look off`: the class alone). Reset (the looks') keeps the class; a body change
  keeps it.
- **The save:** in `tsushimavr_look.json`, beside the look: `"class": "yaiba"` in `current` and in
  each slot's record (still version 1; an older build ignores the key). So a class follows the save
  slot as the look does, and a load brings back that slot's class.
- **Cost of a switch:** free in v1, any time. Proposed for later: only out of combat (the tree's
  Reset rule: no aware enemy for 10 s), since the VR menu's near stop would let a player switch
  class mid-fight.
- **Later (JUTSU-TREE.md 5.4):** the war table's four loadouts are the Legends class names (Samurai,
  Hunter, Ronin, Assassin, `WarUpgrades.h`). They map one to one onto the paths (Yaiba, Raika,
  Kannagi, Kagerō): the war table's loadout could follow the class, so there is one class, not two.

## 4. v1: what is built (`classes.txt`, shipped off)

**Pure:** `src/game/Classes.h` (the table, `classes.txt`, the costs, the power, the passives' words,
the summary line), tested by `tests/classes_selftest.cpp`. The Samurai page's row, the click, the
look and voice it sets and the save: `src/game/SamuraiCreator.h` (tested in
`samurai_creator_selftest`).

**Game:** `src/game/ClassesGame.cpp`: reads `classes.txt` (with the creator's switch read), holds the
class now (set by the creator whenever the look changes: a click, a load, a slot), and hands the words
on:

- **Costs and gains:** the class's `ki.txt` words come after the player's file and the tree's
  (`skills::KiWords`, read once a second by the XR thread's ReadKi): each in-school cost is the cost
  so far x `cost`, each passive gain the gain so far x its factor. So the Ki pool, the jutsu gate
  (`JutsuGame.cpp` CostsLocked), Mushin, the Iai Flash, Kage-Kubi and the gadgets all see the class
  with no change of their own.
- **Sneak:** Kagerō's words come after the tree's in `sneak.txt` (`skills::SneakWords`).
- **Power:** `JutsuArts.h CastIn::classPower` (1, or `power` for the class's school), set by the
  jutsu gate; the arts with a number to scale read it: Gofu (talismans), Hitodama (the heal),
  Bunshin (echoes), Tsukumo (kunai, time), Onibi (size), Ikazuchi (damage), Sumigakure (time). Two
  hands still decide the two-hand extras (three smoke bombs, more soul flames).

`classes.txt` (the game folder; nothing without it):

```
on                 # the file there is on; `off` (or no file): no Class row, no class effects
cost 0.75          # the class's school's Ki costs x this (0.25..1)
power 1.25         # the class's school's jutsu power x this (1..2)
other 1            # every other school's jutsu costs x this (1..2)
passive on         # off: no signature passive
look on            # off: picking a class leaves the look and the voice alone
```

**Log lines:**
- `classes: classes.txt read: ON; school cost x0.75, power x1.25, other schools x1.00; passives on; a class sets the look and voice`
- `classes: the class is now Raika (雷火, Elements) (was none): Ikazuchi, Onibi, arrow, bomb cost x0.75; Elements jutsu x1.25 power; other schools x1.00; Hinoko: Ki from every kill x1.5`
- `classes: Raika sets in ki.txt: cost ikazuchi 1.5, cost onibi 0.75, cost arrow 0.75, cost bomb 0.75, gain kill 0.375, gain clean_kill 0.375`
- `creator: CLASS: Raika (the look Hunter 3, the voice Hunter; was none): <the whole look>`
- `skills: CLASS GIFT: Yaiba's starting jutsu Urami II (Tatari) (urami II) learned free, no Tama spent, once a save; 0.00 Tama (...); the class gift: urami II (yaiba)`
- `skills: Raika's starting jutsu ikazuchi II NOT given: this save's class gift was already given (yaiba: urami II); switching classes gives no more`
- each cast of a school art: `jutsu: Onibi: the class Raika's school: power x1.25`, then the art's own
  line with its scaled number, and `ki: Onibi paid 0.75`.

## 5. Not built (v2 and later)

- The Tama bonus per class (section 2's "v2"), through the tree's `gain <deed>`.
- Yaiba's Urami at 2 marks with one hand; Genjutsu's power.
- The out-of-combat switching rule, and the war table's loadouts following the class.
- Kannagi's follower passive once followers exist (MACRO-LOOP.md 7).
- A class's own Legends helmet or mask (the class sets only the Look and Sounds rows).
- With `ki.txt off` (the old Resolve path) the class changes no cost (the words are Ki's).
