# The macro loop: take Tsushima back, south to north (plan, 2026-12-18)

Branch `research/macro-loop` (from `test/beta` 5c0af94c5). This is a design and build plan only:
no gameplay code was written and no probe was run for it. It ties together the systems that already
exist (the territory book, liberation, raids, fortress reactions, loot, Ki levels, sneaking, the spawn
system) into one strategy loop, and it splits the work into packages that agents can build in parallel.

**The owner, 2026-12-18 (verbatim):** "We need to work on the macro strategy of the gameplay loop.
Let's iterate on these fortresses and villages we need to take back and create phases of enemy control
and player control. I want to create dialouge systems to expand on the resources in the game and give
a way for a player to reroll requipment or upgrade it to increase its key. Meaning we need perk systems
and stats so we can manipulate them and add them to weapons you collect in the world. While resources
to make the equipment is farmed from villages. [...] So we need to finish the equipment, inventory, and
macro goals to give the player a strategy game to play while they work their way up to the north side
of the island from the south where azamo is (The beach we wake up on). For this to make more sense we
need to make it so the waves are the fortresses come organically and it's about killing the enemy fast
and not dying. We should also start building out the follower system so we can recruit strong
ninjas(Legends Models) and make generic strawmen we can recruit and have follow us on raids, which
means if we bring followers so does the enemy, the more noise you make the more they notice. This can
allow for stealthy play and clearing out a fortress by yourself which is still hard but do able. I want
each play style to feel encouraged and promoted."

"Increase its key" means its **Ki level**. The act 3 map card is another agent's task (`fix/act3-map-card`).

Tags: **[live]** seen in the owner's logs; **[static]** read from the repo or the exe; **[guess]** a
number to tune in the headset. Every name in player-facing text says "you", "the onryō" or "the
samurai", and never names the base game.

---

## 0. Where we stand (evidence)

| System | State | Evidence |
|---|---|---|
| Territory book (`Territory.h`), 72 places | **live** | `territory: 72 place(s) read from 682 map locations: 55 camp(s), 14 village(s), 3 fortress(es); 14 village region(s) hold camps` (live log 14:57:56) |
| Liberation (`Liberation.h` `Decide`) | **live, weak** | Across 29 bouts (bout368-397) there is **one** `freed (its garrison is dead)` and many `occupied (Jin died in it)` on Farmstead `0xA38F29B77A707A1E` (8 deaths, 08:01-09:29). The garrison count still reads by distance, and the place can follow the onryō after a reload (CAMPS-AND-FORTRESSES.md, bugs 4) |
| Fortress reactions (`fortress_react.txt`) | **live** | `village Town 0x77EFF9809BD01267 (level 2, fortified) is 268 m away: +4 (1 Oni), alarmed near it`; `2 alerted, 3 fortified, 4 stronghold(s)` |
| Raids (`raids.txt`, ships `on no_alert`) | **live, unseen by the player** | `Farmstead 0x84D308889482BDAC raided (raid warned)` at 07:43, then `lost (nobody came: retaken off-screen), 926 m from Jin` at 07:50. With `no_alert`, the player is never told |
| War table (`wartable.txt`) | live page; upgrades only | `upgrades: +0 from 0 villages (0 fortresses, 5 raids held)` |
| Loot (`Gear.h`, `Loot.h`) | shipped | One perk per item, Ki 1-120, 24-slot satchel, saved in `tsushimavr_gear.json` v1 |
| Ki levels (`ki_levels.txt`, ships off) | built 12-18 | Bands Izuhara 10-40, Toyotama 40-70, Kamiagata 70-100, the Khan's ring; drops at the enemy's Ki; Ki-slot perk |
| Sneaking (`SneakNotice.cpp`) | **live** | `sneak: SPOTTED by 58E488F9000 at 0.7 m (running, 442 cm/s) ...`. It models gait and posture only: **no noise model** |
| Mod-made enemies' bodies | **off for players** | Shipped `more_enemies.txt` is `48 24 12 size 3 garrison 3 person 0` (`ShippedDefaults.h:223`, "the spawner off for the release"). The owner's own file is `16 8 4` (log: `more_enemies.txt person on`) |
| Allies (Ghost Host clones) | **failed live** | bout384 08:56:25: `faction 0 Japanese, hero relationship 0 Buddy ... team 0 (the enemies' side) ... the SAME team` → `still hostile to Jin after the turn: sent away`. The team id comes from the donor roster's data |
| Game resources | read **live**; write proven for ammo only | `CraftAdjust +0x8E26C0` (`Signatures.h:169`) is called through `smokeatpoint::Adjust`, which refuses `kind >= 0x13` (`SmokeAtPointGame.cpp:667`) |
| Dialogue | nothing | The prompts are `CInteract` (0xCE) and are told apart by text id `+0x2E8`. The talk and vendor rows in `Walkup.h` have no ids yet. Playing a chosen voice line is not solved |

**What this means:** the territory loop exists, but it does not yet read as a strategy game.
- Camps rarely register as freed.
- Raids happen where the player cannot see them.
- Waves run on timers rather than reacting to what the player does.
- Nothing is earned or spent.
- Allies cannot be made.

The plan fixes these in this order.

---

## 1. The loop

### 1.1 The island as a campaign

The onryō wakes on the beach below **Azamo** in the south (the spirit start, STORY-STAMP.md) and
fights north toward the Khan. The spine is the Ki bands of KI-LEVELS.md section 8. Each region is a
chapter with a **cap** on gear Ki, and the cap rises only as the region is taken back:

| Chapter | Region (y, KiLevel.h `borders`) | Enemy Ki | Gear cap while the region is held | Cap once it is liberated | Liberated means |
|---|---|---|---|---|---|
| 1 | Izuhara (south of -2470 m) | 10-40 | 50 | 80 | its villages freed, its fortress(es) freed |
| 2 | Toyotama | 40-70 | 80 | 110 | the same |
| 3 | Kamiagata (north of +2150 m) | 70-100 | 110 | 120 | the same |
| Final | the Khan's ring (`khan` word) | 100-150 | 120 | 120 | the Khan beaten (the new story's ending) |

**The rule:** you cannot out-gear a region you have not fought for. The smith's upgrade (section 4)
stops at the cap, so freeing places is how your Ki grows, not just grinding drops.
- A region counts as **liberated** when all its villages are Freed (or Restored) and none are Lost.
- The region borders are still a guess. The owner sets them by eye on the map (KI-LEVELS.md section 3).

**Home: Azamo.** The first village freed (the `azamo` row of `FortressReact.h` `kTowns`, liberation
`m_sp_azamo_clear 0x9988E08C5C2AC3FC`) becomes the **home village**. It is where the war table, the first
smith and the first recruiter live. Every later village adds its own trade (section 5).

### 1.2 One session, three ways to play

One session is about 30 to 60 minutes. The **macro** choice is the same for every style: you open
the War page, see which places are held, dug in or under threat, and pick a target. The **micro**
fight is where the styles split. Each style gets its own reward, so none of them is the "right" one:

