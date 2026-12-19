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

**When:** `sense focus` (the default: `on` alone) only while the focused hearing is held by the grip at
the right ear (`FocusGrip.h`; the owner, 2026-12-18: "ki sense should only work during focused hearing so
when I put grip on right ear"; `KiLevel.h` SenseShown); the Ki over a close mark follows the same rule (it
is drawn only with the marks). `sense always` for tests; `sense off` (the free form off; the jutsu below
still works for its time).

**As a jutsu (stage 2, built):** Ki sense stands in for **Reigan** 霊眼, the spirit eye (Stealth, tier 1,
earned; its own art, the glow through walls, is not built: docs/JUTSU-TREE.md). Its signs (`L-90R+90`
then `L+90`; one hand out, in, in), its Ki row (1 key, x1.25 with two hands) and its loadout place cast
Ki sense's marks for `sense_jutsu` (15 s within 40 m), x the row's power with two hands (1.5: 22 s,
60 m, the most the enemies are met at). The sign again ends it. It is registered `interim`, so
Reigan's own code replaces it; and `available` only while `ki_levels.txt` is on (`JutsuArts.h`
Art::available, new): without the word Reigan stays "coming later" and cannot be equipped, exactly
as before. The focused hearing stays the free, always-available form.

**An enemy's level, close (fix/ki-marks, 2026-12-18):** every marked enemy within `sense_close` (8 m)
has its Ki written over its mark, in the mark's colour: each digit one more glow of the same pipeline, a
seven-segment figure traced as one stroke of the 9 points (`KiSense.h` DigitOf, ProjectDigits; a part is
drawn twice where a pen would lift). It replaced the banner ("Ki 47: stronger (yours 32)"), which in a
fight drew and sent a new ink strip on the XR thread every 2 s (24 fade steps each) and took the banner's
place from the real notices. The nearest close one is still logged once each time it changes:
`ki levels: Ki sense: <id> close (6.5 m): "Ki 32: even (yours 28)" written over its mark (no banner)`.

**What the marks cost (fix/ki-marks):** each glow of the highlight's pipeline was a triangle over the
whole eye (2688 x 2880), every headset frame, in each eye: 8 marks were 8 full-eye passes with blending.
Now each glow is drawn with the scissor cut to its own box (`GlowMath.h` BoxOf, `Highlight.h` DrawBoxed):
a mark is a few thousand pixels (under 0.1% of the eye), one out of the image costs nothing. The scabbard's
highlight, the finder's markers and the dropped weapons' highlights go the same way. Logged once a
minute: `highlight: the last 60 s: N glows drawn in their own boxes (P px each on average, x% of the eye ...)`
and `ki levels: the cost on the game's thread, the last 60 s: ...` (the scans, your level, the marks).

**Steady across frame generation's made frames (fix/ki-marks):** the marks and their digits are held
halfway between the eye's two real images like the finder's markers (`FgOverlayHold.h` HoldView); each
enemy keeps its place in the list while it stays marked (`KiSense.h` Places), so a made frame mixes a
mark only with its own earlier self. Before, a made frame showed the newer image's marks, half a step
ahead of the world under them, and back on the next real image: they shimmered.

**Your level:** on the Equipment page (the paper doll) and the Inventory page's top, before the
stats: "Your Ki 34 (gear 32.4, Hara +2); +1 Ki slot from your gear. Stats: ...". When it changes
(a piece put on or off, a Hara rank) the banner says "Your Ki: 32 -> 36".

## 6. Ki slots (the keys' most) from gear (stage 2, built)

The keys stay at 5 by default; Hara raises them (`SkillTree.h`: 6, then 7). Gear adds a second perk,
**Ki slot**: +1 key while worn, only on Epic and Legendary charms and chest armour
(`Gear.h` `KiSlotFits`), at most +2 from gear (`KiLevel.h` `kMostGearSlots`): 7 keys, 9 with Hara.

- **Rolled** on a drop while `ki_levels.txt` is on: an Epic at `ki_slot`'s first chance (25 %), a
  Legendary at its second (50 %) [guess]. It is a second perk beside the piece's own (`Item::kiSlots`),
  so no piece loses its stat for it.
- **Applied** through the Ki pool: `Ki.h` `Pool::SetGearMost` (beside the challenge's extra slot;
  `most` = ki.txt's + the extra + the gear's), set by `KiLevelGame.cpp` once a second when the worn
  count changes (`ki: the gear's Ki slots +N (the worn gear): most 5 -> 6`). Taken off full: the Ki
  over the new most is trimmed. `ki_levels.txt` off: the slots go (0).
- **Saved** in `tsushimavr_gear.json` as `"ki_slots": 1`, only on a piece that has it (older saves and
  pieces without it are byte for byte as before); read back only where it may be (a hand-edited
  Common is refused).
- **Shown** on the item's page ("Ki slot: you hold one more Ki while it is worn (+2 at most from gear).")
  and in the log's description (`..., +1 Ki slot`).

## 7. Drops

