# Alpha criteria

**The open alpha is planned for Friday, 2026-12-04.** It is a small release that will not
be advertised. These are its goals as of 2026-12-01, with the additions of 2026-12-02, updated after the combat update (PR #19). They replace the list of
2026-11-21, which is in the history of this file.

## In the alpha

| Goal | Status on the night of 2026-12-02 |
|---|---|
| Hands do not go through things | Done: "solid" in the headset |
| Haptic feedback for touches | Done |
| The fingers' bends | Done: they look right in the headset |
| The three problems with surfaces: big rocks and carriages stop hands in empty air, metal ornaments do not stop them, and hands sink a little into flat things | Not started |
| **Combat:** real hits | Working, with stabs, and damage by how hard a swing is and where it hits ("right" in the headset). Jin keeps his pace near enemies. Still to do: shields |
| **Combat:** physical blocks and parries | Working: the real blade makes the game's own blocks, soft parries and perfect parries (approved), with sparks. Still to do: sound, and blocking arrows by swinging at them |
| **Combat:** finishers and counters in 3D | Working in the headset: the game's finisher and its counter after a perfect parry. Still to do: the dash strike after a perfect dodge |
| **Combat:** enemies who guard, on every difficulty | In progress, outstanding for the alpha. Enemies guard and parry the game's own attacks, but real swings always land. `fake_attack.txt` (experiment) makes a real swing look like Jin's attack: enemies react to it as to X, but do not block yet; the next build plans the attack with X's own input reasons (bouts 55 to 63). More enemies attack at once (`more_attackers.txt`) and more spawn (`more_enemies.txt`): on in the tested settings |
| **Combat:** the bow, drawn and aimed with the hands | In progress, outstanding for the alpha (`vr_bow.txt`, on in the tested settings): the grips take the bow and the arrows, the string follows the hand, letting go shoots along the index knuckles, and arrows are not used up (`infinite_arrows.txt`). Not yet right in the headset |
| **Combat:** gadgets (kunai, bombs, healing) | In progress, outstanding for the alpha (`torso_gadgets.txt`): the healing gourd and a kunai are taken from Jin's body with the grips. Bombs and the rest are not done |
| **Combat:** passive and hostile animals can be attacked | Done (`animal_hits.txt`): real cuts and stabs hit deer, boars, bears, wolves, dogs, foxes and other horses. Still to do: blocking the attacks of bears, wolves and boars. Fighting other people (NPCs) is planned |
| **Combat:** blocking arrows by swinging at them | Built (`arrow_deflect.txt`): a swat with the tip at 9 m/s deflects, 15 m/s perfectly |
| Standoffs | Built, not tried in the headset yet (`standoffs.txt`, on in the tested settings): the thumb push on the held scabbard starts it, it stays in Jin's eyes, the right hand still on the hilt holds Y, the controllers buzz on the attack, and a real fast draw-cut strikes (docs/STANDOFF-STATUS.md) |
| Jin's head in his shadow (hiding it removes it from the shadow) | Not started |
| Smoother riding | Done in the headset: the left stick alone steers, the view follows the head, turning "just right", a horse call |
| **Combat:** sword physics, so that the blade does not go through things | Working: the drawn katana stops at solid things (`physical_sword.txt`), with sparks |
| VR interactions | Not started |
| Cutscenes | Scripted cameras are on a virtual screen. The goal is to see them as Jin |
| The intro mission can be finished, and the open world can be played | Not tested for this yet |

## For the release

- A zip with the tested settings on. Whether there is also an installer will be decided on
  Friday.
- Steps for players in the README. The mod needs an ASI loader, ViGEmBus and the Visual
  C++ runtime.
- On versions of the game that are not supported, everything has to stay off. Done on
  `feat/launcher`: the mod then does nothing, as in flat mode. Not tested on another
  version, as only the supported one is installed.
- A test in a clean game folder, without old settings from development.

## In the beta

Polish for the hands, such as for the elbows.
