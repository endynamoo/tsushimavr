# Ki levels: a power level for the onryō and every enemy

2026-12-18 (the beta day), design first and a prototype behind `ki_levels.txt` (**shipped off**: nothing
changes for players until the owner tunes it and turns it on). Code: `src/game/KiLevel.h` (the model),
`src/game/KiSense.h` (the marks), `src/game/KiLevelGame.cpp` (the game side), `tests/ki_level_selftest.cpp`.

The owner: "Eventually we will increase ways to gain ki and increase ki slots with equipment and gear from
battling enemies. It needs to be something we control like how destiny 2 did its power levels or how
legends starts you off weak and enemies with higher ki than you you have a hard time damaging and beating,
although you still can if you play perfect. We should offer that gameplay loop and we can hook ki sense as
a jutsu or focused hearing where it shows an up, down, or - to represent higher ki level, lower ki level,
withing 10 of ki level. Then we can use this to create a story path and the closer you get to Khan to
higher the ki of enemies and bosses."

Two things share the name. **Ki keys** (`Ki.h`, `ki.txt`) are the pool the abilities spend, 5 slots.
**Ki level** (this document) is a number, 1 to 150, that says how strong a fighter is. Gear raises both:
the level through each piece's Ki, the slots through rare perks (section 6).

## 1. What we borrow (clean room: public descriptions, ideas only)