| | Stealth (the shadow) | Solo fighter (the blade) | Squad leader (the warlord) |
|---|---|---|---|
| Approach | Crouch and creep (notice x0.3), kill quietly, put out no heat | Go in loud, kill fast, beat the relief clock | Bring 2 to 6 followers and take on the bigger garrison the noise brings |
| What the enemy does | No alarm means **no waves** (section 3). Only the garrison is there | The alarm starts the relief clock. Waves come from nearby held camps | Party size adds heat. Relief comes sooner and bigger |
| Bonus when the place falls | **Unseen** (nobody ever SPOTTED you): the place's loot one rarity tier better; supplies x2 | **Swift** (freed before the first relief wave arrived): one extra drop at the place's Ki + 5; **Unbroken** (no death in the attempt): fort level drops by 1 on a neighbouring held camp | **Warband** (no follower lost): each follower's veterancy +1; recruit discount at the village |
| Gear that favours it | Perks Quiet, Muffled, Opening (section 4) | Perks Swift, Parry and Dodge windows, Healing | Perk Command (+1 follower), Rally (less heat per follower) |
| Risk | Spotted once means heat jumps; the relief clock starts at Critical | Death fails the attempt and fortifies (existing) | Followers who die are lost (straw-men) or wounded (Legends) |

**Kill fast, don't die:** every attempt is judged by three outcomes the log and the banner state:
**Unseen**, **Swift** and **Unbroken**. A death still fails the attempt (`fortress_react` death
verdict, already live). That is the "don't die" pressure.

### 1.3 What you earn, and where it goes

(2026-12-22: villages and camps also give **Food**, which hires fighters and feeds villages: [MORALE.md](MORALE.md).)

```
clear a camp ──► the camp's loot (gear at the place's Ki) + a supplies cache
      │
      ▼ all camps in a region's village area freed
free a village ──► production (resources/hour) · fast travel · a War point · later the smith, trader, recruiter
      │
      ▼ restore (people, then shops: fortress_react restore 1..3)
thriving village ──► more production · smith upgrades/rerolls · straw-men to hire · Legends trials
      │
      ▼ every village of a region freed and held
region liberated ──► the next chapter's gear cap · the region's fortress opens a Legends trial
```

---

## 2. Territory phases: who controls what

### 2.1 Phases (derived, not new states)

The book's five states (`Territory.h` `State`) and its v2 fields (`fort`, `restore`, `fails`) are
already enough to describe every phase. A pure `PhaseOf(const Place&)` maps them for display and
rules, so no new legal moves are needed (`CanMove` stays as it is):

| Phase (player-facing) | Book | Who holds it | What it gives / costs |
|---|---|---|---|
| **Held** | Occupied, fort 0 | the Mongols | Its garrison; it feeds relief waves to its neighbours within 300 m |
| **Dug in 1-3** (Alerted, Fortified, Stronghold) | Occupied, fort 1..3 | the Mongols | +2/4/6 garrison, Oni at 2-3, smoke (`fortress_react` ladder, live). +5 enemy Ki per level (KiLevel.h). Loot +5% per level and a tier better at 2+ (Loot.h) |
| **Contested** | Clearing | nobody | The fight. Heat and relief are active (section 3) |
| **Freed** | Freed, restore 0-1 | you | A War point (`WarUpgrades.h`), fast travel, production at x0.5 |
| **Restored** | Freed, restore 2 (people back) | you | Production x1.0; the **recruiter** (straw-men) |
| **Thriving** | Freed, restore 3 (shops open: `m_am_<town>_shops`) | you | Production x1.5; the **smith** and the **trader** |
| **Under threat** | Raided | contested | Production paused. Defend it within the answer time (raids, live) |
| **Retaken** | Lost | the Mongols | Its stock is **taken** (the Mongols' gain). It is held again and fortified +1. Its region cannot count as liberated |

### 2.2 What moves a place

| Mover | Today | Change |
|---|---|---|
| Clearing a camp | `Liberation.h` `Decide`, garrison by distance | **Garrison by mission** (CAMPS-AND-FORTRESSES.md "minimal change" 1-2): rosters whose task word `+0xD8` resolves to the camp's Occupied-kind mission; place = first read before the fight. This is the fix for the "1 freed in 29 bouts" problem |
| Failed attempt | `FortressReact` `FailedAttempt`: ride-off past 400 m, death verdict, raid or counter lost → fort +1 | Keep. Add a **ceiling of one death-fortify per place per hour of play**, because deaths at Farmstead `0xA38F29B77A707A1E` every few minutes would otherwise climb to Stronghold within one session |
| **Pressure relief (new)** | none | Freeing a camp lowers the fort level by 1 on every held camp of the same village region (not below 0). Taking the easy camps around a stronghold softens it, which is a real strategic choice |
| **Enemy pressure over time (new)** | raids: random pick among freed places, about every 25 min | Raids pick by **threat** instead of at random. Threat = the number of held or dug-in places within 1.5 km, x the place's restore value (a thriving village is a richer target), + the heat you left there. A village surrounded by Mongol camps gets raided. One whose surroundings are cleared is left alone |
| The onryō's noise | none | Heat (section 3) is kept per place after the fight. A loud clear (Critical alarm, horn, many SPOTTED) adds to the threat of the freed place for 30 min |
| Raid warnings | `no_alert` shipped, so **raids are lost unseen** (live 07:43 to 07:50) | Warn with the mod's ink banner (the path fortress alerts already use, commit 196f2a483), plus the War page's Under threat list and the smoke. No debug-panel alert |

### 2.3 The game's own map and missions

- **Freed camps:** `fortress.txt restore` completes the liberation mission and makes `m_am_<camp>`
  Available (live: "won" asks its open tasks first, FORTRESS-REACT-RESEARCH.md).
- **Towns:** restore through `m_am_<town>_occupied/_cleared/_shops` (Komatsu and Azamo today, in
  `FortressReact.h` `kTowns`). Extend `kTowns` to the other towns by a probe of their `m_am_*` ids.
- **The map:** overrun's `map` word draws held towns occupied at the marker refresh (`+0x963A39`,
  `+0x963CCA`; OVERRUN-MAP.md). For a Retaken town, the same hook should draw it occupied.
- Nothing new writes the game's save beyond what fortress.txt already does behind its backup.

### 2.4 The book's version 3

Append three fields to each line: `stockMs heatMilli lastVisitMs`. The header becomes `territory 3`.
- A v2 reader already ignores trailing fields (`Load` reads eight and stops) and any `territory ` header.
- A v3 reader reads a v2 line with these fields at 0.

`territory_selftest` covers both directions.

---

## 3. Organic waves at fortresses

### 3.1 Heat: one number for "how much they notice"

A pure `Heat.h` keeps one heat value (0 to 100) per contested place. Its inputs are all signals the
mod already has:

