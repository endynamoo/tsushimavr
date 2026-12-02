# Alpha criteria

**The open alpha is planned for Friday, 2026-12-04.** It is a small release that will not
be advertised. These are its goals as of 2026-12-01. They replace the list of
2026-11-21, which is in the history of this file.

## In the alpha

| Goal | Status on 2026-12-01 |
|---|---|
| Hands do not go through things | Done: "solid" in the headset |
| Haptic feedback for touches | Done |
| The fingers' bends | Done: they look right in the headset |
| The three problems with surfaces: big rocks and carriages stop hands in empty air, metal ornaments do not stop them, and hands sink a little into flat things | Not started |
| **Combat:** real hits | Working. Still to do: shields, damage by how hard a swing is and where it hits, and staying in range of enemies |
| **Combat:** physical blocks and parries | Working, with sparks, a push and a clash in the controllers. Still to do: reactions, slow motion for a perfect parry with the real blade, and sound |
| **Combat:** enemies who guard, on every difficulty | Started, but not tested yet, and not in this repository |
| **Combat:** sword physics, so that the blade does not go through things | Not started |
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
