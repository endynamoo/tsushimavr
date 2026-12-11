# First open: show the controls (plan, 2026-12-04)

> **Status (2026-12-10):** ✅ built: the launcher's first-open Controls page and the in-game guide (README: "a first-open guide to the controls").

The owner: "First open should pop up the controls too." Auto update stays the player's choice (off by default, labelled "recommended").

## What exists
- **Launcher:** on the first start, the launcher opens on the Controls page once, before the first Play (`controls_seen` in tsushimavr_launcher.ini, ControlsTable.h `ShowOnStart`). Each control has a clip card, with drawings until the clips are recorded.
- **In game:** the VR menu shows the motion controls guide. Nobody tells a new player it exists. (Since 2026-12-07 the full prayer clap is the hand signs' seal stance; a quick clap let go within 1 s, `hand_signs.txt` `menutap 1`, opens the guide, and since 0.2 the in-game VR menu's Settings page has it too: [VR-MENU.md](VR-MENU.md).)

## The plan
1. **Launcher, first open. DONE (`feat/first-open`, not tested by hand yet).** The Controls page stays the first screen. When it opens by itself, its header has the line "Start here: how to play with your hands. You can open this again from Settings > Controls.", a "Got it" button that leads to the home screen, and a "Don't show again" tick under it (the owner, 2026-12-04). Unticked, the page opens first on every start; ticked, `controls_seen=1` is saved and it never opens first again (Settings > Controls and the home screen's Controls button always work, without the header). Code: `controls::FirstView`, `SeenAfterFirstView`, `kStartLine` in ControlsTable.h; `ShowPage`, `kIdGotIt`, `kIdDontShow` in Launcher.cpp. Tested in `controls_guide_selftest` (both choices over three starts).
2. **Game, first start. DONE (`feat/first-open`, not tested in the headset yet).** While `tsushimavr_state.txt` in the game folder has no `guide_seen=1`, each game start opens the VR menu's guide by itself on the On foot tab once the prologue is behind the player (2026-12-04, the owner: "it should pop up after the whole tutorial"; the mod reads no mission or save state, so the sign is 20 minutes of play in all, added up over starts as `played_s=` in the same file) and after 5 s of continuous play (Jin's eyes, no cutscene, loading or menu camera, standoff or skip ring; the wait starts again after each), as soon as nothing is in the hands. A strip over the panel (its text since the hand signs: "This guide opens by itself once. The launcher's Controls page has it any time.") has a "Don't show again" button (point and pull the trigger). Close, B or a clap closes it: it opens again at the next start. Don't show again closes it and saves `guide_seen=1`: it never opens by itself again. The clap opens it any time (without the strip); a clap before the 5 s counts as this start's opening. The uninstaller removes the file. Details in [VR-MENU.md](VR-MENU.md#the-first-opening).
3. **Recorded clips.** Use the controller-overlay recordings to fill the Controls page's clip cards. `docs/CONTROL-CLIPS.md` lists every clip to record, in one session.
4. **Test.** Fresh install in a fake folder for the launcher: Got it without the tick, restart (it opens first again), then with the tick, restart (home). For the game, see [VR-MENU.md, headset test (the first opening)](VR-MENU.md#headset-test-the-first-opening).

## Order
The auto-update agent finishes first. Then one agent does steps 1 and 2 together, both small. Step 3 needs a recording session with you.