| Input | Source (exists) | Heat |
|---|---|---|
| A meter passes half / SPOTTED | `SneakNotice.cpp` (log `noticing (half)`, `SPOTTED`) | +3 / +12 |
| Alarm transition Normal→Alarmed / →Critical | encounter `+0x2D8`, polled by the fortress Tracker (`fortress: alarm at <name>: X -> Y`) | +15 / +30 |
| An **open kill** (a kill others can see) | `Rescue.h` `OpenKill(kind)` / `SendsRescuers(kind, anyAware)` | +4 (0 when quiet and unseen) |
| War horn | `ChallengeOverhaul.h` horn | +40 |
| Gait: run / sprint inside the place | `roommove::JinSpeed`, `Sneak.h` | +0.5/s / +1/s |
| **Party size** | follower registry (section 7) | +1/s per straw-man and +2/s per Legend while the place is Alarmed; +5 per follower at the first alarm |
| Time | | -2/s while no meter is filling and the alarm is ≤ Normal (cooling) |

Gear perks **Muffled** and **Rally** scale the inputs down (section 4). Heat is logged as
`heat: <place> 34 -> 46 (SPOTTED by ..., party 3)`, and summarised every 10 s.

### 3.2 The relief director (replaces timed waves)

A pure `Reinforce.h` director per contested place:

1. **No alarm means no relief.** Until the place's alarm reaches Alarmed (2), only its own garrison
   is there. This is what makes a solo stealth clear possible.
2. **The relief clock** starts at the first Alarmed (or heat ≥ 50):
   - first relief at `delay` = 60 s − heat/2 (at least 25 s) [guess];
   - then a wave every `gap` = 40 s while heat ≥ 30, with at most `waves` = 1 + fort level (Stronghold: 4).
   - **Swift** is earned when the garrison falls before the first relief arrives.
3. **Wave size** = 2 + fort level + ⌈party weight / 2⌉ + ⌊heat / 25⌋, where party weight is
   straw-men x1 and Legends x2. Limits:
   - at most `per_wave` 8 per wave and `most` 20 per attempt;
   - always within `more_enemies` `cap`.
4. **Where relief comes from**, in order:
   - **a)** the nearest **held** places within 300 m: their rosters' encounters are alarmed with
     `fortress::RaiseAlarmNear`, which pulls them to you (the game's own AI walks them);
   - **b)** more members added to the place's own garrison rosters with `enemies::ReinforceRoster`,
     out of view (`SpawnView.h`);
   - **c)** a `zones.txt`-style systemic spawn 60-150 m out, on the side away from the player's
     approach (`SpawnZones` state-6 spot redirect `+0x9FD649`), then alarmed.

   Kinds are only those the donor roster already has (`PersonAllowed`, because an Oni in a Mongol roster
   crashed 7 times). Oni relief therefore comes only from places at fort 2 or more that already carry Oni.
5. **The end:** the place falls (Freed) when the garrison and every relief member that arrived within
   80 m are down for 3 s (`Liberation.h` with the mod's members counted, `spawnsys::HostileAliveNear`).
   Relief still on the road when the place falls turns back: it is released (`spawnsys::Release`)
   out of view.
6. It **supersedes** `Fortress.h` `Counter`'s fixed timer for raids and the level-3 `WaveDue` in
   `FortressReact`. Raids become "a contested place you defend": the director runs in reverse, with
   the attackers' heat starting at 60.

**The gate:** b) and c) need mod-made members to get a body. Shipped `person 0` means **players get
no bodies**, while the owner's own file has bodies (bouts 369-379 placed fortress-wave persons). WP0
decides whether to ship `person` on. Until it does, relief uses a) only. That works for players too,
because it moves the game's own loaded people.

**Frame rate:** the director never touches the frame cap. It uses the spawn system's token bucket
(6 burst, 4/s) and its existing fps guard on spawning. The Fortress caller is not refused by the
guard today, so the director's own callers must pass through the guarded policy (a new
`Caller::Relief`, not `Fortress`).

---

## 4. Equipment v2: stats, perks, reroll, upgrade

### 4.1 What stays

One item model (`gear::Item`) and one inventory. Rarity sets the **perk count and ranges**. Ki is the
**power axis**: it feeds the onryō's Ki level and the Ki delta of every fight (KiLevel.h). Perk
values do not scale with Ki, which keeps `ClampPerk` and old saves valid.

### 4.2 Perk count by rarity (Legends: a legendary has one major and two minor perks)

