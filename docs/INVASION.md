# Invasion

The direction for Tsushima VR beyond the open alpha: the island under a real invasion,
felt from inside a headset. This page says what that means, what the mod already does
toward it, and what is planned. **Anything marked "planned" is not built yet.**

Tsushima VR is an unofficial, free, non-commercial mod for owners of Ghost of Tsushima:
Director's Cut (PC). It ships no game assets.

## 1. The idea

In the flat game you watch a samurai fight an invasion. In VR you are the one standing
in it. The enemy comes in numbers, from more than one side, with arrows from the
treeline while the swords close in. You are outnumbered, and every swing is yours: no
attack button, only your arms, your blade and where you put it.

So the invasion is the design goal. More enemies, fighting harder, in more places, and
a player who has to read the crowd and hold their ground with their own body.

## 2. The telling

*This is original flavour for the mod, not the game's story.*

> In the autumn of 1274 the fleet came out of the west, and Tsushima was the first
> shore it touched. The songs say the island fell in a day. They are wrong about that.
> It fell slowly, village by village, because the invaders did not stop coming.
>
> In this telling, the first landing was only the head of the spear. Behind it came
> ship after ship of fresh men, levied from every land the Khan had taken, with orders
> to hold the island as a harbour for the war that was to follow. Patrols became
> columns. Camps became forts. Where one rider once watched a road, there are now ten,
> and archers on the ridge above them.
>
> Jin is still one man. He cannot win by waiting for a fair fight, because there are no
> fair fights left on Tsushima. He wins by surviving the ones in front of him, and then
> the next ones.
>
> And the old stories have started to walk. Farmers speak of warriors who do not fall,
> of masked hunters in the fog, of fights that end only when the moon goes down. The
> invasion has woken more than the island's anger.

## 3. What the mod already does

As of 2026-12-02, ahead of the open alpha on **Friday 2026-12-04**. Details are in
[STATUS.md](STATUS.md) and [ALPHA-CRITERIA.md](ALPHA-CRITERIA.md).

**Your blade is the weapon**

- Real katana swings hit enemies through the game's own damage system, with no attack
  button. Damage depends on how hard the swing is and where it lands.
- The real blade makes the game's own blocks, soft parries and perfect parries, with
  sparks and a clash in the controllers.
- The game's finishers, and its counter after a perfect parry, work in the headset.
- Animals can be fought too: deer, boars, bears, wolves and others (built, still being
  tried in the headset).

**More enemies attack at once** (`more_attackers.txt`)

The game normally lets only a few enemies attack you at a time, and few archers shoot.
This file raises those limits. Its numbers are
`<melee> <archers> <together> <free archers> <crowd> <attacks>`:

| Number | What it does |
|---|---|
| melee | Raises the game's budget for melee attackers |
| archers | Raises how many archers may shoot at once |
| together | 1: archers keep shooting while the swords attack |
| free archers | 1: archers do not take up the melee attack slots |
| crowd | How many melee enemies one attack wave can hold |
| attacks | How many times longer an attack wave lasts before the enemy regroups |

The release default is **`8 8 1 1 8 3`**: a melee budget of 8 and up to 6 archers (the cap) can be on
you at once, archers shooting during melee waves, and waves three times as long.

**More enemies in the world** (`more_enemies.txt`)

The open world spawns wandering groups and ambushes from pools. This file makes them
come back sooner and in greater numbers. Its numbers are
`<how often> <how many> <groups>`:

| Number | What it does |
|---|---|
| how often | Divides the wait before a pool may spawn again (never under half a second) |
| how many | Multiplies how many enemies the world may hold before spawning stops |
| groups | Multiplies how many groups of each pool can be alive at once |

After the numbers, words (any order, each optional; built 2026-12-08, not tested in the game yet):

