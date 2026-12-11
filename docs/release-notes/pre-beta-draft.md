# Genkō: Fallen Tsushima: the Shura update (修羅), pre-beta v0.3.x

*Release notes for the pre-beta, 2026-12-11. The exact version number is set when the release is published.*

## Who it's for

This is a pre-beta. It is for players who want to try the newest features early and tell us what breaks.
You need Ghost of Tsushima: Director's Cut on PC, an OpenXR headset with motion controllers, and a GPU that can
render the game twice. If you want a polished, finished game, wait for the beta (Friday 2026-12-18).

If you want to play the original Ghost of Tsushima in VR, use GoTVR instead. This project is a different mod: a
total conversion built on the Legends content.

## What's new since the Onryō update (v0.2.36)

Items marked ✅ were confirmed in the headset on 2026-12-11. Items marked 🧪 are experimental: new, not fully
tested, and they may change.

### Fixes

- ✅ **The spawner crash is fixed at its root.** The extra-enemies spawner ran in the headset with no sign of the old
  crash.
- **A crash at Jin's death** is guarded against: the game no longer cleans up an enemy group twice.
- ✅ **Perfect parries count in the game.** A parry the mod sees as perfect is now the game's own perfect parry, not a
  plain block.
- ✅ **The stuck "New Ghost Weapon" card is gone.** It is now switched off where the game makes it, so it never shows
  up.

### New and experimental

- 🧪 **Decapitations.** A hard killing cut across an enemy's neck takes his head off. Brutes, bosses and duelists keep
  theirs. Mushin's strikes and Kage-Kubi's kills go through the same path.
- 🧪 **Hit reactions.** A punch to an enemy's head snaps it back with the blow, then it springs back. Off by default in
  this build (`hit_react.txt`).
- 🧪 **More weapon types known.** The mod now reads the game's full list of 80 weapon types, so enemies' daggers,
  fire lances and torches are recognised. This is groundwork for spears, heavy weapons and shields; what Jin can pick
  up is unchanged.
- 🧪 **The Legends spawn-in effect.** When the spirit spawns, the mod tries to play the Legends mode's own spawn-in
  effect (`spirit.txt`: `spawn_fx legends`, `smoke` or `off`). Not yet seen in the headset.
- 🧪 **Mesh slicing probe.** Groundwork for cutting enemies along the blade. It only writes a log (`slice.txt`) and
  changes nothing on screen. Off unless you add the file.

### Picture and frame rate

- **Frame rate cap:** the game runs at up to twice the headset's refresh rate, which is what alternate eye rendering
  needs. It is never lowered below that.
- **FSR native anti-aliasing:** a new picture option, the game's FSR used as anti-aliasing at full resolution with no
  upscaling (good on a Radeon RX 9000).

Everything from the Onryō update is in this build too: Onryō's Leap, running by swinging your arms, Ikken Nitō
(both blades in one fist), the lethal tanto, Kage-Kubi and more. The full list is in the
[changelog](../../CHANGELOG.md).

## What to test

1. **Perfect parries.** Do they feel fair now that they count in the game? Too easy or too hard?
2. **Bigger fights.** Watch for crashes around camps and large groups, and when Jin dies.
3. **Iai Flash.** It works, but triggers too rarely; a fix is in progress. Tell us when it fails.
4. **Decapitations.** Do neck cuts take heads off when you expect them to?
5. **Swing your arms to run,** and try every weapon style and skill.
6. **Long sessions.** Play for a while, load saves, fast travel. Tell us if the game crashes or the view goes wrong.

## Known issues

- **Item pop-ups in the intro you can't see.** The game still hands out items during the opening, and their pop-ups
  show on the flat screen but not in the headset. If the game seems to pause or wait for you, just keep pressing A
  until it carries on. Blocking those items at the source is being worked on.
- **Frame generation is broken in VR.** Leave it off in the game's graphics settings. If you turned it on, set it back
  to Off before you play.
- **The small item banner is off** in this build.
- **Game menus** sometimes need A held or B pressed to leave.
- **Stuck on the shore** after a new game (no walking, no sword): restart the game.
- **The two eyes are one game frame apart** (alternate eye rendering). Native stereo is still being worked on.

More are listed under Known issues in the README.

## Install or update

**Back up your save first.** The mod changes the game's progress. Copy your save folder
(`Documents\Ghost of Tsushima DIRECTOR'S CUT\`, or under `OneDrive\Documents`) somewhere safe, and use a fresh
save slot for the mod.

**New install:**

1. Download the launcher (`TsushimaVR.exe`) and the zip from the release page.
2. Run the launcher. It checks the game's version, the gamepad driver (ViGEmBus) and your OpenXR runtime.
3. Follow the install steps on the release page ([installing](../INSTALL.md)).
4. Press Play in the launcher to start the game in VR.

**Already installed:** open the launcher and use **Settings → Help → Check updates**, or tick
**Auto update (recommended)** on the home screen. Your settings and saves carry over.

**Found a bug?** [Open an issue](https://github.com/endynamoo/tsushimavr/issues/new) with the launcher's report,
what you were doing and what happened.