| Rarity | Perks | Notes |
|---|---|---|
| Common | 1 | the kind's primary perk |
| Uncommon | 1 | |
| Rare | 2 | primary + 1 secondary |
| Epic | 2 | + the Ki-slot chance (existing, charm or chest only) |
| Legendary | 3 | named; a fixed major perk (Masamune's Edge: DoubleDamageChance) + 2 rolled |

**Primary perk:** `perks[0]` is always a v1 stat (the current `PerksOf(kind)` list), so an older
build reads it. New stats appear only as `perks[1..]` (see 4.5).

### 4.3 The perk table (ranges Common → Legendary; [guess], tuned in the headset)

| Perk | Kinds | Common | Uncommon | Rare | Epic | Legendary | Lever (exists) | Style |
|---|---|---|---|---|---|---|---|---|
| MeleeDamageScale | katana, charm | 3-5% | 5-8% | 8-11% | 11-13% | 13-15% | hits-to-kill floor (`FloorScale`) | blade |
| DamageVsOniScale | katana, charm | 5-10% | 10-14% | 14-18% | 18-22% | 22-25% | same | blade |
| DoubleDamageChance | katana | 2-5% | 5-8% | 8-12% | 12-16% | 20% | same | blade |
| Kunai/SmokeBombClipSize | pouches | +0-1 | +1 | +1-2 | +2 | +3 | `ClampCount` | all |
| Defence | armour, charm | 2-4% | 4-7% | 7-11% | 11-15% | 15-20% | `jinbuffs::SetExtra` | blade |
| ResolveGain | charm | 5-8% | 8-12% | 12-18% | 18-24% | 24-30% | `jinbuffs::SetExtra` | blade |
| TakenHit / TakenLight | taken weapon, charm | (as today) | | | | | `ForeignWeapon` | blade |
| **Quiet** (new) | armour, mask, charm | 4-6% | 6-9% | 9-12% | 12-16% | 16-20% | notice fill x(1−v): `Sneak.h` `NoticeScaleFor` (floor 0.05) | shadow |
| **Muffled** (new) | charm, pouch | 5-10% | 10-15% | 15-20% | 20-25% | 25-30% | heat inputs x(1−v): `Heat.h` | shadow |
| **Opening** (new) | katana, charm | +0.2 s | +0.4 s | +0.6 s | +0.8 s | +1.0 s | KiLevel `opening` (2.5 s after a perfect parry or dodge) | blade |
| **Healing** (new) | charm, chest | +5% | +8% | +12% | +16% | +20% | stat HealingBonusScale (stat getter `+0x8EB23E`, war table already uses `0x55`) | all |
| **ParryWindow / DodgeWindow** (new) | katana / armour | +3% | +5% | +8% | +11% | +15% | stats PerfectParryWindowMod `0x87` / PerfectDodgeWindowMod (war table's) | blade |
| **Swift** (new) | charm | +3 s | +5 s | +8 s | +11 s | +15 s | relief `delay` + v (`Reinforce.h`) | blade |
| **Command** (new, slot perk like Ki slot) | chest, charm, Epic+ only | n/a | n/a | n/a | +1 | +1 | follower cap +1, at most +2 from gear | warlord |
| **Rally** (new) | charm, helmet | 10% | 15% | 20% | 25% | 30% | party heat x(1−v) | warlord |
| **Plunder** (new) | charm | 5% | 10% | 15% | 20% | 25% | village production and caches x(1+v) (`Economy.h`) | all |

The stats are summed the way they are today (`gear::TotalsOf` gains fields), and their
consumers read the totals. No new hook is needed except the stat getter's two extra stats, which
already pass through `JinBuffs` `Combine`.

### 4.4 Drops in the world

Drops stay as they are (`Loot.h` `RollLoot`; KiLevel `DropLevel` at the enemy's Ki), plus:
- **Place caches:** a freed place leaves a cache at its centre, picked up with the force pull and
  the weapon finder:
  - one item at the place's Ki;
  - **Unseen** makes it one tier better;
  - **Swift** adds one extra item;
  - a Stronghold adds one more tier.
- **Fort level wired into loot:** `RollLoot` already takes a fortress level and the game side passes 0.
  Pass the book's `fort` instead (EQUIPMENT-LOOT.md section 5.1 "until the territory book's level is wired in").
- **Salvage (new):** at the smith, an item breaks down into resources (4.6). This is how a full
  24-slot satchel turns into progress.

### 4.5 The save: still `"version": 1`, new optional keys only

`gear::FromJson` refuses any version other than 1, so a version bump would make every older build
throw the gear away. The plan therefore keeps version 1 and adds only optional keys:

```json
{ "id": 7, "kind": "katana", "augment": "MeleeStone", "rarity": "Rare", "level": 52,
  "source": "dropped", "new": false,
  "perks": [ { "stat": "MeleeDamageScale", "value": 0.094 },
             { "stat": "Opening", "value": 0.6 } ],
  "base_level": 47, "upgrades": 1, "rerolls": 2 }
```

- An older build reads `perks[0]` (a v1 stat by rule 4.2) and ignores the rest. When that build
  writes the file again, the extra perks are lost. This is acceptable, and the release notes should say so.
- A newer build reads every `perks[i]`. A stat its kind cannot have is dropped, not the whole item
  (today one bad perk refuses the item).
- `gear_selftest` must include a v1-era file and a file with three perks, plus an old-reader
  simulation (the parse of `perks[0]` only).

### 4.6 Upgrade, reroll and salvage (the smith)

| Action | Effect | Cost (resources, section 5) | Limits |
|---|---|---|---|
| **Upgrade** | Ki +5 | Supplies 10 x (1 + Ki/20), plus the kind's material x (1 + Ki/30): katana Steel; armour Leather (Common-Rare) / Silk (Epic+); charm Silver (Gold at Legendary); pouch Cloth; taken weapon Ore | Up to the chapter's gear cap (1.1); at most +30 over `base_level` (an item cannot go beyond its drop Ki by more than six steps) |
| **Reroll** | One chosen perk: a new stat from its kind's list (never a duplicate) and a new value in its rarity's range. The others are locked | Supplies 40 x (rarity + 1) x 2^rerolls (doubling); Epic and Legendary also 1 Gold | The primary perk rerolls only among v1 stats. A Legendary's major perk cannot be rerolled |
| **Reroll value** | One perk's value re-rolled, same stat | half the reroll cost, also doubling | |
| **Salvage** | The item is removed | Gives Supplies 5 x (rarity + 1) and 1-3 of its material | Never a worn item. It asks twice |

These are pure functions in a new `GearForge.h` (deterministic `gear::Rng`, selftested). The game
side spends through the craft bank (section 5.3) or, if the probe fails, through the mod's own
ledger.

---

## 5. Resources and villages

### 5.1 Use the game's own craft items

The 48 craft kinds are read live already (`GameInventory.h` `CraftName`, getter `+0x8E3B80`). The
economy uses the game's names, so the HUD and the Materials page show them with no new UI:

| Resource | Kind | Used for |
|---|---|---|
| **Supplies** | 42 | Every cost at the smith and the trader: upgrades, rerolls, materials |
| **Food** | none: the mod's own | hiring straw-men, feeding villages (the owner, 2026-12-22; [MORALE.md](MORALE.md)) |
| Bamboo | 19 | pouches |
| Ore / Steel | 22 / 31 | katana and taken-weapon upgrades |
| Cloth / Linen / Leather / Silk | 27 / 37 / 38 / 39 | armour upgrades (Silk at Epic+) |
| Yew / Wax tree wood | 40 / 41 | (bow later) |
| Silver / Gold | 34 / 30 | charms, Epic+ rerolls, Legends trials |
| Flowers | 44 | left to the game (dyes) |

The owner's "wood" and "iron" are Yew, Wax tree wood and Bamboo, and Ore and Steel. The game has no
separate kinds for them.

### 5.2 Villages produce: one trade per village, by region

A pure `Economy.h`. Each freed village (the book's Town and MajorHub kinds, 14 of them) gets a
**trade**, picked deterministically from its id within its region's table:

| Region | Trades (one per village) |
|---|---|
| Izuhara | rice (Food + Supplies), bamboo (Bamboo + Supplies), weavers (Cloth + Linen) |
| Toyotama | mine (Ore), forge (Steel + Ore), tannery (Leather) |
| Kamiagata | silk (Silk), mint (Silver + Gold), timber (Yew + Wax tree) |

- **Rate per hour of play** [guess]: Supplies 30 + the trade's material x 6, scaled by:
  - the phase (Freed x0.5, Restored x1.0, Thriving x1.5, Under threat x0, Retaken: none);
  - Plunder;
  - +25% per freed fortress in its region;
  - how its people are: +5% Steady, +15% Loyal ([MORALE.md](MORALE.md)).
- **Food** [guess]: 12 an hour from rice, 2 from every other trade, scaled the same.
- **Stock:** it accrues in the book (`stockMs`, 2.4) up to **3 hours' worth**, so idle farming has
  a ceiling. A Retaken village **loses its stock**: that is the enemy's control phase made real.
- **Collect it** at the village from the headman (section 6), or from the War page while within
  150 m of the village. Being at the village is the point: you ride a circuit of your villages,
  and that ride is where the world's events meet you.
- **Camp caches:** each freed camp also pays a one-off cache, Supplies 20 x (fort + 1) and Food 6 x (fort + 1), x2 when Unseen.

**Farming loops:**
1. The **village circuit**: collect, then hit the smith.
2. **Camp clearing**: caches plus loot.
3. **Salvage**: surplus gear becomes materials.
4. **Defended raids**: a held raid pays its village's stock x1.5 at once.

### 5.3 Paying and receiving: the craft bank

- **Wanted:** call the game's own `CraftAdjust +0x8E26C0(hero, kind, delta, 0, false, false)` for
  kinds 19-47. It ends in the setter `+0x52C970`, marks the save changed and posts event 0x7B (the
  HUD counter). A new wrapper `craftbank::Adjust` lifts `smokeatpoint::Adjust`'s `kind < 0x13` limit,
  for these kinds only and never with spill.
- **It needs a probe first** (WP0). Run +10 / -10 Supplies and Steel, then check the getter, the
  HUD and a save/load round trip. Until that passes the call is not trusted.
- **Fallback:** a mod-owned ledger (`tsushimavr_economy.ini` per game slot, `economy 1`, unknown
  lines kept, like the equipment records). It is shown on the Materials page beside the game's counts.

### 5.4 As built (2026-12-22, untested in the headset)

`src/game/Economy.h` (the rules), `EconomyPlay.h` (how the game runs them, pure), `EconomyGame.cpp` (the wiring,
`economy.txt`, shipped on), `CampaignGame.cpp` (the chapter of section 1.1; no switch of its own).

- **Production** runs on time played only (no pause, menu, cutscene or load), one step a second, for each
  freed village of the book, by `villages.txt`'s plan.
- **Collect** is a row on the War page's map view, with a line above it: "Azamo: 34 Supplies waiting", "Ride
  to Azamo, 1.2 km north: 34 Supplies" or "Defend Azamo first: 34 Supplies". The menu stops the game, so the
  payment is made as the menu closes, when everything is checked again.
- **At once:** a raid beaten pays its village's stock x1.5; a camp or fortress that falls pays its cache by its
  verdicts. A raid that fizzled or that a load cut short pays nothing. A retaken village loses its stock.
- **Where it goes:** `gear::GiveMaterials`, the smith's purse. That is the mod's ledger (the gear save) until a
  craft bank is set with `gear::SetForgeBank`; then both the smith and the villages use it, with no other change.
- **Reloads:** the book goes back with the save, the ledger does not when the save has no gear file. A
  payment made after the save that is read is remembered for the session (`PaidMemory`), and that village
  starts empty instead of paying the same stock again.
- **Food and the people** (`Morale.h`, [MORALE.md](MORALE.md)): each village has one morale, from food, water, shelter
  and supplies. A line on the War page says how they are, and **Feed** gives them Food while you are there. Both are
  kept beside the book (`<slot>.folk`), so a load takes them back together.
- **The chapter** is kept beside each of the book's files (`<slot>.campaign`) and only moves forward. The caps
  are not approved: the smith's cap stays 120.

---

## 6. Dialogue: the people of a freed village

### 6.1 Who you talk to, and where they stand

No NPCs are spawned for this. The roles ride the **game's own places and people**:

| Role | Where | Opens when | Offers |
|---|---|---|---|
| **Headman** | the village's centre (the Town or MajorHub location point) | Freed | Collect the stock; **Feed** the village; how its people are; the village's phase and production; **news**: which held places nearby feed raids here (the threat, 2.2); "orders": mark a nearby camp on the War page |
| **Recruiter** | the same centre, Restored or better | Restored | Hire straw-men for Food (section 7); after a region's fortress falls, the **Legends trial** |
| **Smith** | the game's Swordsmith location (HERODESTK 15) and Tailor (16) | Thriving (`m_am_<town>_shops` Available, which brings the game's own merchant back) | Upgrade, Reroll, Salvage (4.6) |
| **Trader** | the GeneralStore location (18) | Thriving | Buy materials with Supplies; swap materials 3:1 within a tier |

### 6.2 How a conversation works in VR

- **Starting it:** walk up and press the walk-up gesture you already use for prompts. The talk and
  vendor rows of `Walkup.h` get their prompt text ids (`+0x2E8`) from a walk-past probe. Until those
  ids are known, being within 3 m of the role's location point while facing it shows the panel's
  prompt. The game's own talk (`kAutoTalk=false`) never starts by itself.
- **The panel:** a new `InGameMenu` page, **Talk**, with the speaker's name and role over 3-6 lines
  of text (our words, which act as the subtitles) and up to 4 one-word answer rows ("Collect",
  "Upgrade", "Reroll", "Hire", "Leave"), chosen with the laser and trigger as the rest of the menu.
- **Content:** a pure `Dialogue.h` graph, data in one table (node: speaker role, text, voice key,
  answers → action or next node). Actions call the economy, the forge and the followers by id. The
  menu selftest's one-word rule applies to the answers.
- **Voices: the game's own lines, no recorded audio.**
  - **v1 is silent text** plus the panel's sound.
  - **v2 plays a greeting and a farewell** from the speaker's own systemic lines (`gv_male*`,
    `gv_female*`, `ped_*` barks). This needs the line player researched first (`+0xB63450`,
    `REQUEST_WARNING_BARK`, `PLAY_CONVERSATION`). The resolver re-speak (`HeroVoice.h`, `+0xAC8290`,
    built and untested) is the fallback: it can only change who says a line the game already asked for.
  - The game's merchant and smith lines are not catalogued yet. WP0 lists them by speaker from the
    audio file list (manifest only, never the audio).
- **The game's own shop screens** (screen 33 GearUpgrades, 59-62) stay the game's, for the
  game's own gear. The Smith page is ours, for the mod's items.

---

## 7. Followers

### 7.1 Two kinds

| | Straw-men | Legends |
|---|---|---|
| Who | ronin and peasant fighters, from the region's friendly rosters | named champions (the owner's "strong ninjas") |
| How | hired at the recruiter for **Food**, 12 to 6 each by the village's morale, which also sets how many will come (1 to 4) and how well they hold [guess] ([MORALE.md](MORALE.md)) | won by a **trial** at a liberated region's fortress: a duel with a champion at the region's top Ki band, or a stronghold cleared Unseen. Then recruited for Silver |
| Strength | the donor's own archetype (normal/brute) | an elite archetype (`EliteBoss.h` ranks) with elite health (`HitsToKill.h` Elite) |
| Death | lost | wounded: back at the home village after 10 min of play |
| Most in the party | 4 | 2 (+1 per Command perk, at most +2) |
| Look | the prefab's own flavors (`ApplyFlavors +0x590A40`, `EnemyCostumes.h`) | **v1:** a samurai or ronin prefab's best flavor plus a Legends-class name and colour mark. **Later:** a real Legends class look, which needs a hero-model NPC spawn that is not known today (SAMURAI-CREATOR-RESEARCH.md:627) |
| Voice | the prefab's own barks | the `b_buddy_*` / `b_buddy_legends_*` sets (yuna, ishikawa, masako...) through the voice path of 6.2 |

The party size is never more than `roommove::kMostLed` = 8 (one Lead slot each).

### 7.2 Spawning them: the blocker and the way round it

- **Today's failure:** the Ghost Host clones were copied from *Mongol* donors. The faction write and
  the Buddy setter (`+0x69F4B0`) took, but the **team id** `[[+0x3E90]+0x28]+0x24C` is roster data, so
  the clone stayed on the enemies' team (bout384 08:56:25, quoted in section 0).
- **The fix: copy from a friendly donor.** Japanese and Ronin systemic rosters (encounter kinds 0 and
  11) are native allies with the right team. Overrun removes them (`overrun.txt no_friendlies` →
  `Overrun.h FriendlyMask`). So:
  - **allow the friendly pools inside a freed region** (a region the onryō has freed has friendly
    ronin about: it fits the story). *Built 2026-12-28, untested: within 400 m of a freed place with no
    enemy place within 300 m, and anywhere in a region all taken back, one group for each of the
    Japanese, JapaneseTertiary and HutBuilder pools ([LIBERATION.md](LIBERATION.md) "Its people"). No
    pool of the game's is Ronin alone: RoninOnly comes from the mixed pools 1 and 2, never capped*;
  - **or** place a `zones.txt` zone of kind 0 or 11 at the recruiter, which seeds the donor.
  - Then `spawnsys::Spawn` with a new `Caller::Followers`, `Faction::Ally`, and `ghostclones::TurnToJin`.
    The existing `RELATIONSHIP_TOWARDS` check (`+0x69CBD0`) one second later decides.
- **Fallback** (only if a friendly donor is not enough): copy the member-data block's team id
  (JUTSU.md 3.2(b)). It is not built, so it is research first.
- **Persistence:** none in the game save. The party is kept in the mod's own per-slot file
  (`TsushimaVR Followers\<slot>.txt`, like the territory book) and re-spawned near the onryō 5 s
  after each load or fast travel. `PlaceJinGame.h` `PlaceNow` moves them to catch up.
- **Removal:** `spawnsys::Release` (it defeats the member through the game). A member is never
  freed directly, because that crashed in bout 241.

### 7.3 Commands (physical first)

| Gesture (either hand, the grip held 0.3 s) | Command | How it is driven |
|---|---|---|
| Beckon toward your chest | **Follow** | `roommove::Lead` to a point 2-4 m behind and beside you, renewed every 0.5 s |
| Open palm held up, facing out | **Hold** | Lead to where they stand |
| Point at a place or an enemy (laser shown) and close the grip | **Attack / Go** | Lead toward it; at an enemy, the ability ask `+0x873320` (reason 123) at the target, as the clones did on each swing |
| Palm down, pressed toward the ground | **Hide** | Lead to the nearest cover within 10 m and crouch (the crouch is not known for NPCs: v1 just holds them out of sight lines) |

The gestures live in the existing gesture recogniser (`GESTURES.md`). Each command is logged and
shown with a small banner ("Follow", "Hold", "Attack", "Hide").

### 7.4 The enemy answers the party

Each follower adds heat (3.1) and wave size (3.2). That is the owner's rule: "if we bring followers
so does the enemy". A Legend counts twice. Followers on **Hide** add nothing until they fight.

---

## 8. Stealth: a solo clear that is hard but doable

| Need | Today | Change |
|---|---|---|
| No waves while unseen | waves are timers (`Counter`, `WaveDue`) | Relief only after Alarmed (3.2.1) |
| Assassinations always work | `ki_levels`: "a stealth kill always kills" (finishers and assassinations are never scaled) | Keep. It is what makes a Kamiagata camp sneakable at low Ki |
| A quiet kill does not raise them | `Rescue.h` `SendsRescuers`: a quiet kill nobody is aware of sends nobody | Heat uses the same rule (an open kill only) |
| Dug-in places should not ruin stealth | `fortress_react` raises a level-2 place's alarm at once within 60 m | Level 2 raises it to **Normal (1)** with doubled patrols. Only level 3 is Alarmed on sight (since 2026-12-22 really on sight: one of its fighters knows of you for a second). A Stronghold is meant to be stormed or out-thought, not slipped through freely |
| Tools | notice scale by posture and gait, cover x0.5, Sumigakure ink (`SuppressNoticeUntil`), smoke bombs | Quiet and Muffled perks (4.3); the Ki-sense marks show who to avoid (focus grip) |
| Read the room | the haptic tell at meter 0.25 | A heat line on the War page's place view after the fight; the **Unseen** banner at the fall |

**Not possible today (said plainly):**
- the mod cannot see a body being discovered;
- it cannot tell which enemy blew the horn.

So "silence the signaller" is not a v1 objective, and Critical simply starts the clock.

---

## 9. The staged build plan

**Rules for every package:**
- AGENT-RULES-BETA.md applies: its own worktree, the DLL plus 1-2 touched selftests at the lowest
  priority, a switch file per feature (in `ShippedDefaults.h`, the launcher's developer list and the
  uninstaller), one log line per decision, and player text that says "you" or "the onryō".
- **The pure logic goes in headers with selftests**, and the game side stays thin.
- **Files are owned:** only the package listed may edit a file. Another package needing a change
  there asks through the coordinator.

### Stage 0: probes and gates (start now)

**WP0-A: craft bank and friendly donor probes** (one agent, small, read and write behind `dev` words)
- **Goal:** settle the two biggest unknowns in one headset session:
  - **1.** `craftbank::Adjust` +10 / -10 on Supplies (42) and Steel (31): the getter before and after,
    the HUD counter (event 0x7B), and a save/load round trip;
  - **2.** a follower copied from a friendly donor (a `zones.txt` kind 11 zone, overrun's pools
    let through only under the dev word), turned with `TurnToJin`: `RELATIONSHIP_TOWARDS` allied,
    and hits landing both ways.
- **Owns:** new `src/game/CraftBank.h`, `CraftBank.cpp`, new `src/game/FollowerProbe.cpp`,
  `tests/craft_bank_selftest.cpp`; the switch file `economy.txt` (word `probe`).
- **Depends on:** nothing.
- **Risks:**
  - the adjust may refuse kinds ≥ 0x13 internally (then the ledger fallback);
  - the friendly roster may not stream near the onryō.
- **Headset:**
  - `craftbank: Supplies 120 -> 130 (the game's adjust), the HUD's counter followed`, and after a
    reload, `... read 130`;
  - `followers probe: <id> from a Ronin roster: team 1 (yours), the game says ALLIED to you`.

**WP0-B: voice and prompt research** (static only, no game code)
- **Goal:**
  - the line player `+0xB63450` and its arguments;
  - `REQUEST_WARNING_BARK` / `PLAY_CONVERSATION`;
  - a catalogue by speaker of greeting, farewell and merchant lines from the audio **file list**;
  - the HERODESTK 15/16/18 locations in the 14 villages (from `occupation_dump`).
- **Owns:** `docs/DIALOGUE-VOICE-RESEARCH.md`.
- **Depends on:** nothing.
- **Risk:** the line player may need a live speaker object (then v2 voices wait).
- **Selftest:** none (a document).
- **Headset:** none.

**Gate G0 (the coordinator and the owner):**
- ship `more_enemies.txt` with `person` on, or keep relief to the alarm pull;
- set `raids.txt` warnings to the ink banner (WP1).

### Stage 1: three packages in parallel (start now, with stage 0)

**WP1: territory phases and a reliable clear** (high effort)
- **Goal:**
  - garrison by mission and a fixed place (CAMPS-AND-FORTRESSES.md minimal change 1-2);
  - `PhaseOf`;
  - book v3 (`stockMs heatMilli lastVisitMs`);
  - pressure relief and the death-fortify ceiling (2.2);
  - the level-2 alarm softening (8);
  - raids picked by threat, with ink-banner warnings;
  - a hand-off flag so `FortressReact`'s level-3 `WaveDue` and `Fortress` `Counter` step aside when
    `reinforce.txt` is on;
  - the War page shows phases.
- **Owns:** `Territory.h`, `Liberation.h`, `TerritoryGame.cpp/.h`, `Camps.h`, `Fortress.h`,
  `FortressGame.cpp/.h`, `FortressReact.h`, `FortressReactGame.cpp/.h`, `Raids.h`, `RaidsGame.cpp/.h`,
  `WarTable.h`, `WarUpgrades.h`, `WarTableGame.cpp`; tests `territory_`, `liberation_`,
  `fortress_react_`, `raids_`, `war_table_selftest`.
- **Depends on:** nothing.
- **Risks:**
  - the task-word walk on the game's thread must stay cheap (once a second, streamed rosters only);
  - the place following the onryō after a reload has an unknown cause (keep the first read).
- **Selftests:**
  - `PhaseOf` for every state/fort/restore combination;
  - v2↔v3 book round trips;
  - pressure relief;
  - the threat pick;
  - the ceiling.
- **Headset:** clear one camp. Expect `territory: camp ... freed (its garrison is dead)` with the
  garrison counted `by mission: N rosters`, and the neighbours `fort 2 -> 1 (pressure relief)`.

**WP2: equipment v2, the perks** (medium)
- **Goal:**
  - perk count by rarity;
  - the perk table (4.3) with the new stats in `Stat`;
  - `Totals` with the new fields;
  - rolls of 1-3 perks with the primary rule;
  - save keys `perks[1..]`, `base_level`, `upgrades`, `rerolls` (still version 1);
  - one bad perk drops that perk, not the item;
  - the Inventory and Equipment pages list every perk;
  - fort level wired into `RollLoot`;
  - the consumers that already exist are wired: Healing / Parry / Dodge → `jinbuffs::SetExtra`,
    Quiet → `Sneak.h` `NoticeScaleFor` (one multiplier read from the gear totals). Opening is read
    by `KiLevelGame.cpp`, which WP7 owns: until WP7 wires it, the perk is rolled and shown only.
- **Owns:** `Gear.h`, `Loot.h`, `GearGame.cpp/.h`, `InGameMenuEquipment.h`, `InGameMenuInventory.h`,
  `GameInventoryGame.cpp`, `Sneak.h` (one multiplier only); tests `gear_`, `loot_`,
  `in_game_menu_selftest`; switch: `perks.txt` (shipped on).
- **Depends on:** nothing. (Muffled, Swift, Rally, Command and Plunder are rolled and saved here and
  read by WP3, WP4 and WP6 later.)
- **Risk:** the stat getter's PerfectParry and Dodge window names are from the exe and unproven in play.
- **Selftests:**
  - perk counts and ranges per rarity;
  - the primary is a v1 stat;
  - old-reader simulation;
  - a three-perk round trip;
  - a bad secondary dropped alone.
- **Headset:** a Rare drop shows two perks on its page. Expect
  `gear: ... dropped by ...: MeleeDamageScale +9.4%, Opening +0.6 s` and
  `gear: your gear's stats: ..., quiet 12%`.

**WP3: heat and the relief director** (high effort)
- **Goal:**
  - `Heat.h` (3.1) and `Reinforce.h` (3.2), both pure;
  - `ReinforceGame.cpp` reads the alarm poll, SPOTTED (a callback added in `SneakNotice.cpp`), open
    kills (`Rescue.h`), the horn and the party size (0 until WP6);
  - relief sources a) then b) then c);
  - `Caller::Relief` in the spawn system's guarded policy;
  - the Unseen, Swift and Unbroken verdicts are posted to the book's listener and to the banner.