| Word | What it does |
|---|---|
| `size <x>` | Multiplies the members of each wandering group and ambush (1 to 12; 1 is the game's own) |
| `garrison <x>` | The same for camps, occupied places, roadblocks and story fights (1 to 12) |
| `animals <x>` | The same for groups of hostile animals only: bears, wolves, boars, Oni dogs (1 to 12; 2026-12-09) |
| `cap <n>` | The most added members alive at once (default 150, at most 300) |
| `fps <n>` | No new members while the game makes fewer frames a second (0 to 144, default 50; 0 is no guard) |

The added members are copies of the group's own, made the way the game makes them, two at a
time where the player is not looking where possible. "Triple everything" (2026-12-08) was
**`48 24 12 size 3 garrison 3`**. The numbers go up to 100, 50 and 24.

The default since 0.2 (the war scale, 2026-12-09; the same with an empty file) is
**`96 48 24 size 9 garrison 9 animals 3`**. A folder still holding the 2026-12-08 text gets the
war scale too. Not tested in the headset yet.

Beside them, `oni.txt` starts the mod's own Oni groups: 4 groups of 6 since 0.2 (`groups 4`,
`size 6`; it was 2 of 3).

The mod writes both files with its own defaults the first time it meets the game folder; the
launcher's Combat tab turns them on and off. Delete a file to get the game's
own behaviour back.

**Still in progress for the alpha:** enemies guarding against VR swings, the VR bow, and
the gadgets. The bigger crowds also need more testing.

## 4. Planned

None of this is built. These are ideas being worked toward, in no fixed order.

**Custom events (planned)**

- **Village raids:** a settlement under attack when you arrive, with people to save
  before it burns.
- **Sieges:** hold a gate, a wall or a farmhouse while waves come at it.
- **Ambush waves:** a quiet road that turns into a fight from both sides.
- **Reinforcements:** horns, then riders arriving mid-fight if you are too slow.
- **Night assaults:** attacks in the dark, where you read the enemy by torchlight and
  sound.

**Difficulty tiers (planned)**

Steps from "the game's own fights, in VR" up to "the invasion", set by how many attack
at once, how often groups spawn, and how aggressive they are. **Lethal** is planned as a
separate, opinionated fork later on, for players who want it hard and do not want it
balanced for everyone.

**Expansions (planned)**

New event types, regions under heavier occupation, and enemy types, added over time as
the mechanics underneath become stable.

## 5. Two tracks

Over time the project splits into two tracks.

**(a) A modern, stable VR release of the base game.** The story and open world as the
game made them, played in VR with your body and your blade: comfort options, settings in
the launcher, and following game updates. This is what the open alpha and the beta lead
to.

**(b) A Total Conversion into true invasions (planned).** The same VR base, with the
island turned into a living war: events, waves, objectives and higher stakes. It draws
on ideas from the game's Legends mode to add chaos and fun:

- fights in **waves**, each harder than the last
- **elite enemy types** that change how you have to fight
- **mythic and supernatural flavour**, in the spirit of the island's old stories
- **objectives** beyond "kill everyone": defend, escort, hold, escape

How this is done: the mod is for owners of the game and ships no game assets. Legends
mode is used as inspiration, and where its content is used at all, it is the game's own
content loaded by the game on the player's machine, never copied into the mod. Legends'
online co-op is not part of this plan.

## 6. How the mechanics are built

Briefly, for those following the work:

- **Spawns.** The mod changes the numbers the game's own spawn system uses as it reads
  them (cooldowns, world limits, live groups per pool), rather than adding enemies of
  its own. The enemies are the game's, with their own AI.
- **Attackers at once.** The game's encounter director decides who may attack. The mod
  raises its budgets, lets archers and swords attack together, and fills each melee wave
  with the nearest enemies the game itself would choose.
- **Aggression.** Longer attack waves mean less waiting between attacks. Being able to
  block for real makes the game easier, so pressure has to go up to match.
- **Enemy guarding.** In progress: enemy weapons and shields stopping your swings, so a
  crowd fights back with more than its attacks.
- **Difficulty.** Every change is a setting with the game's own value as the floor, so
  tiers can be built from the same switches. Fights should stay readable: more enemies,
  not attacks you cannot see coming.
- **Safety.** If the game's code or tables are not what the mod expects, it changes
  nothing. Every change is undone when its file is removed.

---

Ghost of Tsushima is a trademark of Sony Interactive Entertainment. This is an
unofficial, non-commercial community mod, not affiliated with Sucker Punch, Nixxes, Sony
or PlayStation.
