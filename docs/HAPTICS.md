# Haptics

> **Status (2026-12-10):** Built and in use: the touch buzz and the clash in the controllers are ✅ in the README.

One policy for every pulse of the controllers: `src/xr/Haptics.h` (pure logic, tested by
`haptics_selftest`), used by `PulseHand` and `BuzzHands` in `src/xr/HeadTracking.cpp`.

The owner's design (2026-12-04):

- "Haptics are okay for menus and interactions. In combat, playing Jin, focus on sensory
  connection, not telegraphs."
- "Hold the sword, and depending on how you twist your hands, you might feel a vibration."
- "When the sword gets hit (the clang vibration), the worse your guard, the stronger the
  haptic."
- "The same with the enemy's damage: if it's a lot of damage and you block it, good for you,
  and you feel a really big shake."

## Categories

Every pulse has one. `haptics::Shape` says whether it is felt, and how strongly.

| Category | What | Felt |
|---|---|---|
| Menu | the VR menu (open, close, tabs, pointing), recenter | as asked, always |
| Interaction | taking the bow and arrows, nocking and drawing, gadgets, the reins, the horse call, the sword's draw and sheathe, the tanto, snap turns, the focus's start (Mushin), auto calibration's cue | as asked, always |
| Contact | the drawn blade in the hand (below), the blade meeting solid things (sparks.txt ticks, a prop's armour), a hand touching things (the touch buzz, `no_touch_haptics.txt` still turns that off) | times `contact` |
| Impact | blocks and clashes, arrows swatted, hits landed; damage taken | times `impact`; damage taken times `damage` |
| Telegraph | anything that warns of an attack (the standoff's attack and step buzzes) | **never** |

The one exception (2026-12-08, attack_tell.txt, on without it): since the glints are gone, an
enemy's windup aimed at Jin buzzes both hands (two pulses red, one blue), as an Interaction
cue. docs/GAME-SOUND.md, "The glints at the source".

Over 1, a gain also lengthens the pulse (an amplitude cannot pass 1). The only raw pulse left
is the "wake" buzz the XR thread sends while a controller is not tracked.

## haptics.txt

Words, in any order, `#` for comments:

```
contact 1     # the blade in the hand, 0 to 2
impact 1      # blocks, clashes, hits landed, 0 to 2
damage 1      # damage taken, 0 to 2
off           # no Contact and no Impact at all (menus and interactions stay)
```

No file: all on at 1. The launcher's Hands tab: "Combat haptics: feel contact and impacts",
On (no file), Gentle (0.5, 0.7, 0.7), Strong (1.5 each), Off. The mod reads it once a second.

## The drawn katana in the hand (Contact)

`haptics::TwistFeel`, fed each XR update from the right controller while the katana is out in
it (not on its way, not with a gadget in the hand). The controller's turn comes from two
orientations (`SpinOf`); the blade's long axis is taken as the grip pose's -Z (out of the
fist). It is split into the twist about the blade and the turn across it.

- **The edge turning**: a faint tick (0.22 for 15 ms) for every 25 degrees of twist about
  the blade, while it twists at 1.5 rad/s or more. A slow drift is nothing.
- **A quick change of the twist**: a short burst (0.3, up to 0.45, for 20 ms) when the twist
  rate changes by 60 rad/s per second or more (smoothed over 30 ms against tracking noise).
- **Through the air**: when the tip (90 cm out, plus the hand's own speed) passes 6 m/s, a
  few ticks (0.22, up to 0.33, for 18 ms) in the first 0.2 s of the swing only; the next swing
  counts once the tip is under 4.2 m/s.
- **Never constant**: at least 60 ms between two pulses, and it waits while any other pulse
  lasts.

The numbers are `TwistConfig` in `Haptics.h`. Faint but felt: 0.15 for 12 ms was not felt in
the headset (bout 66), so the ticks are a little above that.

## Blocks and clashes (Impact)

`xr::ClashFelt(GuardFeel, Attack)`. The ring is `clash::StrengthOf` (a hit for 20 ms, then a
ring at 18 Hz that fades), its numbers from `haptics::ImpactRing`:

**The guard's badness** (`Badness`, 0 best to 1), from what the block code knows
(`blockhit::Met` and `Press` in `BlockHit.cpp`):

| Part | Share | Good | Bad |
|---|---|---|---|
| The grade | 0.30 | perfect parry 0, soft parry 0.35 | block 0.7 (none 1) |
| The crossing angle against the attack | 0.25 | square (0 degrees from a right angle) | 45 degrees off |
| Where on the blade they met | 0.20 | within 30% of the hilt | at the tip (95%) |
| The blade's swing into the attack (cm/s of the tip against the way the enemy's blade moves; its fastest if that way is not known) | 0.10 | 2400 cm/s | still |
| Hands | 0.15 | both on the hilt | one |

A part that is not known (the game's own block with no crossing, an arrow) counts as
middling (0.5).

**The attack's weight** (`Weight`, 0.5 to 2.5; a sword's ordinary cut is 1): the weapon
(Recoil.h `Mass`: sword 1, pole 1.25, shield 1.35, mace or heavy axe 1.7) times its speed
where they met (0.75 to 1.5, by 800 cm/s), at least the game's own block damage of the hit
divided by 25 (a heavy attack's 62.5 is 2.5); a heavy attack 1.4 times, an unblockable at
least 2 (not known yet: the fields are there). The block damage comes from the game's damage
function (`HitLog.cpp OnDamage`, hit +0x98, flags 0x03800000): a clash that began within
250 ms without it rings as heavy as it, if heavier, and the next clash within 250 ms takes it.

**The ring**: with `b` the badness and `d` the weight from 0 (0.5) to 1 (2.5),
the hit 0.45 + 0.35 b + 0.3 d, the ring 0.25 + 0.45 b + 0.3 d, its fade 0.05 + 0.1 b +
0.08 d s, its length 0.15 + 0.3 b + 0.25 d s. So a worse guard and a bigger blow are each a
stronger, longer shake: a square two-handed perfect parry near the hilt of a sword's cut is a
crisp 0.53 tap for 0.21 s; a one-handed block at the tip of a heavy axe's blow is full
strength for 0.7 s.

**Hands**: the right holds the katana and gets it all. With both hands on the hilt the left
gets 0.85 of it; with one, 0.3 (through the body).

The old ring (`clash::RingFor`: a perfect parry rang longest) is no longer used by the
mod; `clash::Scaled` stays for its selftest. `xr::Clash(grade, twoHands, weight)` is the same
with only the grade known (the arrow deflect).

## Damage taken (Impact, `damage`)

`HitLog.cpp OnDamage`: a hit on Jin with damage (hit +0x94) sums into `xr::DamageTaken`;
the next update is a short heavy thud in both hands (`DamageThud`): 0.5 to 1 for 40 to 100 ms,
full at 30% of Jin's most health (+0x1970).

## Hits landed (Impact)

`xr::HitLanded(share, kill)` from `RealHit.cpp`: the right hand, 60 ms (as before), 0.6 to 1
by the share of the target's health the hit took (full at half of it); a kill is full, with a
tail of 0.45 for 110 ms after it. Finishers, the focus's strike, the standoff chain and the
tanto's assassination use it too. A prop's hit stays `HitPulse(0.6)`.

## The headset test

Not tested in the headset yet. To check, with the log open (`haptics:` lines):

1. Draw the katana and hold it still: nothing. Twist the wrist slowly: nothing; twist it
   firmly: faint ticks as the edge turns; flick it: one burst. Swing hard: a brief whisper at
   the start of the swing, not all the way. None of it should feel like a constant buzz.
2. Block a swordsman's light attack square, both hands, near the guard: a short crisp tap.
   Block the next one skewed, one hand, near the tip: clearly stronger and longer.
3. Block a heavy attack (a brute's mace or axe): a big shake either way, biggest with a poor
   guard. The log line `haptics: clash, ...` gives the badness, weight and block damage.
4. Take a hit: a thud in both hands, heavier for a bigger hit.
5. Land a light cut, a big cut and a kill: stronger with damage, the kill with a tail.
6. A standoff: no buzz when an enemy steps or attacks (telegraphs off).
7. `haptics.txt` with `off`: the menu and the bow still buzz, combat does not. `contact 0`:
   no twist ticks. `impact 2`: stronger, longer clashes.