- **Owns:** new `Heat.h`, `Reinforce.h`, `ReinforceGame.cpp/.h`, `SneakNotice.cpp/.h` (the callback),
  `SpawnSystem.h` (the new caller only); tests `heat_selftest`, `reinforce_selftest`;
  switch `reinforce.txt` (shipped on after the headset pass).
- **Depends on:**
  - WP1's hand-off flag (stub it until then);
  - G0 for sources b) and c).
- **Risks:**
  - relief pulled by the alarm may wander;
  - sources b) and c) are bodiless for players while `person 0`.
- **Selftests:**
  - no alarm means no relief;
  - the clock and the wave sizes by fort, party and heat;
  - the most per attempt;
  - Swift and Unseen.
- **Headset:**
  - creep in unseen and assassinate two: no `relief:` lines;
  - get spotted: `heat: ... 12 -> 42 (SPOTTED)`, `relief: <place> alarmed: first relief in 39 s`,
    `relief: wave 1: 5 from Roadblock 0x... (alarm pull) + 2 added out of view`, then
    `territory: ... freed ... (Swift)` when it falls first.

### Stage 2: the economy and the smith (after WP0-A and WP2)

**WP4: production, costs and the Smith page** (medium)
- **Goal:**
  - `Economy.h`: trades, rates, stock in the book's `stockMs` through WP1's accessor, caches, and
    the cost tables;
  - `GearForge.h`: upgrade, reroll, reroll value and salvage (4.6), all pure;
  - `EconomyGame.cpp`: accrue, collect and pay through the craft bank or the ledger;
  - `InGameMenuSmith.h` (Upgrade, Reroll, Salvage, Back) and a Collect row on the War page
    (WP1 adds the row hook);
  - Plunder read.
