# Test list (bout 154 onward, 2026-12-04)

> **Archived 2026-12-10: the test list of the 2026-12-04 bouts. What to test now is in the README ("New and untested") and CHANGELOG.md.**

> *A record of the 2026-12-04 bouts, not the current list. What to test in 0.2 is in the
> README ("New and untested") and [CHANGELOG.md](../../CHANGELOG.md).*

Press L3 at anything janky. Say "check notes" when you jump out.

## Easy checks first
1. **Sharpness**: anti-aliasing is OFF this bout. Is it sharper, and is the flicker or smear gone?
2. **Mushin** (next restart): sword sheathed, left grip on the scabbard, CLICK the left stick.
   - The world slows, a deep buzz, the perfect parry's slowed sound, and 3 s later a light tick.
3. **Mushin cooldown**: push again right away. You get a light buzz and no slow (8 s cooldown).
4. **Crouch button**: press crouch. The view stays at your height and auto-centering keeps working.
5. **VR menu**: no sword in hand, then a prayer clap (both grips and both triggers, hands together at your chest).
   - The guide panel opens.
   - Flick the right stick for tabs.
   - B closes it.
6. **Controller overlay**: keep the game window in front. The thumb rest and menu button are swapped and the rest is turned. Press every part.
7. **Tanto**: crouch for real, grip the short blade at your waist and pull.
   - The blade comes out, the sheath stays on the belt, and your hand stays on the handle.
   - Standing, the same reach takes the katana.

## Bigger tests
8. **Mushin dash strike**: start Mushin, then draw-cut fast facing an enemy 3 to 6 m away. Jin dashes and kills.
9. **Guard cut**: with the sword drawn, swing into a guarding swordsman, then a shieldman. Both take damage.
10. **Standoff**:
    - Start: thumb rest.
    - Kick: click or push up the left stick (the world slows, you stay fast).
    - Strike: draw-cut.
    - Then (next restart) each HARD swing dashes Jin to the next enemy and kills, up to 5; the chain ends 3 s after the last swing.
11. **Tanto assassination**: crouched with the tanto out, put the tip at an unaware enemy's neck.
12. **Cutscene skip**: hold A for 2 s in a cutscene (the ring fills, then 16x speed).
13. **Guard in a real fight**: only holding the blade up blocks. The left grip does nothing.
14. **Intro fight** (new game): more Mongols, the allies fall, no crash.
15. **Horse**:
    - Next to it, press Y yourself, then A. Which one gets you on?
    - Reins probe: ride 20 s, get off, stand 10 s, get on, ride 10 s, get off.
16. **Area crossing** (next restart, HUD fix in): no flicker or brightening, and the name lines up across the quads. Press L3 while the name is up.
17. **Launcher**:
    - Controls page: clip cards.
    - Side bar: the System tree.
    - System page: collapsed.
    - Graphics: "Default".

## Being built now
- Camera rework (eye anchor): the crouch button follows Jin down smoothly, plus helmet/mask/hair research. Toggle back to the old camera: camera_legacy.txt.

## Still open from last night
- Reins drop to the neck: the probe finds where the game ties the rein to Jin's hand.
- True cutscene jump: all three research angles came up empty.
- Unaware enemies are invisible to the mod (standoffs, assassinations).
- Dismemberment not found yet. Resolve found statically (Jin `+0x43A4`, 2026-12-06): confirm it
  in the game (a heal logs `resolve: Jin's Resolve a -> b`), then `infinite_resolve.txt`.
- Native stereo and game depth: researched, not merged. (2026-12-09: both merged; native stereo
  is an early test, off by default, and 0.2 renders with alternate eyes.)
- Head and helmet check (the RC1 note).