| Idea | Where it comes from | What we take |
|---|---|---|
| Your level is set by your gear, not by experience | Legends: "Ki is determined by the gear you have equipped ... an average across your equipped items" ([Kotaku, 2020](https://kotaku.com/how-to-quickly-level-up-in-ghost-of-tsushima-s-co-op-mo-1845462414)); Destiny 2's Power is the same idea ([Shacknews](https://shacknews.com/article/102358/destiny-2-new-max-level-and-power-level-cap)) | The onryō's level is the weighted average of the worn pieces' Ki (section 2) |
| Harder content gives higher gear | Legends' Bronze, Silver, Gold and Nightmare give gear up to about Ki 35, 105 and 110 ([Kotaku](https://kotaku.com/1845464259); [Twinfinite](https://twinfinite.net/guides/ghost-of-tsushima-legends-max-level-cap-ki/)) | Drops follow the enemy's level, so stronger regions drop stronger gear (section 7) |
| Caps per season | Destiny 2's soft, powerful and pinnacle caps: ordinary drops reach the soft cap, then only special sources go higher ([Twinfinite](https://twinfinite.net/guides/destiny-2-lightfall-power-caps-soft-powerful-pinnacle-d2-power-caps-explained/); [GameSpot](https://gamespot.com/articles/destiny-2-how-to-reach-power-level-1560-fast-in-the-witch-queen/1100-6500980/)) | A cap per story chapter on the level and on drops (sections 2 and 8) |
| The delta scales damage both ways, and being over-levelled helps only so much | Destiny 2 scales your damage and survivability by your Power against the activity's, in steps, with a cap on how far above it can help ([Game Rant](https://gamerant.com/destiny-2-power-level-scaling-challenge-shadowkeep/); a community table, marked partly outdated: [Google Sheets](https://docs.google.com/spreadsheets/d/1b57Hb8m1L3daFfUckQQqvvN6VOpD03KEssvQLMFpC5I)) | Per enemy, continuous, bounded both ways (section 4) |
| A recommended level for content | Legends' missions and raid ask for a minimum Ki (85, 90, 100) ([Kotaku](https://kotaku.com/1845464259)) | Each region and the Khan's approach have a band (section 3) |

What is ours: per-enemy levels (not per activity), the weights, the regions, the perfect-play exemptions,
Ki sense, every number below.

## 2. The onryō's Ki level

- **Gear:** every piece already has a Ki level, 1 to 120 (`Gear.h` `Item::level`; the Equipment page shows
  it). The level is the **weighted average** over ten places: the katana x3, the chest x2, the helmet, the
  mask (the higher of the half and full masks), the two gadget pouches, the back slot and the three charms
  x1 each (13 in all). An empty place counts as `bare` (10): the onryō starts weak, as Legends' players do.
- **The skill tree:** each rank of Hara ("a deeper breath") adds `hara` (2). Later, other nodes may add.
- **The cap:** at most `cap` (120). Stage 2: the cap follows the story chapter (section 8).
- Recomputed once a second; logged when it changes (`ki levels: yours is Ki N: ...`).

Why weighted: the katana does the killing and the chest takes the hits; a charm alone should not move the
level as much. Plain averages (Legends) are one `ki_levels.txt` change away if the owner prefers.

## 3. Enemies' Ki levels

An enemy's level is fixed when the onryō first meets him (within 60 m, or on the first strike), so it does
not change as he walks. It is the sum of:

1. **His place's band.** The island runs south to north along +y (docs/WAR-TABLE.md "Which way is
   north"). Three regions, each a band rising linearly northward: **Izuhara 10-40, Toyotama 40-70,
   Kamiagata 70-100**. The borders are `borders` (-2470 m and +2150 m north): **a guess**, the thirds of
   the occupation dump's span (-7087 m to +6775 m); Omi village (+1830 m) falls in Toyotama, as in the game.
   The owner should move them to the real region lines seen on the map.
2. **His class** (`HitsToKill.h` Kind, from the game's flags and EliteBoss.h's ranks): normal +0, brute +5,
   oni +8, oni_brute +12, elite +10, boss +20.
3. **The held place he stands in** (`Territory.h`, the nearest Mongol-held camp or fortress within 150 m:
   occupied, clearing, raided or lost; freed places add nothing): +5 per fortify level (0 to 3,
   `FortressReact.h`), +5 more in a fortress. A level-3 stronghold is +20.
4. **The Khan's ring** (`khan <x m> <y m> <radius m> <ki>`, none by default): up to that much more the nearer
   he stands to the Khan's place. The new story picks the place; the band already rises toward the north.
5. **Jitter:** a steady -3..+3 by who he is, so a group is not one number.

Clamped to 1..150, so a boss in the Khan's ring can stand above the best gear (120): beatable only by
perfect play, as the owner asked.

## 4. The delta's effect, and how perfect play still wins

`delta` = his level minus yours.

| | He is above you | He is below you |
|---|---|---|
| Your **plain** strikes | x0.85 per 10 (at least x0.35) | x1.08 per 10 (at most x1.25) |
| His hits on you | x1.15 per 10 (at most x2.5) | x0.92 per 10 (at least x0.6) |

Examples (a normal enemy dies in 5 strikes today, `HitsToKill.h`): even, 5; 30 above, about 8 strikes and
his hits x1.52; 65 or more above, about 14 strikes and his hits x2.5. 30 below: 4 strikes and his hits x0.78.

**Perfect play ignores the delta** (the owner: "although you still can if you play perfect"):

- **Perfect counters**: the perfect parry's and perfect dodge's dash-kills, the Iai Flash and the
  challenge's chain, Mushin's dash and a jutsu's hit keep their own amounts. They never pass through the
  scaled step (`RealHit.cpp` `StrikeFloorOwn` is the plain strikes' step only). `damage.txt` `special` still
  holds a sure kill on a brute, Oni, elite or boss to 3 strikes' worth, exactly as today.
- **The opening**: for `opening` (2.5 s) after a perfect parry or dodge of an enemy's attack, the onryō's
  plain strikes on HIM ignore the delta (on every enemy when the game did not say whose attack it was).
  Read from the defense bus (`DefenseEvents.h`), the same events Ki's gains read.
- **Finishers and assassinations** are the game's own kills: never scaled. A stealth kill always kills.
- A perfect parry or dodge takes no damage, so the taken scale cannot punish it.

So against a boss 40 above you: trading plain blows is hopeless (about x0.52 dealt, x1.75 taken), but
every perfect parry opens 2.5 s of full-damage strikes, and every perfect counter lands in full.

## 5. Ki sense

Over each enemy within `sense_radius` (30 m), at most 8 (the nearest): an **up chevron** when his level
is more than `even` (10) above yours, a **down chevron** when more than 10 below, a **dash** within 10.
Up is the highlight's orange, down the Uncommon green, even the Common grey; the shapes differ too, so it
reads without colour. The marks are drawn by the highlight's own pipeline, like the dropped-weapon
finder's markers (`WeaponFinder.h`): nearly constant in size, through grass, in each eye with its camera.

**When:** `sense focus` (the default) while the focused hearing is held by the grip at the right ear
(`FocusGrip.h`); `sense always` for tests; `sense off`. Stage 2: Ki sense as a jutsu of its own (the
skill tree's Spirit school, `JutsuArts.h` Register), with a cost in keys and a minute's duration; the
focused-hearing path stays as the free, always-available form.

## 6. Ki slots (the keys' most) from gear (design, not built)

The keys stay at 5 by default; Hara raises them today (`SkillTree.h`). Gear adds a new perk, **Ki slot**:
+1 key, only on Epic and Legendary charms and chests, at most +2 from gear (7 keys in all, 10 with Hara:
`Ki.h` `kMostKeys`). Wiring: a `Stat::KiSlot` in `Gear.h`, summed in `TotalsOf`, read by `KiGame.cpp` as
`most`. Left for the owner's go: it touches the Ki and gear saves.

## 7. Drops

Today a piece's Ki is `Gear.h` `BaseLevel(class) + 10 x rarity + 0..9`, whoever dropped it. Proposed
(`KiLevel.h` `DropLevel`, tested, **not wired**): **the enemy's level**, plus a rarity step (Common -6,
Uncommon -3, Rare 0, Epic +3, Legendary +6) and -2..+2, at most the chapter's cap + 5. Rarity odds stay
`Gear.h`'s (60/25/10/4/1 %, a tier better from Oni and bosses). So the onryō climbs by fighting slightly
stronger enemies: an Izuhara normal (about 20) drops 14-28 pieces, a Kamiagata stronghold boss (about 125)
drops at the cap. Wiring is one call in `GearGame.cpp`'s drop roll, behind the same word.

## 8. The story path

The bands are the story's spine: **Izuhara (10-40) -> Toyotama (40-70) -> Kamiagata (70-100) -> the Khan's
ring (100-150)**. Each chapter of the new story has a cap (Destiny 2's caps per season): chapter 1 caps
gear and the level at 50, chapter 2 at 80, chapter 3 at 110, the Khan's chapter at 120. A region's
strongholds (fortify 3) are +20, so each region has a "come back later" place. Freeing places lowers the
region's levels (freed places add nothing), so liberation (`Liberation.h`) is felt in the fights.

## 9. The knobs: `ki_levels.txt` (one file, live)

Nothing without the file or without the word `on`. Words on any line, `#` a comment, `=` or spaces:

```
on                          # the levels, their log, Ki sense and the scaling
scale off                   # no damage scaled: levels, log and sense only
sense focus|always|off      # (focus)
sense_radius 30             # m
bare 10                     # an empty place's Ki
cap 120                     # the onryō's most
hara 2                      # per rank of Hara
band izuhara 10 40          # and toyotama 40 70, kamiagata 70 100
borders -2470 2150          # m north: the regions' borders [guess]
class boss 20               # normal 0, brute 5, oni 8, oni_brute 12, elite 10, boss 20
fort 5                      # per fortify level; fortress 5; fort_radius 150 (m)
khan 0 6000 1500 30         # x m, y m, radius m, Ki (none by default)
jitter 3
even 10                     # Ki sense's dash band
dealt 0.85 0.35             # per 10 above, least; dealt_down 1.08 1.25 (per 10 below, most)
taken 1.15 2.5              # per 10 above, most; taken_down 0.92 0.6 (per 10 below, least)
opening 2.5                 # s after a perfect parry or dodge
```

## 10. The prototype (what is built, what is a guess)

**Built:** the model (`KiLevel.h`: the words, the onryō's level, an enemy's level, the bands, the held
places, the Khan's ring, Ki sense, the two scales and the exemptions, `DropLevel`); the marks (`KiSense.h`);
the game side (`KiLevelGame.cpp`): enemies met within 60 m every 0.5 s, each logged once with his level,
yours, the delta and both scales; the plain strikes scaled in `RealHit.cpp` `StrikeFloorOwn` (with the
least the game's damage step must land); the hits on the onryō scaled by a lethal guard of its own in the
damage step's chain (`JinBuffsGame.h`; the chain now holds 6, was 4); the openings from the defense bus;
the marks while the focused hearing is held; a summary every 10 s.

**Guessed, to tune in the headset:** every number in section 9; the region borders; whether the game's
own damage step lands more than our scaled least on some strikes (then the scale is partly lost: watch
the `hits to kill:` line next to the `ki levels:` line); the mark's size and height (185 cm over the feet).

**Not in it:** hits-to-kill off (`damage.txt` `hits off`) or a most health not read leaves plain strikes
unscaled; arrows and kunai are not scaled (they do not pass `StrikeFloorOwn`); a striker more than 60 m away
(an archer) is not scaled until met; the marks are not held across frame generation's made frames (they
keep the newer image's); no Ki sense jutsu, no Ki-slot perk, no drop wiring, no chapter caps.

**For EnemyAI (`EnemyAI.h`, proposed, not edited while its agent works):** a `level` field on `Who` or
`Target`, filled by `kilevel` at the first meeting, so the target pick and the reactions can read it (a
much stronger enemy might press harder: fewer waits, more unblockables).

## 11. A three-minute headset test

1. Put `ki_levels.txt` in the game folder with `on` (and `sense always` for the first minute).
2. Near a Mongol camp: each enemy gets a mark over his head (orange ^ above you, grey - even, green v below).
   Log: `ki levels: ki_levels.txt read: ON`, `ki levels: yours is Ki N`, `ki levels: met ...` per enemy.
3. Fight one marked ^: plain strikes take more cuts; his hits hurt more. Log: `ki levels: your plain strike on
   ... x0.xx` and `ki levels: a blow by ... (x1.xx)`.
4. Perfect-parry him, then strike within 2.5 s: `ki levels: a perfect parry of ...'s attack: his Ki ignored`
   and `your strike in a perfect parry's or dodge's opening ... x1.00`. A perfect counter kills as today.
5. Change to `sense focus`: the marks show only while the right hand grips at the right ear.
6. Remove the file: `ki levels: ki_levels.txt not there: off`, the marks go, damage is today's.