- **Owns:** new `Economy.h`, `GearForge.h`, `EconomyGame.cpp/.h`, `InGameMenuSmith.h`, `CraftBank*`
  (taken over from WP0-A); tests `economy_selftest`, `gear_forge_selftest`; switches `economy.txt`, `forge.txt`.
- **Depends on:** WP0-A (bank or ledger), WP2 (the multi-perk item), WP1 (v3 book, phases).
- **Risks:**
  - balance (all numbers are guesses: the live-tuning session);
  - writing the game's materials changes the game's save (back it up before the first write, as
    fortress.txt does).
- **Selftests:**
  - production by phase and its cap;
  - Retaken loses stock;
  - each cost formula;
  - the cap and the +30 limit;
  - the doubling of rerolls;
  - the deterministic rolls;
  - salvage yields.
- **Headset:**
  - free a village, wait, then open War. Expect `economy: Azamo (rice): 34 Supplies waiting (Freed x0.5)`;
  - collect it: `craftbank: Supplies 120 -> 154`;
  - upgrade a katana: `forge: katana #7 Ki 52 -> 57 for 36 Supplies, 2 Steel`.

### Stage 3: two packages in parallel (after stage 1)

**WP5: dialogue** (medium)
- **Goal:**
  - `Dialogue.h` (graph, table, actions by id) and the **Talk** page;
  - the four roles at their locations (6.1);
  - the walk-up start (6.2), with the talk and vendor prompt ids filled from a walk-past probe;
  - silent text v1;
  - greetings v2 if WP0-B found the line player.
