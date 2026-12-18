# The player's own signs, and the jutsu levels (2026-12-18)

The owner, 2026-12-18: "The jutsu need to have customizable input so if I want a jutsu to be forward
instead of what it is I should be able to but the jutsus should have levels and If it's one hand sign
it's level one and if it's two it's level two and three is level three. Three handsigns so we be max
while we polish the input mechanic." Then: the 2nd and 3rd signs are a chain the player sets per jutsu;
levels are gated ("needs the previous to level up. Increases the jutsu and effects"); every table is
customizable ("so it's like the users creates their Onryo").

Status: a prototype. Nothing here has run in the headset.

## The model

- Each art has its own chain of up to 3 signs for each input way: **clap** (the two-hand seal stance,
  HandSigns.h signs such as `R+90`, `L-90R+90`) and **seal** (the one-hand seal's tips, OneHandSeal.h:
  `forward back in out`; the fist seal reads the same tips, as before).
- **Level N** is cast by making the first N signs of the art's chain. 3 is the most.
- **Gating**: the level cast is min(signs made, the rank learned in the skill tree). The tree already
  sells ranks in order (SkillTree.h `Learn` buys rank+1 only; tested). The recognizers are given only
  the levels the player has learned, so:
  - rank I: the first sign casts at once (no other chain starts with it);
  - rank II/III: after a sign that could go on, the art waits `alone` (hand_signs.txt, 0.6 s by default; it
    was 1.5 s) for the next one, counted only while the hands are back at the clasp (a sign still held
    never runs it out), and letting go or the hands parting casts at once.
  The player cannot make "more signs than learned" (the rank-I sign casts at once), so instead: the first
  time in a session an art is cast at its learned rank while its chain is longer and the next rank is
  built, a banner says "level II needs rank II. Skills, in the VR menu" (once per art).
- The level played: JutsuArts.h `CastLevel(spell)`, set by the gate (JutsuGame.cpp Ask) just before the
  art's `cast`; `RankNow` reads it in place of the tree's rank (an art's own file `rank` stays a floor,
  for tests). A cast from anywhere else (level 0) plays at the rank learned, as before.
- **The only conflict rule**: among the arts that cast now (the loadout's equipped arts; with
  jutsu_loadout.txt off, every art, the equipped first) no two share a FIRST sign in the same way.
  After the first sign the chain is that art's alone. Reserved first signs: the Guide's (`L-90`; for one
  hand only its whole chain `out out` is reserved, `out` alone is free since 2026-12-18) and the secret's (`L+90R-90`, never shown). Kanashibari's chain
  (`L+90R-90 out in`) and the Guide's are fixed: not in the book, never editable.
- Limits of the ways: the clap has 8 plain signs, 6 free first signs (enough for 6 slots). The seal
  has 4 tips, all free as first tips (the owner, 2026-12-18: "free it up"): **at most 4 equipped arts can
  have a one-hand chain at once**. An art that starts with `out` waits `alone` even at rank I (it could still
  become the Guide's `out out`).

## Storage

The book (JutsuSigns.h `Book`) is part of the loadout record (JutsuLoadout.h `Loadout::book`), so it
lives exactly where the loadout does: per save slot beside the saves (`<slot>.jutsu`), and
`current.jutsu`. Lines, written only for the chains the player changed:

    sign gofu clap R+90 L+90 R-90
    sign gofu seal back in out
    signs_seeded

A chain not written is the shipped default (JutsuSigns.h `kDefaults`), so a default can still be
tuned later. Older builds read such a record and count the `sign` lines as "not understood" (the
loadout itself is kept). A save with no record takes current.jutsu (as the loadout does), else the
defaults.

The defaults keep today's first signs where they can: the six first-run arts (Gofu, Hitodama, Urami,
Onibi, Ikazuchi, Tsukumo) and the owner's six (Urami, Sumigakure, Ikazuchi, Tsukumo, Genjutsu, the
secret) each get unique first signs with no change (tested).

**Equipping** an art whose first sign is taken: the art that was there keeps it; the newcomer gets the
first free first sign (the replaced art's, when one was replaced), written as its own, with a log
line and a banner. With none free (only the seal can run out) the newcomer has no chain in that way
until the player records one: logged, a banner when it was just equipped, and said on its Signs page.
At a load the slots in order keep their first signs (the log only).

**Migration**: hand_signs.txt keeps its settings (`tolerance`, `hold`, `timeout`, `purity`, `step`,
`settle`, `menutap`, `probe`, `poses`, `jutsu_sounds`): the tables are built with them. A table the
mod shipped (any of HandSigns.h's) is today's defaults. A player's own spell lines seed, once, the
arts they name (an old id included: `spell chi_homura L+90` gives Urami's chain `L+90`, the rest from
its default); the record says `signs_seeded` after. The word `table` in hand_signs.txt keeps the old
fixed tables (the file's, ActiveTable/ActiveTips), for a fallback in the field.

## Recognizers

No new recognizer. JutsuSigns.h `Plan` lists, per way, the arts that cast and how many levels; then
`ClapTable` makes a hand-sign table with one spell a level (`gofu:1` = the first sign, `gofu:2` = two,
...), the Guide and the secret added, the file's settings kept; `SealTable` the same for the one-hand
seal (one row a level; `onehandseal::Table::kMost` raised to 96). The cast's id names the level
(`ParseLevelId`). The tables are rebuilt (at most once a second, and only while both recognizers are
idle) when the book, the loadout, the ranks or hand_signs.txt change.

## Editing in VR (recording by doing)

Skills page, an art, **Signs**: its chains with their levels (I, II, III; "rank II needed"), and the
buttons **Clap**, **Seal**, **Reset**, **Back**. Clap or Seal arms a recording for 60 s and closes the
menu; the player makes the seal stance (or the one-hand seal) and up to three signs. While armed, that
way's recognizer has a recording table (every chain of up to three plain signs; 584 for the clap, 84
for the seal), so the existing timing (`hold`, `settle`, `kAloneS`, letting go) decides where the
chain ends. Then:
- the first sign reserved: refused ("that first sign opens the Guide", or "that first sign is
  taken");
- the first sign another equipped art's in that way: refused ("Onibi starts with it");
- else kept as the art's chain: the learned chime, a banner, the log, and the Skills page reopens on
  the art's Signs. Reset gives back both default chains.
Tips (`out`, `in`) are not recorded for the clap (only the secret uses them).

## Log lines for a headset test

    jutsu signs: the tables: clap gofu R+90 (I of 3 learned) | ...; seal ...; left out: ...
    jutsu signs: CAST gofu level 1 of 1 learned (signs made 1) by the clap
    jutsu signs: recording gofu's clap chain: ...   / recorded ... / REFUSED: ...
    jutsu signs: settled: onibi's clap chain now starts with R-90 (L+90R+90 was taken)

## Risks

- The recording table is big (584 chains); per frame the recognizer scans it a few times (cheap, but
  untested in the headset).
- Arts read `RankNow` continuously; the level of the art's last cast holds until its next cast.
- The seal's 3-art limit (above).
- The one-hand seal's school-and-clasp rhythm is gone: every chain is the art's own from its first
  sign.
