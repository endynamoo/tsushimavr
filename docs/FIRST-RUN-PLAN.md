# First open: show the controls (plan, 2026-12-04)

The owner: "First open should pop up the controls too." Auto update stays the player's choice (off by default, labelled "recommended").

## What exists
- **Launcher:** on the first start, the launcher opens on the Controls page once, before the first Play (`controls_seen` in tsushimavr_launcher.ini, ControlsTable.h `ShowOnStart`). Each control has a clip card, with drawings until the clips are recorded.
- **In game:** the VR menu (prayer clap) shows the motion controls guide. Nobody tells a new player it exists.

## The plan
1. **Launcher, first open.** Keep the Controls page as the first screen. Add a one-line header on that first view only: "Start here: how to play with your hands. You can open this again from Settings > Controls." Then a "Got it" button that leads to the home screen. Small change; done in the same agent pass as auto update, or right after it.
2. **Game, first start.** The first time the mod reaches play (no `guide_seen=1` in the mod's own state file), it opens the VR menu's guide by itself on the On foot tab, with one extra line at the top: "Prayer clap at your chest (both grips and triggers) opens this guide any time." Point and pull the trigger, B, or a clap closes it. After that it never opens by itself. A `guide_seen` flag is saved in the game folder; the uninstaller removes it.
3. **Recorded clips.** Use the controller-overlay recordings to fill the Controls page's clip cards. `docs/CONTROL-CLIPS.md` lists every clip to record, in one session.
4. **Test.** Fresh install in a fake folder for the launcher. For the game, delete the `guide_seen` flag and start: the guide opens once, and never again.

## Order
The auto-update agent finishes first. Then one agent does steps 1 and 2 together, both small. Step 3 needs a recording session with you.