- **Owns:** new `Dialogue.h`, `DialogueGame.cpp/.h`, `InGameMenuTalk.h`, the `talk` and `vendor` rows
  of `Walkup.h`; test `dialogue_selftest`; switch `dialogue.txt`.
- **Depends on:** WP4 (the actions), WP1 (phases), WP0-B.
- **Risk:** the game's merchant may stand away from the location point (find the nearest ped
  within 6 m of it).
- **Selftests:**
  - every node reachable;
  - one-word answers;
  - actions gated by phase.
- **Headset:** at Azamo's centre, the prompt, then the Talk page. Expect
  `dialogue: headman of Azamo: "Collect" -> 34 Supplies`.

**WP6: followers** (high effort)
- **Goal:**
  - `Followers.h` (the party, kinds, costs, death rules, per-slot save);
  - `FollowersGame.cpp`: spawn from a friendly donor, turn, Lead, re-spawn after a load;
  - the four command gestures;
  - hire and trial actions for WP5's recruiter;
  - the party size fed to WP3's heat;
  - Command and Rally read;
  - overrun's friendly pools let through in freed regions.
- **Owns:** new `Followers.h`, `FollowersGame.cpp/.h`, `FollowerCommands.h`, `FollowerProbe.cpp`
  (taken over), `Overrun.h` / `OverrunGame.cpp` (the freed-region exception only); test
  `followers_selftest`; switch `followers.txt`.
