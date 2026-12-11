# Genkō: Fallen Tsushima: pre-beta (draft)

*Draft for the pre-beta release on 2026-12-11. Not final: the items marked "in progress" may change before it ships.*

## Who it's for

This is a pre-beta. It is for players who want to try the newest features early and tell us what breaks.
You need Ghost of Tsushima: Director's Cut on PC, an OpenXR headset with motion controllers, and a GPU that can
render the game twice. If you want a polished, finished game, wait for the beta.

If you want to play the original Ghost of Tsushima in VR, use GoTVR instead. This project is a different mod: a
total conversion built on the Legends content.

## What's new since the Onryō update (v0.2.36)

These are being worked on for this release:

- **The spawner crash fix** (in progress). When it lands, the extra enemies near camps and groups come back.
- **Perfect parries counted by the game** (in progress). A parry the mod sees as perfect should count as perfect in the
  game too, not as a plain block.
- **The stuck "New Ghost Weapon" card** (in progress). The notice should no longer stay on screen.

Everything from the Onryō update is in this build too: Onryō's Leap, running by swinging your arms, Ikken Nitō
(both blades in one fist), the lethal tanto, Kage-Kubi and more. The full list is in the
[changelog](../../CHANGELOG.md).

## What to test

1. **Swing your arms to run.** Walk, run and sprint by how fast you swing. Does it feel right?
2. **Try every weapon style.** Katana, tanto, both blades in one fist, sword and fist, bare hands, enemy swords.
3. **Try the skills.** Mushin, Chi-Homura, Iai Flash, Kage-Kubi and Onryō's Leap. Should any of them be stronger?
4. **Perfect parries.** Do they feel fair? Do they count as perfect in the game?
5. **New items.** Does the "New Ghost Weapon" card ever get stuck?
6. **Long sessions.** Play for a while, load saves, fast travel. Tell us if the game crashes or the view goes wrong.

## What's experimental

Experimental features may change a lot or be turned off. Most of them can be switched off in the launcher or in
their settings file. Among them:

- Onryō's Leap (the big jump and the double jump)
- Kage-Kubi, Iai Flash and Chi-Homura's black and red fire
- Perfect parries and dodges made easier
- Enemies rushing in to save their friend
- Force pull for every weapon, and weapons stopping at walls and rocks
- Blade cleaning by flick, wipe and arm wipe
- Dismemberment, blood and gashes
- Loot drops, the Oni groups and the spawn system
- Free reins and riding by the reins

## Known issues

- **The extra-enemies spawner is off.** Enemy groups are smaller for now, and enemy difficulty is lower. It comes back
  once the crash is fixed.
- **Frame generation is broken in VR.** Leave it off in the game's graphics settings. If you turned it on, set it back
  to Off before you play.
- **Perfect parries are in progress.** Some parries the mod sees as perfect still count as a plain block.
- **The "New Ghost Weapon" card is in progress.** It can get stuck on screen.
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