Without the word a piece's Ki is `Gear.h` `BaseLevel(class) + 10 x rarity + 0..9`, whoever dropped it.
With `ki_levels.txt` on (stage 2, **wired**: `GearGame.cpp` OnDeath calls `KiLevelGame.cpp` OnDrop after
`Loot.h` RollLoot): **the enemy's level**, plus a rarity step (Common -6, Uncommon -3, Rare 0, Epic +3,
Legendary +6) and -2..+2, at most `cap` + 5 (`KiLevel.h` `DropLevel`). His level is the one he was met
at; an enemy never met (killed from beyond 60 m) is levelled from where he fell. Rarity odds stay
`Loot.h`'s (60/25/10/4/1 %, a tier better from Oni and bosses and strong fortresses). So the onryō climbs
by fighting slightly stronger enemies: an Izuhara normal (about 20) drops 14-28 pieces, a Kamiagata
stronghold boss (about 125) drops at the cap. `drops off` keeps Gear.h's levels (the Ki-slot perk still
rolls). Without the word nothing changes, not even the generator's sequence (no rolls are drawn).
Log: `ki levels: <who>'s drop (Rare charm), his Ki 34: the piece's Ki 35` and, when it differs, the
level the old table would have given.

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
drops off                   # stage 2: drops keep Gear.h's levels (default: at the enemy's Ki)
ki_slot 0.25 0.5            # the Ki-slot perk's chance on an Epic, a Legendary charm or chest
sense_jutsu 15 40           # Ki sense as a jutsu (Reigan's signs): s and m with one hand
sense_close 8               # m: a marked enemy this near has its Ki written over its mark (0 none)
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

**Stage 2 (built, 2026-12-18, `feat/ki-levels-2`):** drops at the enemy's Ki (section 7); the Ki-slot
perk rolled, saved, shown and applied through the Ki pool (section 6); Ki sense as a jutsu standing in
for Reigan, the close enemy's level and your level change on the banner, your level on the Equipment
and Inventory pages (section 5). Tests: `ki_level_selftest` (the words, the perk's roll and cap, the
lines), `ki_selftest` (the pool's gear slots), `gear_selftest` (the perk's save), `in_game_menu_selftest`
(the pages' lines), `jutsu_selftest` (an art behind its switch). **Guessed:** the perk's chances, the
jutsu's 15 s / 40 m, the close banner's 8 m, and whether the banner over the Ki readout reads well in
the headset. None of stage 2 has been in the headset.

**Not in it:** hits-to-kill off (`damage.txt` `hits off`) or a most health not read leaves plain strikes
unscaled; arrows and kunai are not scaled (they do not pass `StrikeFloorOwn`); a striker more than 60 m away
(an archer) is not scaled until met; no chapter caps (one `cap` for now); Ki sense
has no tree node of its own (it borrows Reigan's until Reigan's art is built: then a node, or Reigan
showing the marks too, is the owner's call); the taken weapons kept the first time a type is taken
(`Loot.h` MakeTaken's level-20 piece) are not drops and keep their level.

**For EnemyAI (`EnemyAI.h`, proposed, not edited while its agent works):** a `level` field on `Who` or
`Target`, filled by `kilevel` at the first meeting, so the target pick and the reactions can read it (a
much stronger enemy might press harder: fewer waits, more unblockables).

## 11. A three-minute headset test

1. Put `ki_levels.txt` in the game folder with `on` (`sense focus` is the default).
2. Near a Mongol camp, close the right grip at the right ear (the focused hearing): each enemy gets a mark
   over its head (orange ^ above you, grey - even, green v below); let go: the marks fade. Within 8 m its Ki
   is written over its mark.
   Log: `ki levels: ki_levels.txt read: ON`, `ki levels: yours is Ki N`, `ki levels: met ...` per enemy.
3. Fight one marked ^: plain strikes take more cuts; his hits hurt more. Log: `ki levels: your plain strike on
   ... x0.xx` and `ki levels: a blow by ... (x1.xx)`.
4. Perfect-parry him, then strike within 2.5 s: `ki levels: a perfect parry of ...'s attack: his Ki ignored`
   and `your strike in a perfect parry's or dodge's opening ... x1.00`. A perfect counter kills as today.
5. Change to `sense always`: the marks show without the grip (for tests); `sense off`: never (Reigan's cast still does).
6. Remove the file: `ki levels: ki_levels.txt not there: off`, the marks go, damage is today's.

Stage 2, three more minutes (with `on` and `skill_tree.txt` `all`, so Reigan is learned):

7. Open the menu's Equipment page: the stats' line starts "Your Ki N (gear ...)". Put a piece on or off:
   the banner "Your Ki: a -> b"; log `ki levels: yours is Ki N ...; the gear's Ki slots +0`.
8. Kill a few enemies until one drops: `ki levels: <who>'s drop (...), his Ki N: the piece's Ki M`, then
   gear's own `dropped by` line with the same Ki. The piece's Ki is near his (Common 6 under, Legendary 6 over).
9. Put Reigan on the jutsu loadout (it shows as built only with `on`), make its signs: the marks for 15 s
   with `sense off` too. Log `ki levels: Ki sense CAST (standing in for Reigan; one hand, x1.00): the marks for
   15 s within 40 m`, then `Ki sense's jutsu ended (its time)`. Walk within 8 m of a marked enemy: its Ki
   written over its mark (no banner); log `Ki sense: <id> close (... m): "Ki 47: stronger (yours 32)" written
   over its mark`.
10. An Epic or Legendary charm or chest with "Ki slot" on its item page (a Legendary has 1 in 2): wear it,
    the Ki readout shows one more key; log `ki: the gear's Ki slots +1 (the worn gear): most 5 -> 6`.