- **Depends on:** WP0-A part 2 passing, WP3 (heat input), WP5 (the recruiter, which can stub to a
  War-page row first).
- **Risks:**
  - the team id (if the friendly donor fails: research the member-data copy before building);
  - Lead's 8-person limit is shared with other users of `RoomMove`;
  - an NPC crouch for Hide is not known.
- **Selftests:**
  - party limits and Command;
  - follow-point geometry;
  - command parsing from gesture events;
  - save round trip;
  - the death rules.
- **Headset:** hire two at Azamo, ride to a camp, beckon, then point at an enemy. Expect
  `followers: 2 in the party`, `followers: ATTACK <id> -> <enemy>`, and
  `heat: ... party 2 (+10 at the alarm)`.

### Stage 4: the campaign gates and the tuning pass

**WP7: chapters, caps and the Khan** (small, after WP1, WP2 and WP4)
- **Goal:**
  - the region-liberated rule;
  - the chapter gear cap from regions liberated (1.1), read by `KiLevel.h` `cap` and `GearForge.h`;
  - the Legends trial's place at each region's fortress;
  - the War page's chapter line ("Izuhara: 3 of 5 villages held; your gear cap 50").
- **Owns:** `KiLevel.h`, `KiLevelGame.cpp`, new `Campaign.h`; test `ki_level_selftest`, `campaign_selftest`.
- **Turns on:** `ki_levels.txt` (it ships off today), after the owner tunes it.

**Live tuning** (the coordinator with the owner in the headset; DYNAMIC-FEATURES rule): heat inputs,
relief delay and sizes, production rates, costs, perk ranges. Every number marked [guess] above.

### What can start now

| Now | After |
|---|---|
| **WP0-A, WP0-B, WP1, WP2, WP3** (five agents: the cap) | WP4 when WP0-A + WP2 are in; WP5 + WP6 when WP1 + WP4 (WP5) and WP0-A part 2 + WP3 (WP6) are in; WP7 last |

### File ownership at a glance (collisions to avoid)

| File | Owner |
|---|---|
| `Territory.h`, `Liberation.h`, `Camps.h`, `Fortress*`, `FortressReact*`, `Raids*`, `WarTable*`, `WarUpgrades.h` | WP1 |
| `Gear.h`, `Loot.h`, `GearGame.*`, `InGameMenuEquipment.h`, `InGameMenuInventory.h`, `GameInventoryGame.cpp`, `Sneak.h` | WP2 |
| `Heat.h`, `Reinforce*`, `SneakNotice.*`, `SpawnSystem.h` (the caller) | WP3 |
| `CraftBank*` | WP0-A → WP4 |
| `Economy*`, `GearForge.h`, `InGameMenuSmith.h` | WP4 |
| `Dialogue*`, `InGameMenuTalk.h`, `Walkup.h` (talk/vendor rows) | WP5 |
| `Followers*`, `FollowerCommands.h`, `FollowerProbe.cpp`, `Overrun*` | WP0-A → WP6 |
| `KiLevel*`, `Campaign.h` | WP7 |
| `ShippedDefaults.h`, `LauncherCore.h`, `tools/uninstall.ps1`, `docs/MOD-SETTINGS.md` | each package adds its own switch line; the coordinator merges them |

## 10. Risks across the plan

1. **The clear must work first.** Every reward hangs on "freed". WP1's garrison-by-mission fix is the
   keystone: with today's 1 freed in 29 bouts, nothing downstream can be felt.
2. **Bodiless spawns for players** (`person 0`). Relief by alarm pull works without bodies; added
   relief does not. Decide G0 before the beta-plus release.
3. **Followers may not be possible with today's tools** if a friendly donor does not stream in
   overrun's world. WP0-A part 2 answers that in one session, before WP6 starts.
4. **Balance.** Every number is a guess, so one live tuning pass is planned.
5. **Saves.**
   - Gear stays version 1, with optional keys only.
   - The book goes to v3 with appended fields.
   - The followers and the ledger get new per-slot files.
   - Only the craft bank writes the game's save (behind its probe, with a backup).

## Sources

- Repo docs: BIG-CRUNCH-0.2.md, LIBERATION.md, RAIDS.md, WAR-TABLE.md, FORTRESS-REACT-RESEARCH.md,
  CAMPS-AND-FORTRESSES.md, OVERRUN-MAP.md, KI-LEVELS.md, EQUIPMENT-LOOT.md, LEGENDS-GEAR.md, SNEAK.md,
  ENEMY-AI.md, OWN-STORY.md, SAMURAI-CREATOR-RESEARCH.md, JUTSU.md, VR-INVENTORY-RESEARCH.md,
  ITEMS-AND-INVENTORY.md, WALKUP-INTERACTIONS.md.
- Logs:
  - live `tsushimavr.log` 2026-12-18 14:57-15:14 (territory, raids, fortress_react, more_enemies);
  - `captures/bout368..397` (territory verdicts, raid lost 07:43-07:50, sneak SPOTTED, fortress_react levels);
  - `captures/bout384` 08:56:25 (the clone's team).
- Legends gear (perk counts, reroll, reforge): public sources cited in LEGENDS-GEAR.md section 1
  (thesixthaxis.com 2020-10-23/24, kotaku.com, twinfinite.net, laggygaming.com). Ideas only.
- Destiny 2 power caps: public sources cited in KI-LEVELS.md section 1. Ideas only.
