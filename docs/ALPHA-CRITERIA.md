# Alpha criteria

**The open alpha is planned for Friday, 2026-12-04.** It is a small release that will not
be advertised. These are its goals as of 2026-12-01. They replace the list of
2026-11-21, which is in the history of this file.

## In the alpha

| Goal | Status on 2026-12-02 |
|---|---|
| Hands do not go through things | Done: "solid" in the headset |
| Haptic feedback for touches | Done |
| The fingers' bends | Done: they look right in the headset |
| The three problems with surfaces: big rocks and carriages stop hands in empty air, metal ornaments do not stop them, and hands sink a little into flat things | Not started |
| **Combat:** real hits | Working, with stabs, and damage by how hard a swing is and where it hits ("right" in the headset). Jin keeps his pace near enemies. Still to do: shields |
| **Combat:** physical blocks and parries | Working: the real blade makes the game's own blocks, soft parries and perfect parries (approved), with sparks. Still to do: sound, and blocking arrows by swinging at them |
| **Combat:** finishers and counters in 3D | Working in the headset: the game's finisher and its counter after a perfect parry. Still to do: the dash strike after a perfect dodge |
| **Combat:** enemies who guard, on every difficulty | Their weapons and shields stop swings. More enemies attack at once, with archers (`more_attackers.txt`), and more spawn (`more_enemies.txt`): needs more testing |
| **Combat:** the bow, drawn and aimed with the hands | `vr_bow.txt`. The draw works (bouts 17 and 19). The arrows followed the head (bout 19), so the game's arrow launch is now given the hands' line and the game's speed; and the sword's code no longer moves the bow (joint 639) to the scabbard, so the bow should stay in the left hand. Neither tested yet (steps in COMBAT-DESIGN.md). The long bow uses the same buttons, not tested. After bout 20 the grips take the bow (LG, from his back) and the arrows (RG, from his quiver), and the string follows the right hand; not tested yet |
| **Combat:** passive and hostile animals can be attacked | Built, not tried in the headset (`animal_hits.txt`): real cuts and stabs hit deer, boars, bears, wolves, dogs, foxes and other horses, never Jin's own. Still to do: blocking the attacks of bears, wolves and boars, which needs what the game's bites are (RE-NOTES.md "Animals") |
| **Combat:** sword physics, so that the blade does not go through things | Started |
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
