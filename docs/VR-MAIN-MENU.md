# The VR main menu: a Legends-style space instead of the black boot (research and design, 2026-12-09)

> **Status (2026-12-10):** ✅ built and confirmed in the headset (README: the red, Legends-style realm and its panel). The "research and design only" note below is from before the build.

Branch `research/vr-main-menu`, from `test/rolling-24` (df1315f). **Research and design only:
no code changed.** Target: the beta, Fri 2026-12-18.

The owner (2026-12-09): "When the game starts and does the seamless loading, the first time,
create a Bonelab-style main menu, in the Legends Story Mode loading space ... you move your arm
and have a laser pointer, and you click New / Load, with a checkbox 'Auto load' so people can
commit to the seamless boot or not, and it's more apparent." Additions the same day: in that
space the player is **a Legends Samurai, not Jin** (the armour with many swords, default katana
and tanto); **training dummies** to practise on with the real hits; and **"Start fresh"**, a
new blank mod save in its own folder (`TsushimaVR Save`) that skips the intro mission and puts
the player in the open world.

Tags: **[public]** cited web source; **[static]** read from the player's own install
(GhostOfTsushima.exe v1053.9.1110.1020, the unpacked package copies in `C:\Apps\_tools`, the
`movies` folder), read only; **[live]** seen in a game log; **[guess]** inferred. Clean room:
facts and ideas only from other games (Bonelab). No code, assets or decompiles. No game data is
in this repo. The contact sheet of the storyteller movie described below was made in a scratch
folder and is not committed.

## Short answer

- **The "in-between space" is Legends' spirit realm**, as the mode draws it around its menus and
  story missions. In the data it shows in three places:
  - **Legends' lobby**, the mission `m_lm_menu` with its camera "Multiplayer Menu" on the main
    island `tsu`.
  - **The storyteller's intro movie** `v_lm_storyteller_intro_ps5.webm`.
  - **The red Oni load screen** `legendsmode_oni_loadscreen`.

  The look: black space, a red ground of drifting paper and ink scraps, a pillar of red light,
  Iyo's mask huge in the sky, and Gyozen's tale told over ink-on-paper drawings. Public sources
  call the space "the Legends lobby": Gyozen is "the author and gatekeeper of the stories".
- **Can we load it?** Not safely for the beta. The lobby is the whole island plus Legends' menu
  mission, entered through the Legends online session, which needs PSN on PC. The mod's
  `title_scene.txt legends` switch (warp the title to `tsu` with `m_lm_menu`) exists but has
  never been run, and its probe has not yet logged a Legends warp.
- **What we build for the beta:**
  - **The realm drawn by the mod:** our own shader and particles in the Legends style, with no
    game files. It shows from the first headset frame, where the seamless boot shows black.
  - **A menu panel** on a quad layer, built from `DebugPanelLayer`'s CPU text renderer and
    swapchain.
  - **A laser from either hand.** The VR menu already has the aim-pose ray, trigger click and
    haptics.
  - **What the buttons call.** The buttons call the game's own load queue: Continue, Load and
    New, the same calls the seamless boot already makes live.
  - **Auto load** is stored in the mod's own `tsushimavr_state.txt`.
- **The Samurai body, dummies and Start fresh** need a real world behind the menu, not the
  title. The plan is a **practice yard**: a mod-owned save loaded behind the realm and lit in
  the Legends red the mod already writes. All three are riskier, so they come as phases 2 and 3
  after the beta's core. Each has a fallback.

## 1. The Legends "in-between space"

### 1.1 Public facts

- Talking to Gyozen in the campaign, or picking Legends from the menus, opens "the Ghost of
  Tsushima: Legends lobby"; Gyozen is "the author and gatekeeper of the stories"
  [public: blog.playstation.com/2020/10/05/ghost-of-tsushima-legends-and-new-game-out-october-16/,
  en.wikipedia.org/wiki/Ghost_of_Tsushima].
- In missions "you'll hear him speaking as a narrator", telling the invasion as a supernatural tale
  [public: gameinformer.com/2020/10/16/ghost-of-tsushima-legends-puts-more-fantasy-and-more-creative-control-in-the-hands-of].
- Story missions are for 2 players, Survival for 4 over 15 waves; the raid "The Tale of Iyo" is
  three chapters for 4 [public: playstation.com/en-ca/games/ghost-of-tsushima/legends/]. Reviews
  count 9 story missions of 3 short chapters each [public, a search summary only:
  gamegrin.com Legends review].
- The art direction: Iyo's concept art became "a visual touchstone for everything in Legends",
  the story missions, the raid's world and the title art included
  [public: blog.playstation.com/2022/03/18/ghost-of-tsushima-legends-finding-the-fun-in-multiplayer/].
- On PC, Legends needs online play and a PSN account; the campaign does not
  [public: gameinformer.com/news/2024/05/06/psn-account-required-for-ghost-of-tsushimas-multiplayer-mode-on-pc-but-not-single].
  Solo play is possible, but still online [public: gamepressure.com/ghost-of-tsushima/can-you-play-solo/z411459].
- **Not found in public sources:** a walkable space between chapters, a page describing the
  lobby's look, or any internal level name. The fan wikis refused automated reading.

### 1.2 In the data [static]

- **The lobby is a mission, not a level.** Legends' menu is world `tsu` (the story's island)
  with the mission path {`m_lm_menu`, `t_menu`} and flags `0x6622011`, built by `+0x864B30`
  (MAIN-MENU.md, "How Legends gets its red background"). `m_lm_menu.sprig.xpps` (588 KB)
  names one camera, "Camera Placer Editor: Multiplayer Menu". Its other strings are hashed or
  compressed.
- **The 34 Legends missions** (`m_lm_*`, in `gapack_misc_m`) are 4p_survival_01..06,
  teamfight_01..04, trials_* (8: village, ridge, overlook, obelisk, fortress_front,
  fortress_mid, boss, blood_ritual), raid_a_01..03, menu, training, and the mechanics
  missions (soul_link, tengu, hwacha, shieldman, spirit_arrow, invisible_enemies, boats,
  radial_boon, hero_attunement). No package is named for the 2-player stories. Their card art
  is `background_art_legends_2player_*` (13: *Blinded by Grief*, *Caravan of Thieves*,
  *Crow Demons of Otsuna*, *Fiery Oni*, *Kami of Kubara*, *Lights of Mt. Sago*, *Spirits
  Enslaved*, *Stranded Spirits*, *Tokushu Mission*, *Toshitsune's Curse*, *Twin Hearts*,
  *Veil Between Realms*, *Waters of Wokou*). The chapter icons are
  `icon_legends_chapter_*`. [guess, medium] The stories run on the `tsu` and `iki` maps,
  dressed by the trials and mechanics packages. The raid has its own world, `raid_a`.
- **The look, from the player's own movie** `movies/cutscene/v_lm_storyteller_intro_ps5.webm`
  (87 s, 1920x1080 VP9). `m_lm_training` names it, so it plays with Legends' tutorial. The
  first half is the realm:
  - a black void over a red ground of torn paper and ink scraps drifting up;
  - the four classes standing before a column of red light with embers;
  - a red cave or vault of ink strokes, and Iyo's mask huge in the dark sky;
  - the "Legends" logo.

  The second half is Gyozen's tale: ink-brush drawings of Oni and samurai on aged paper, lit
  orange.
- **The load screen:** `legendsmode_oni_loadscreen_1920x1080` (in `gapack_bitmaps_l`).
- **The masks:** `hero_oni_mask_01..05` and `heroine_oni_mask_01..05` (meshes), Iyo's gate mask
  `custom_mask_iyo_gate_a*` (textures).

### 1.3 Can it be used?

| Way | What it needs | Verdict |
|---|---|---|
| (a) Warp to the real lobby: `tsu` with {`m_lm_menu`, `t_menu`} (`title_scene.txt legends`) | The whole island to load. Legends' menu script and camera, which expect the Legends session (PSN, online). The Ghost title's script is gone, so the game's title rows go too (we wouldn't need them). | Not for the beta. Built, never run. First run the `probe`, then `legends`, flat, with a throwaway save (MAIN-MENU.md, "What the owner should run"). If the island loads with its red realm and no session errors, it becomes the post-beta backdrop. Risk: the session state 5 or a "Legends mode unavailable ... boot to title" bounce. |
| (b) Play the storyteller movie behind the menu | The game's movie player (`PlayMovieDuringWarp` is a warp state), or our own VP9 decoder | Not for the beta. A flat 16:9 movie on a screen is not a space. Later, maybe as a curved "tale" screen. |
| (c) **Draw the realm ourselves** in that style | A shader and particles of our own (no game files, so no unshippable dependency) | **Beta.** It shows from the first headset frame, works with no world loaded, and we control it fully. |
| (d) The real island behind the realm (the practice yard, section 4) | A mod-owned save, and the Legends red already written into the game's grading (LEGENDS-WORLD.md) | Phase 2. It gives the body, the dummies and the real hits. |

## 2. Bonelab's menu: ideas only [public]

- **The menu is a place you arrive in.** Each launch goes from a loading screen to the "Void"
  level with the logos (the main menu), then to the hub and the chosen level
  [public: steamcommunity.com/app/1592190/discussions/0/3472864793316383617/]. Void G114 is
  also a story place: a giant hand carries the player there, and after the credits the player
  is dropped back at the menu [public: en.wikipedia.org/wiki/Bonelab]. **Idea:** our realm is a
  place too. The player stands in it with a body and hands, and the panel floats in it.
- **The menu grows with play:** once the hub is reached it "becomes a permanent option in the
  main menu" [public: uploadvr.com/bonelab-review/]. A developer setting adds a level-select
  button [public: the Steam thread above]. **Idea:** "Practice yard" appears once it exists, and
  "Auto load" is the player's own shortcut past the menu.
- **In play, menus are on the body:** a radial menu on B, and the avatar "body log" on the arm
  [public: gamingtrend.com Bonelab review; en.wikipedia.org/wiki/Bonelab]. **Idea:** the VR
  menu (hand signs) stays the in-play menu. The main menu is only the boot's space.
- **Pointing and comfort** [public: developers.meta.com/horizon/design/raycasting_bp/,
  .../hands-ui-best-practices/, .../display/]:
  - trigger to select, with visual, sound and haptic confirmation of every hover and click;
  - a visible ray and cursor; no snapping on flat UI;
  - ray UI at 0.8 to 3 m (avoid the 0.5 to 0.8 m "reach for it" zone); about 1 m for long
    reading, a little below the eyes;
  - targets at least 2.5 to 3 degrees, 12 mm or more apart; often-used buttons in the lower
    half; the panel level and facing the player.

  Large panels may curve [public: docs.ultraleap.com/xr-guidelines/Components/ui-panels.html].
- Bonelab's menu layout, its pointer and its save slots were **not found** in a public source.
  No layout is copied.

## 3. Our design

### 3.1 The flow

```
launcher Play ──> headset: THE REALM (was: black) ──┬── Auto load ON  ──> seamless load of the newest save
                                                      │   (the panel stays up, a spinner by the box; B cancels)
                                                      └── Auto load OFF (or no save, or first launch)
                                                              ──> THE MENU PANEL in the realm
                                                                  Continue | Load | New game | Start fresh* | Practice yard* | Settings | Quit
                                                                  [x] Auto load  (next time, skip this menu)
```
(* phases 2 and 3)

- **First launch** (no `menu_auto_load=` key): the menu shows, Auto load unticked. Seamless
  boot no longer makes a silent choice for a new player.
- **Auto load ticked:** each later launch seamless-loads the newest save, as `seamless_boot.txt`
  does today, but in the realm instead of black. The panel stays up the whole time (the owner,
  2026-12-11) with only its Auto load box lit, a spinning circle at the box's right end and a
  line under it ("Auto load: Autosave ... in a moment. B cancels.", then "loading ...", then
  "Arriving..."); it flows into the realm's hold through the load (the smooth loading) and goes
  when the game fades in. VrMainMenu.h `AutoRun` is the state machine, tested offline:
  - **B before the game's load is taken** (the title is still coming up, about the first 12 s):
    the boot refuses the load (SeamlessBoot.h `CancelForMenu`, under the boot's lock, so it
    cannot race the load being taken) and the full menu is there with "Auto load cancelled".
  - **B after the game's load began:** "Cancelling: restarting to the menu" for 1.5 s, then
    `menu_once=1` goes into `tsushimavr_state.txt`, `TsushimaVR.exe --restart-game <pid>` is
    started, and the game process ends at once (TerminateProcess: nothing is written on the
    way out, no save, no options; the game's own WM_CLOSE is not waited for in the middle of a
    load; marked as an exit, not a crash). The launcher waits for that GhostOfTsushima.exe to
    end (30 s at most, else it starts nothing), waits 2.5 s for Steam, and starts the game
    through Steam as Play does. The next start reads `menu_once=1`, drops it and shows the
    menu once; the Auto load box is unchanged. One restart a launch: a second B does nothing.
    If any step fails (the state file, no launcher), nothing closes and the load goes on.
  - **B as Jin arrives** (his image in, the fade due): nothing.
  - **Unticking the box** before the game's load cancels like B and stores the choice;
    once the load runs it only stores it ("Auto load is off from the next start").
  - Each step is logged as `vr main menu: auto load: ...`. Holding B (0.5 s) to open the menu
    is only the fallback when the panel could not be made.
- **Unticked:** the menu returns.
- **No save:** Continue and Load are greyed, and New game is lit.

### 3.2 The realm (the backdrop) [design]

- **Drawn by the mod into each eye's image**, the way the vignette and the title grade are
  drawn (a full-screen pass with the eye's ray directions), while the menu owns the view:
  - a sky from black to a deep red with a faint ink haze;
  - a dark ground plane fading red toward a horizon at about 40 m;
  - a pillar of red light about 25 m ahead (additive, with embers);
  - paper and ink flakes drifting up around the player, using the spark particles' code
    (`render/Sparks.cpp`, `SparkMath.h`) recoloured and slowed.

  Pure-function maths with a selftest against the CPU (the TitleGrade pattern). No textures
  are needed: the flakes are shader shapes.
- **No mask from the game:** Iyo's mask is game art and we ship no game-derived files. A
  stylised mask of our own (a few shader strokes in the sky) can come later.
- **It replaces the seamless black quad.** The quad exists to hide the title and the loads.
  The realm does the same, drawn opaque. HeadTracking.cpp's black-quad stage becomes "realm or
  black" (black stays as the safe-mode and pipeline-failure fallback: `no_menu_realm_pipeline.txt`,
  named in the progress file like the other overlays).
- **Grounded:** the floor sits at the player's real floor (the stage space). Head tracking is
  6DoF with no game camera, so standing in it is comfortable.

### 3.2.1 The 3D lobby, first pass (2026-12-18; seen in the headset, superseded by 3.2.2)

The owner, 2026-12-18: "Increase the fidelty of the vr main menu lobby, make 2d Assests 3d".
The realm's flat pieces get real geometry, drawn after the realm's backdrop into the same
projection layer with a depth buffer and MSAA (`render/MenuLobby.h`, `shaders/menu_lobby.hlsl`,
`xr/MenuRealmLayer.cpp`). Every vertex is the mod's own, made in C++ from a few numbers and
fixed hashes (no game files, no Blender needed to build).

| Piece | Before (2D) | Now (3D) |
| --- | --- | --- |
| Ground | a flat shaded plane at the floor, paper spots painted on it | a stone dais under the player (its top at the real floor, the ground 18 cm lower) with an ink ensō; 36 rocks; a plinth and a circle of standing stones round the pillar; 12 glossy ink pools that mirror the pillar; 48 paper sheets lying about (the painted spots stay on the plane) |
| Flakes | three rings of flat spots on cylinders in the shader | instanced curled paper and ink scraps (16 triangles each) tumbling up round the player; paper lit through when the pillar is behind it; some dyed red |
| Pillar | a glow by the ray's distance to its line | three nested cylinders of light (core, red, veil) with bands rising, soft edges, and its glow on the ground; the shader's halo stays, its core at 35% |
| Embers | none | small glowing shards rising round the pillar and drifting round the player |
| Mask | none (3.2 left it for later) | an original onryō face in relief, about 30 m tall, 95 m ahead and 62 m up (about 26 to 40 degrees over the eyes, above the torii), looking down: ivory, a scowling brow, empty eyes that glow, red ink tears, a glowing crack, two horns |
| Panel | a quad layer (its text) | the same quad, framed by a torii in the realm: red posts from the floor, a black lacquered frame with a gold bead, the tie beam, an upturned lintel; the lasers' hits light the frame where they land |

- **Light:** one light, the pillar (a red line light; its reflection in the ink and the lacquer is
  the reflected ray's nearest approach to its line), a cold rim from above the pillar's side, a
  faint red hemisphere; the realm's haze over distance, toward its own sky colour.
- **Budget:** about 15k triangles an eye at density 1 (32k at the most, held by the selftest),
  6 draws an eye, one 1.3 MB vertex buffer. The layer is 80% of the eye's size with the lobby
  (60% flat), MSAA 4x resolved into it (2x since 3.2.2). The log gives the counts once (`menu lobby: ready`) and
  the GPU time once, 240 frames in (`menu lobby: GPU time`).
- **Switch:** words in `main_menu.txt`: `lobby 3d|flat` (3d with no line), `lobby_density 0..3`
  (the scraps and embers; 1), `lobby_msaa 1|2|4|8` (4; 2 since 3.2.2). Its pipeline is `menu_lobby` in the
  progress file: `no_menu_lobby_pipeline.txt` and safe mode draw the realm flat, as before.
- **Not done:** the panel's text stays on its quad (the compositor draws quads over the
  projection layer, so a glow at the laser's hit would be hidden under the panel: the hit
  lights the frame instead); the flakes do not yet speed toward the pillar after a pick.

### 3.2.2 The art pass, and made cheap (2026-12-18, NOT yet seen in the headset)

The owner, after the first pass in the headset: "The lobby ran but needs work still but you are
headed in the right direction it just needs actual pass and polish"; and while it was made:
"Optimize the scene as well if we can fake and bake let's do that. No reason to tax anyones
system on this." Same files (`render/MenuLobby.h`, `shaders/menu_lobby.hlsl`,
`xr/MenuRealmLayer.cpp`), plus the modelled props (`tools/lobby_assets/lobby_assets.py` writes
`render/MenuLobbyAssets.h`) and a preview tool (`tools/lobby_preview`: the very mesh and shader
drawn on the software device into PNGs).

**Composition** (from the dais, eyes 1.65 m up):

- **Ahead:** the panel in its torii; over the lintel (25.6 degrees up) the mask (27 to 48
  degrees up, 11 degrees each side), before a red eclipse (a ring 15.5 degrees in radius). Nothing
  crosses the mask's face.
- **Right, 38 degrees:** the pillar of light, 28 m away (it stood straight ahead, across the
  mask), stepping stones and two pairs of lit stone lanterns leading to its plinth and its ring
  of standing stones.
- **Left, 38 degrees:** six torii in a row going off into the haze, each a little larger, a
  pair of lanterns before the first.
- **All round:** boulders, ink pools, written sheets, low swells far out, two ridges at the
  horizon (the nearer one darker).
- Nothing bright is behind the panel: no lantern within 22 degrees of ahead (a selftest).

**Colour and value:** black overhead; a deep red glow only low over the horizon, with slow mist
in it; bright accents: the pillar's white-hot core, the eclipse's rim, the lanterns' amber, the
mask's ivory, a cold blue rim on the edges turned from the light. The haze takes far things
into the sky's own colour.

| Piece | First pass | Now |
| --- | --- | --- |
| Sky | the realm's full-screen pass | a dome (the realm's pass is not drawn with the lobby); the eclipse and the pillar's halo are meshes added to the image |
| Mask | brown clay: lit red, flat, the pillar across it, a zigzag crack | ivory under its own whiter light from one side and below (a lit side, a dark one with the cold rim); heavier brow, deeper eyes, a nose, creases, a grimace with teeth and fangs, ridged horns; its hollows darkened; the crack a sharp glowing seam with a branch (signed distances at the vertices: sharp at any distance) |
| Torii round the panel | boxes | round posts on stone feet with black sleeves and caps, gold corners on the frame, wedges, a gold tablet, two swept lintels, a shimenawa rope (three twisted strands) with tassels and shide; the menu's own pale glow lights its near side |
| Ground | a flat shaded plane, faceted rocks | earth (dark, red patches, wet places that mirror the pillar), a two-step dais with the ensō, stepping stones, smooth weathered boulders and standing stones, six lit lanterns, the gates, ink pools; every standing thing throws a soft shadow away from the pillar |
| Paper | speckle | sheets with brush writing and red seals (strokes of mesh), strips among them |
| Motion | scraps rising | scraps in gusts, swaying, their tumbling speeding up and slowing; lanterns flicker; the pillar's bands in two rhythms; the light breathes slowly (5%, 11 s) |

**Made cheap** (what "fake and bake" came to):

- **The light is worked out once a vertex** (the shader's `VSMain`): the pillar's line light and
  the shadows, the six lanterns, the sky's glow, the rim, the menu's glow, what glossy things
  mirror, the lasers' lights on the frame, the haze, the sky's colours, a glow's soft edge. A
  pixel takes that colour and adds a grain (stone, earth), the mask's seam and a cylinder of
  light's bands: no light, no texture, no trigonometry but the bands' two sines. The meshes are
  fine where the light changes (the ground 40 cm apart out past the lanterns).
- **Baked into the mesh:** the props' ambient occlusion (rays in Blender, into each vertex);
  the mask's hollows; the shadows (strips of the ground's own surface, darker); the writing.
- **Faked:** the eclipse, the halos and the pillar are flat or hollow meshes added to the
  image; the scraps and embers are two instanced meshes placed by the vertex shader.
- **Five draws an eye** (the static scene: ground, mask and sky in one; the torii; the scraps;
  the glowing pieces; the embers), MSAA 2x by default (`lobby_msaa`), no full-screen pass.
- **Numbers:** about 137k triangles an eye at density 1 (165k the selftest's budget at the
  most), one 23 MB vertex buffer. On this PC's graphics card, with the game running beside it
  (so only as a comparison between versions, each one eye's size in the headset, 2150x2304,
  times two): the art pass lit a pixel 1.40 ms; lit a vertex, the writing as mesh 0.62 ms; a
  pixel shader that only returns a colour (the floor for this many pixels) 0.44 ms. The first
  pass logged 0.56 ms in the headset. The headset's own number is the log's
  `menu lobby: GPU time` line, 240 frames in.
- **Not measured:** the headset. **Not done:** the scraps still do not speed toward the pillar
  after a pick; every flying scrap has the same signs (turned and mirrored).

### 3.2.3 Surface relief, and the cost measured (2026-12-18, the orchestrator after the art pass)

The owner, on the art pass's previews: "The textures looks flat and need detail noise", then "like
a fancy bump map". The pixel shader's fine noise is now two octaves (the second turned 37 degrees
and doubled, so value noise's square cells no longer show), read a second time a step along: the
difference shades it as relief (an emboss), so stone, earth, lacquer, ivory and paper look raised
and pitted rather than painted. Pits are softer (no hard cut of the noise's cells). Three more
value-noise reads a pixel, only where a material has a grain.

Measured with `tools/lobby_preview` (`--hw --bench 60`) on the owner's PC at one eye's headset size
(2150x2304), MSAA 2x: **0.541 ms an eye, 1.082 ms for both** (137,125 triangles an eye in 5 draws,
375,189 vertices, 23.4 MB). The first pass logged 0.56 ms for both eyes with 14,472 triangles at
MSAA 4x. If a slower card needs it: `lobby_msaa 1`, `lobby_density 0`, or a coarser ground mesh
(91,340 of the triangles; its light is worked out per vertex) are the levers.

The props' script moved from `tools/blender/` (git-ignored since the repo housekeeping, PR #7: one
computer's local scripts) to `tools/lobby_assets/lobby_assets.py`, tracked; run again with Blender
5.3.1 it writes `src/render/MenuLobbyAssets.h` byte for byte as shipped (checked).

**Tessellated stone tops** (the owner: "generative mesh manipulation to make it tesselated and then
baked in, like a fancy bump map"): the stepping stones', the dais' and the plinth's flat tops are
now rings of vertices raised and sunk by a fixed three-octave noise (`MenuLobby.h ReliefTop`,
`StoneRelief`): stepping stones 1.2 cm, the plinth 0.8 cm, the dais 2 mm (it is the real floor),
each vertex's normal from that surface and its colour darker in the hollows, so the per-vertex
light shades the relief. The relief fades to nothing at each outline (the chamfers still meet).
Detail by distance: stones within 10 m 3 rings and their edges split, to 20 m 2 rings, beyond a
fan. The pillar's glow disc was lifted over the plinth's relief. Budget: 164,673 of 165,000
triangles at the most density; bench 1.086 ms for both eyes (no change). A normal-map bake onto
low-poly copies would need textures and light worked out a pixel (the lobby has neither); the
big lever left is the ground (95,240 triangles, dense only for its per-vertex light): its light
baked into a small lightmap would cut it to a few hundred.

**The ground's light stays per vertex** (measured): the earth at a quarter of its density benched
1.07 ms against 1.09 (its geometry costs ~0.03 ms; the lobby is pixel-bound: MSAA 1x 1.00 ms, 4x
1.20 ms, the layer at 80% 0.76 ms). The owner: "It's good where it is."

### 3.2.4 The realm's atmosphere (2026-12-18)

The owner: "add shaders to the lobby that give it more of a realm atmosphere". All in the glowing
draw (added to the image), made once at load; what moves, moves in the shader:
- **Ground mist** (`kMist`): two flat sheets (16 cm and 62 cm over the ground, rings from the dais'
  edge out to 32 m, faded in and out at their edges); the pixel cuts them into drifting wisps from
  two value noises sliding at their own speeds; thinner within 2.5 m of the eye.
- **Rays from the eclipse** (`kRay`): 18 thin tapering rays on the dome, bright along their middle,
  each pulsing on its own phase; not hazed (the dome's).
- **Spirit wisps** (`kWisp`): 14 soft pale lights round the dais (0.7 to 2.9 m up), each drifting
  and bobbing on its own phase, breathing.
The earth's rings went from 160 to 128 segments round to pay for them (the budget). Bench (owner's
PC, one eye 2150x2304, MSAA 2x): 1.23 to 1.29 ms for both eyes facing the mask (the mist's
overdraw), 1.08 ms facing the gates.

### 3.3 The panel

- **One quad layer** (`XrCompositionLayerQuad`), a new `xr/MenuPanelLayer` cloned from
  `DebugPanelLayer`: CPU-drawn pixels copied into its own swapchain after `xrEndFrame`, redrawn
  only when something changes (a hover, a click, the save list).
  - DebugPanelLayer's text renderer gives live text, which the save list needs (names, dates,
    the newest marked).
  - The VR menu's baked pages (`VrMenuImage.h`) cannot show live text.
- **Placement:** world-locked where it opens, 1.2 m ahead on the head's level heading, its
  middle 10 cm under the eyes, facing the player, about 0.9 x 0.6 m (about 40 degrees). Rows
  are 60 mm tall, 16 mm apart (above Meta's 3-degree target at 1.2 m).
  - A ring on the floor marks the spot. Turning more than 60 degrees away and back moves it,
    with a 0.3 s fade, so a seated player can always find it.
- **Layout:**
  - **left column:** Continue (big, with the newest save's name and date), Load, New game,
    Start fresh*, Practice yard* (since 2026-12-16 one word each: New, Fresh, Training; 4.7);
  - **right:** Settings, Quit;
  - **bottom left:** the **[x] Auto load** box with its line "Skip this menu next time: load
    the newest save straight away. Press B while it loads to come back here."
  - **Load** opens a sub-page (the save list) in the same panel, with Back.
- **The laser:** both hands at once, as in the VR menu (`vrmenu::RayFromPose`, aim pose,
  `kAimTip`; `HitPanel`; `Click` = trigger pulled after a let-go; a 0.15 / 10 ms tick on a new
  hover, 0.6 / 30 ms on a click).
  - The ray is drawn as a second, thin quad layer (or in the eye images, as `DrawRay`), with a
    dot where it meets the panel.
  - Rays only exist while the menu shows. The trigger that clicks is kept from the game until
    it is let go.
- **Sticks too:** up and down move a highlight, A clicks, B is Back. A player with a broken aim
  pose still gets through.
- **Settings:** the VR menu's Settings page (resolution, comfort, ...) once those agents land
  (`feat/resolution-picker`). For the beta it opens the game's own Options on the floating
  screen.

### 3.4 What each button calls (the game's own code)

All on the game's thread, behind the byte checks the seamless boot and auto-continue already
use (MAIN-MENU.md "The game's load, called directly"; SeamlessBootGame.cpp).

| Button | Call | Confidence |
|---|---|---|
| **Continue** | `QueueLoadSlot` `+0x525BB0(flow +0x1CF52B0, slot)` with the newest of `auto.sav` / `manual_NNNN.sav` | **[live]**: the seamless boot queues exactly this ("the game's own load of slot 0, auto.sav ... 6.1 s"), 2026-12-09 log |
| **Load** | the same call with the chosen slot. The list: the player folder's `auto.sav`, `manual_NNNN.sav` (slot 11+N) and `backup_00..09` (slots 1..10), by last write | [static, high] on the slot numbers; showing the save's own location name needs the save header (not decoded: show the date and slot) |
| **New game** | `NewGame` `+0xD09060` -> `+0x9933C0` -> `+0x525C40` (request kind 2, slot -1) | [static, high] that it queues kind 2. Never called by the mod yet. **Fallback:** let the title world load behind the realm, and press its Start row with the cursor code MainMenu already has (the SkipMachine presses, checked against the highlight). |
| **Quit** | `QuitGame` `+0xD116F0`, or `WM_CLOSE` to the game's window | [static]. WM_CLOSE is the safe first choice. |
| **Settings** | the game's Options: as Load's fallback, press the title's Options (the corner cursor, `CornerMachine`) and show the floating screen | [live] for the presses (bouts 193/195) |

- **The precondition:** the flow takes requests at the boot's end. The seamless "early" load is
  queued before the title world. The title's warp, once up, adds a kind 7. The mod's rule stays
  "no request of kind 2..6 queued", read before and after.
- **While the menu shows, the title world may load behind it** (4.6 s in the 2026-12-09 log),
  and that is fine: the realm hides it. The title script's own presses are not needed. **Early
  mode** is turned off while the menu shows, so nothing loads until the player picks.
- **After a pick:** the panel fades (0.3 s), the realm stays, and the flakes speed up toward the
  pillar while the load runs. The seamless fade then reveals Jin, with the arrival move
  (`SeamlessArrivalGame`) as today. The load's cap (120 s) and the "never stuck" rule stay:
  past the cap the realm lifts onto whatever the game shows.
- **The hand-off after a pick's load (built, bout 249, `SeamlessBoot.h`):** a New game opens on
  a cutscene posed from the title's camera site, so neither Jin nor a cutscene image is seen and
  the realm held 40 s on a running game. Now after a pick's load (New game, Continue, Load), once
  its warp has run and the world is up again with no Jin, the realm lifts 1.5 s after the game's
  fade is done (3 s if the fade is not known), and 60 s after the pick whatever happens. It holds
  through the load screen; Jin's ready path is unchanged; each hand-over is logged with its reason.

### 3.5 Where "Auto load" is stored

- **`tsushimavr_state.txt`** in the game folder, the mod's own state file (VrMenu.h `kStateFile`,
  already `guide_seen=1` and `played_s=`). The new key is `menu_auto_load=0|1`; no key means first
  launch, so the menu shows. The uninstaller already removes the file.
- **`seamless_boot.txt` stays the developer switch** over it: `off` gives the old title and no
  realm; `menu` forces the menu each launch (for testing); no file means the shipped default.
  Since the menu is the first-launch path, the shipped default must become "seamless on". The
  owner decides when (`ShippedDefaults.h`).
- **The launcher's Settings** gets the same tick ("Skip the VR menu: load my newest save"),
  read from and written to the same key, so the player can change it without the headset.

## 4. The owner's additions (2026-12-09)

### 4.1 A Legends Samurai, not Jin, in the menu space

**What a Legends character is** [static, medium]:
- Legends' player characters use **the same hero rig and the same gear system as Jin**. The
  gear-kind table `GEARK` (`+0x17C07F0`) holds the story's and Legends' gear together
  (LEGENDS-GEAR.md 2.2, on `research/legends-gear`). The exe's chest kinds are `ChestSamurai`,
  `ChestRonin`, `ChestKensei`, `ChestSakai`, `ChestTraveler`, `ChestNinja`, `ChestArcher`,
  `ChestMonkey`, ... with no separate "Legends" chest kinds. Legends' looks are **dye variants
  of the same armours**. The meshes show it:
  - `hero_samurai_armor_legends_ash|blood|ink|volcanic`
  - `hero_wandering_armor_legends_*`
  - `hero_offbattle_legends_*`
  - `hero_samurai_helmet_rank_5_legends` (+ `_crest`, `_logo`)
  - `hero_samurai_ronin_straw_hat1_legends`
  - `hero_ghost_armor_legend_raid` / `_volcanic`
  - `hero_sakai_armor_raid_guts`
  - the Oni masks `hero_oni_mask_01..05`
- The classes' names in the exe are `Warrior` (Samurai), `Hunter`, `Strategist` (Ronin) and
  `Assassin` (`WarriorRank`, `CharmWarrior`, ...).
- **"The armour with many swords"** is **not identified**. No public page found names a Legends
  Samurai set with swords on it. The closest public fact is the story's Ghost Armor dye that
  adds a third blade on the back [public: ghostfranchise.fandom.com/wiki/Ghost_Armor, search
  summary only]. The data candidates are `hero_samurai_armor_legends_*` (the Samurai's armour in
  its four Legends dyes) and `hero_ghost_armor_legend_raid`. **The owner should send a
  screenshot or the set's in-game name.** The mesh name follows from that.

**How to show it in single player:**

| Way | How | Risk |
|---|---|---|
| (a) **Dress the hero** in the practice yard's save | Equip chest + helmet + mask (an Oni mask hides Jin's face, which is what makes him read as "a Legends character") through the gear code the tester loadouts use (`ENSURE_GEAR_EQUIPPED`, run at hero spawn `+0x8AAA82` -> `+0x973C50`; CRUNCH-START-RESEARCH on `docs/big-crunch`), or the gear natives | The Legends dyes may be locked to the Legends inventory bank (mode byte `+0x1D865F8` = 1) [guess]. Changes only the **mod's own** save, never the player's. First person shows only arms and the body below the chin, so the chest and the arms matter most. |
| (b) Draw a Legends mesh ourselves as the body | The proxy-body path: read the mesh from the player's install at run time (no file shipped) | Large. The body layers, the IK and the shadows are built around the game's own hero. |
| (c) Spawn a Legends NPC and drive it as the body | SpawnSystem and a person with the Samurai look | Large. No Legends NPC prefab is loaded in story [LEGENDS-ENEMIES research], and the player would not be the hero. |

**Recommended (a), in the practice yard only.** Katana and tanto: Jin's own (the story's
default `SwordKatana...` and the tanto the mod already draws). Leaving the yard for a real save
loads that save, so nothing has to be undone.

**Probe first (read only):** log the gear the hero wears (each slot's `GEARK` id). Then, in the
yard's save only, equip `ChestSamurai` with each Legends dye and log whether it takes.

### 4.2 Training dummies

[static]:
- The game's "dummy" is a **set-dressing prop**: `custom_ma_mongol_melee_dummy_001` (a Mongol
  camp prop, texture only in `game.sprig.texmeshman`, beside the camp beds and saddle racks).
  It is part of the world cells. It is no actor and has no hit reaction, and the mod cannot
  spawn a static prop by itself.
- The bamboo strike is a minigame (`BambooStrike1..5`, `BambooStrikeExit` in the exe), tied
  to its world spots.
- The exe has no training-dummy actor.

**Options:**

| Way | Real hits? | Risk |
|---|---|---|
| (a) **Passive enemies as dummies:** spawn 3 Mongols (or straw-hat ronin) with SpawnSystem (`313c5b9`, one path, caps, retire) in a ring 3 m around the yard's spot, their AI held still (no attack, no alert). Defeated ones come back after 5 s. | **Yes.** RealHit, BlockHit, dismember, gash and sparks all work on game persons. | Holding the AI still is new (the enemy-guard and standoff work shows AI flags exist [guess]). Fallback: unarmed civilians do not fight back, but hitting civilians may be refused or penalised. |
| (b) Our own dummy: a mesh we draw (a post and straw), with our own hit volume | Only if RealHit gets a "mod target" kind | Medium. The hits, the sparks and the sound need a non-person target. |
| (c) The game's bamboo stands at their real spots | Their own minigame | Not hittable by our system. Not a dummy. |

**Recommended (a)**, with "dummy mode" (they hold a guard pose, and a hit makes them stagger)
behind `practice_yard.txt`. A sign of our own can come later.

### 4.3 "Start fresh": a new mod save that skips the intro

**What exists:**
- `NewGame` (kind 2, slot -1) and the unnamed kind 2 **with a slot**, `+0xD092E0` ->
  `+0x525C10(flow, slot)` [static].
- The save file name comes from `+0x531060`: slot 0 is `auto`, 1..10 are `backup_NN`, and 11+N
  is `manual_NNNN`, all in `Documents\Ghost of Tsushima DIRECTOR'S CUT\<steam id>\`.
- Skipping the prologue is the Big Crunch's 0.2a research:
  - complete the intro's tasks through the task graph's own request `+0x6C2520(graph
    +0x33C9CF0, task, 2, ...)`, the way the game's **tester loadouts** do, so the game runs
    each mission's completion rules and saves them as ordinary progress
    (CRUNCH-START-RESEARCH.md, `docs/big-crunch` a2f29ee);
  - the task list to complete comes from the read-only task dump (bd592da), **not run on a
    fresh save yet**.

**The menu's hand-off for Start fresh:**
1. **A mod save folder:** hook `+0x531060` (the name maker) so that, while the mod's flag is
   set, its path goes to `Documents\Ghost of Tsushima DIRECTOR'S CUT\<steam id>\TsushimaVR Save\`.
   That keeps the mod's run out of the player's own saves and out of the game's Load list.
   - Safer first step: reserve a high manual slot (e.g. `manual_9000`) and copy it in and out
     of the mod folder around a session.
   - Risks: Steam Cloud syncing the folder, and the game's own Load list scanning only its
     folder (good: mod saves stay hidden).
2. **Queue the new game** into that slot (kind 2 with a slot, or NewGame), from the realm.
3. **At hero spawn** (the hook the tester loadout uses), complete the prologue's tasks (the
   task dump's list), then move the hero to an open-world spot: a fast-travel request
   (`TRY_FAST_TRAVEL` `+0xCEAC60`) or a checkpoint warp (`WarpToCheckpoint` `+0xD14910`).
   Then queue a save (`AutoSaveGameState` `+0xD08F40`).
4. **The realm stays up until the first player image**, as the seamless fade does. The player
   never sees the beach or the duel.

**Risks:**
- Completing the wrong tasks can soft-lock the story (missing gear, the horse, the stances).
  The tester loadout's way runs the game's own rules, but which tasks go into it is unknown
  until the dump.
- The intro gives Jin's starting gear (katana, tanto, the first armour). After the skip, the
  gear must be checked.
- **Beta fallback:** Start fresh = New game into the mod folder, with the existing cutscene skip.
  The intro plays, but only as gameplay.

### 4.4 The practice yard (what the additions share)

The body, the dummies and the real hits need a real world with a hero. The yard is a
**mod-owned save** in `TsushimaVR Save` (made once by Start fresh, or copied from the player's
newest save). It is loaded behind the realm and placed at a quiet open spot. With the realm
gone, it is lit in the **Legends red** the mod already writes into the game's own grading
(LEGENDS-WORLD.md: `WHITE_BALANCE`, `OVERLAY_*`, the fog, in both eyes).

The flow: the menu's **Practice yard** loads it, the realm fades into the red-lit yard, and the
Samurai look and the dummies come in. From the yard, B or the hand-sign menu brings the panel
back, and Continue or Load queues the real save. The realm covers that load.

### 4.5 Built: the smallest yard (2026-12-09, `feat/practice-yard`, untested in the headset)

Behind `main_menu.txt` `yard on` (**off** by default: the hold is untested, so the ship-on rule
waits for a headset test; off, the menu is as before). Code: `src/game/PracticeYard.h` (pure,
`practice_yard_selftest`), `src/game/PracticeYardGame.cpp`.

- **Practice yard** loads the newest save as Continue does (no mod save yet) and arms the yard.
- Once Jin has been in the world for 4 s: three posts 5 m ahead (35 degrees apart). Each dummy
  is one member through the spawn system (caller `yard`, faction Mongol): a copy of the roster
  entry of the nearest living melee enemy of the game's within 300 m (no archers, villagers or
  named ones), in his roster; it appears where the game spawns it and is led to its post
  (`roommove::Lead`, as Ghost Host's clones).
- **Held passive** [static]: the waves tell each member what to do through `SetInstruction`
  (`+0xA84280`): 3 attack now, 2 close in, 1 hold back, 0 not an attacker; the brain starts an
  attack (4) only after a 3. A mid hook at its start (made the first time a yard starts) gives a
  dummy 1 instead of 3 or 2. A dummy is known by its brain: `[holder+0x28]` is the brain that
  `+0x699BD0` returns, `[person+0xA58]`.
- A fallen dummy comes back after 4 s. The yard ends when Jin is 100 m away (a load, a fast
  travel), when `yard` is off, or when the armed load never comes (5 min). Nothing is saved by
  the yard (the dummies are in memory only; the game's own autosave runs as after any Continue).
- Not done: the yard's own spot (it is wherever the save stands); the realm's menu in the world
  (leave by the game's pause menu: Load, or Quit to the title); the red light; the Samurai look.
- **Risks:** with no melee enemy of the game's within 300 m (a quiet save spot) no dummy can be
  made (the log says so every 10 s); an enemy's own reactions (a counter, a kick) may attack
  without a 3 (logged as "ATTACKED anyway"); the dummies still circle and guard while held back.

### 4.6 Built: the menu button opens our VR menu in play (2026-12-09, `feat/menu-button-vr`; shipped in 0.2, used in the headset)

The owner (2026-12-09): "Right now the Oculus Touch menu button opens the game's menu. Switch it
to open our VR menu, and keep it from opening the game menu ... we rework the equipment system and
wire it into our VR menu so it opens how we want."

- **The button's routing** (`src/game/InGameMenu.h` `Router`, run in HeadTracking.cpp
  `PollActions`): the left menu button (`/user/hand/left/input/menu/click`, which was the pad's
  START) now opens the mod's panel and **never sends START**. A second press, or B on the first
  page, closes it. When a game menu screen is up (one the Game row opened, the map, the
  title) the press is the game's START, held as long as the button is, so START still closes the
  game's own menus. With the VR main menu in the boot's realm, or the controls guide open, the
  button does nothing.
- **The panel:** the main menu's panel, lasers, sticks and haptics (`VrMainMenuPanel.h`, the
  same quad swapchain, `xr/MainMenuXr.cpp` `InGameLayers`), 1.2 m ahead, coming round after a
  second looked away. The HUD gives way to it.
- **The pages** (`InGameMenu.h` `Machine`, `InGameMenuPanel.h`):
  - **Resume**;
  - **Game** (was Game menu): closes ours and sends START once (`input::PressStart`): the game's own pause
    menu, the way to skills, gear, the map's options and the game's settings until ours replace
    them;
  - **Map:** sends the pad's BACK (the touch pad) once (`input::PressBack`, new);
  - **the pages the mod's parts add**, the right column (`ingamemenu::AddPage(name, content,
    row)`, `InGameMenuGame.h`: a page of text lines and clickable rows; the same name replaces a
    page):
    - **Equipment**, a placeholder (`InGameMenuEquipment.h`): the mod's gear from
      `tsushimavr_gear.json` (Gear.h), Jin's own katana and tanto, the satchel's count. Read
      only. The equipment work replaces it with `AddPage("Equipment", ...)`.
    - **Settings** (HeadTracking.cpp): Controls (the controls guide), Debug (show or hide the
      debug panel) and Tips (the first-run card). The rest is in the launcher and the game's Options.
  - **Quit** (was Quit game) with a confirm, Yes or No (`WM_CLOSE` to the game's window, as the main menu's Quit).
    **Quit to title is left out:** no native path is known (MAIN-MENU.md: Exit to Title Screen
    is only the scripts' pause-menu row).
- **The pause:** while the panel is up the game's time stops the way its own pause does: a clock
  slot at 0 (`clockslot::WantMenuPause`, the focus slot of CutsceneSkipGame.cpp, which the game's
  own pause does with slot 9). Not in a cutscene (a movie would run on): then only the controls
  are held. Either way the game gets a neutral pad while the panel is up, and after it closes
  until every button, trigger and grip is let go (`LetGo`: Resume never swings the sword). The
  hand signs get nothing while it is up.
- **A game menu screen (bout 251; decided by the screens since bout 254):** the owner's Skills tab was up while the headset still showed
  Jin's eyes, and could not be left. Now a game menu screen is known by the game's own signs
  (`mainmenu::GameMenuUp`: its options pause count at game +0x80F40 above 0, or its menu camera),
  logged as `game menu: OPEN` / `CLOSED` (with the count and the time scale); while it is up the
  headset shows the floating screen, never Jin's eyes, and the player's own A, B, X, Y, grips,
  triggers and sticks go straight to the game past the mod's blocks (logged once a second as
  "game menu: the player's B straight to the game"). **Since bout 254** (`0df0a161`) the menu
  camera and the pause count are not the sign: the New game's opening cutscene poses from the
  title menu's camera site (the whole intro ran flat on the floating screen), and the count reads
  1 through the intro. A game menu is up only when one of the game's menu screens (the pause menu
  and its pages, map, journal, gear, skills, shops, photo mode, confirmation, meditation, title)
  is shown and active, read on the game's thread ([GAME-MENU.md](GAME-MENU.md)); the pause count
  only when the screens cannot be read; never the camera or the time scale.
- **Switch:** `menu_button.txt`: `vr` (the default and shipped) or `game` (the old way: the button
  is START); `pause on|off`; `screen on|off` (the game menu screen's floating screen and buttons).
  Shipped as `vr`, `pause on`, `screen on` (`ShippedDefaults.h`); re-read every second, so a
  change takes effect live. If the panel's swapchain cannot be made, the button goes back to START for that start.
- **Tests:** `in_game_menu_selftest` (the switch, the routing, the let-go, the game menu watch,
  the pages, the Equipment page, the picture, the one-word rule).
- **Log:** `vr menu (in game): ...` for every press, opening, page, click and close.

### 4.7 One word per button (the owner, 2026-12-16)

**Rule: every button the mod's menus offer is one word** (the in-game VR menu's pages and their
rows, the VR main menu, the controls guide's tabs). The owner: "Instead of saying 'Make your
samurai', it should say 'Samurai'. That way it fits cleanly with the rest of the options in the
menu. We should make a rule that it's only one word per button that we're offering."

- **What counts as the word** (`InGameMenu.h` `ButtonWord`, `OneWord`): a value after it is not a
  word: a setting's `: value` ("Hair: 3", "Sort: newest", "Next: 3 Parry"), a count ("Worn (3)",
  "Next (1 of 2)", "Tales (2 open)", "Inspect 2", "Inventory 3/24") and a "(new)" mark. A button not
  ready yet is its word greyed, never "Jutsu (soon)". Rows that name the player's own things (a
  save, a tale, a jutsu, a worn piece, a loadout class) keep those names. Page titles are not
  buttons ("War table", "Training yard", "Quit game" stay as headings).
- **The pages' names** are one table, `InGameMenu.h` `kPageNames` (Inventory, War, Equipment,
  Samurai, Settings, Skills, Training). The old names still find their page (`kOldPageNames`,
  `PageNameNow`: AddPage, HasPage, OpenPage and PageShown map War table, Training yard, Make your
  samurai and Jutsu loadout to the new ones).
- **Checked:** `in_game_menu_selftest` walks the page names, the first page's and the quit's
  buttons, the VR main menu's (lit and greyed), the Equipment and Inventory pages' rows in every
  view, and every literal page name and row label in `src/game` and `src/xr` (AddPage, OpenPage,
  `kPage... =`, `rows.push_back({id, "..."`, `Row(&p, id, "..."`, `.label = "..."`), so a button
  added later follows it too. `war_table_selftest` and `jutsu_loadout_selftest` walk their pages'
  rows. At run time AddPage logs a page name that breaks it (`BREAKS the one-word rule`).

| Where | Before | After |
|---|---|---|
| First page | Game menu, Quit game | Game, Quit |
| First page's pages | War table, Make your samurai, Training yard | War, Samurai, Training |
| Quit's confirm | Yes, quit | Yes |
| VR main menu | New game, Start fresh, Training yard (needs a save) | New, Fresh, Training (greyed without a save) |
| VR main menu, New's confirm | Yes, new game | Yes |
| Equipment | Gadgets & ammo, The game's gear, Jutsu (soon) | Gadgets, Gear, Jutsu (greyed) |
| Equipment, a piece | Wear it, To the inventory, Drop it | Equip, Unequip (greyed with a line when the satchel is full), Drop |
| Inventory | Gadgets & ammo (n), Unequip (to the satchel), Unequip (satchel full), Drop it | Gadgets (n), Unequip, Unequip greyed (with a line), Drop |
| War | Mark a zone here, Back to the map, Test: nearest place level +1, Test: nearest place won | Mark, Back, Fortify, Win |
| Jutsu | Take off, Slots full, All jutsu | Unequip, Equip (greyed, "every slot is full"), Back |
| Samurai | Game's own look | Reset |
| Training | Start the yard here, Leave the yard, Reset dummies, Sparring partner, Next lesson: n | Start, Leave, Reset, Sparring, Next: n |
| Settings | Controls guide, Debug panel: show or hide, First steps card | Controls, Debug, Tips |
| The first-run card | Got it | Done |
| Controls guide (tabs, strip) | On foot, Bow, gadgets, Don't show again | Movement, Gear, Understood |

## 5. The beta plan (Fri 2026-12-18)

Rough estimates, one agent each, in order. **Bold** items are the beta core. The rest is
stretch.

| # | Step | Est. | Depends on | Risk |
|---|---|---|---|---|
| **1** | **`menu_realm`**: the realm shader and the flakes (pure maths + selftest), drawn where the seamless black quad is today; the black stays as the fallback (pipeline file, safe mode) | 1 day | - | Low. Shader compile on the user's driver (the usual progress-file guard). |
| **2** | **`MenuPanelLayer`**: a quad layer from DebugPanelLayer; layout, hover, rays (vrmenu's ray code, both hands), trigger click, haptics, sticks | 1.5 days | 1 | Low to medium: a quad layer during the boot, before the game's first present (the seamless black quad already is one). |
| **3** | **The flow** (`MainMenuFlow` pure state machine + selftest): first launch, auto load, hold B, no save; `menu_auto_load` in `tsushimavr_state.txt`; seamless early mode held while the menu shows | 1 day | 2 | Medium: the load queue's precondition with the title world half-loaded (read the queue before and after, as today). |
| **4** | **Continue / Load / New / Quit / Settings** calls (section 3.4), each behind byte checks, with the press fallbacks | 1 day | 3 | New game's native has never been called (fallback: the title's Start row). |
| **5** | **Launcher tick** for auto load, README and the controls table rows, test-sheet entries | 0.5 day | 3 | Low. |
| 6 | Probes (read only): the hero's gear slots; `title_scene.txt probe`, then `legends` (the real lobby); the task dump on a fresh new game | 0.5 day + owner runs | - | None to the game. The owner's time for the runs. |
| 7 | Practice yard v1: the mod save folder (manual slot copy first), load-behind-realm, Legends red on, passive dummies via SpawnSystem | 2 to 3 days | 4, 6 | **High:** holding the AI, slot copy timing, Steam Cloud. |
| 8 | The Samurai look in the yard (gear equip) | 1 day | 6, 7 | Medium to high: Legends dyes locked to Legends' bank; "the many-swords armour" still to be named. |
| 9 | Start fresh with the prologue skip | 2 to 3 days | 6 (task dump), 7 | **High:** story soft-locks. Beta fallback: New game in the mod folder. |

**Beta core = steps 1 to 5: about 5 agent-days.** It fits by Fri 12-18, with the first headset
test about Mon 12-14. Steps 6 to 9 run in parallel where the owner's probe runs allow. Each one
ships behind its own switch, off by default, until a headset run passes.

**Headset checks for the core** (for the test sheet):
1. First launch: the realm from the first frame; the panel reachable with either hand's ray;
   ticks on hover and clicks.
2. Continue loads the newest save, and the realm holds until Jin's arrival.
3. Tick Auto load, restart: no menu, and the load runs in the realm. Hold B: the menu shows.
   Untick it: the menu returns at the next launch.
4. Load picks an older save.
5. New game reaches the prologue.
6. Quit closes the game.
7. Safe mode: black, as before.

**Avoid (others' files right now):** `feat/resolution-eye`, `feat/resolution-picker`,
`feat/direct-asks`, `feat/knockdown`. The menu touches HeadTracking.cpp's black-quad stage, so
coordinate with `feat/resolution-*` before step 1 merges.

## 6. Risks and open questions

- **The lobby's real look and its in-between space are unconfirmed.** Public pages describe
  neither, and the data's look comes from one movie. The owner should send a screenshot or clip
  of the moment he means: the lobby, the chapter transition, or the storyteller's tale.
- **The real lobby (`m_lm_menu`)** may need the Legends session and PSN. Untested.
- **The quad layer before the game's first frame** (the boot's black stage). The black quad
  already works there [live, 2026-12-09 log: "xr: layer black quad"].
- **New game's native call** is static only.
- **"The many-swords Samurai armour"** is not identified (section 4.1).
- **The dummies' AI hold** is new.
- **Start fresh's task list** waits on the task dump.
- **The mod save folder:** Steam Cloud, the game's own save list, and the uninstaller (it must
  ask before deleting `TsushimaVR Save`).

## 7. Sources

Public:
- blog.playstation.com/2020/10/05/ghost-of-tsushima-legends-and-new-game-out-october-16/
- blog.playstation.com/2022/03/18/ghost-of-tsushima-legends-finding-the-fun-in-multiplayer/
- en.wikipedia.org/wiki/Ghost_of_Tsushima
- gameinformer.com/2020/10/16/ghost-of-tsushima-legends-puts-more-fantasy-and-more-creative-control-in-the-hands-of
- gameinformer.com/news/2024/05/06/psn-account-required-for-ghost-of-tsushimas-multiplayer-mode-on-pc-but-not-single
- playstation.com/en-ca/games/ghost-of-tsushima/legends/
- gamepressure.com/ghost-of-tsushima/can-you-play-solo/z411459
- ghostfranchise.fandom.com/wiki/Ghost_Armor (search summary only)
- en.wikipedia.org/wiki/Bonelab
- uploadvr.com/bonelab-review/
- gamingtrend.com/reviews/bonelab-review-the-future-isnt-here-yet/
- steamcommunity.com/app/1592190/discussions/0/3472864793316383617/
- developers.meta.com/horizon/design/raycasting_bp/
- developers.meta.com/horizon/design/hands-ui-best-practices/
- developers.meta.com/horizon/design/display/
- docs.ultraleap.com/xr-guidelines/Components/ui-panels.html

In this repo:
- MAIN-MENU.md
- LEGENDS-WORLD.md
- VR-MENU.md
- FLOATING-UI.md
- FIRST-RUN-PLAN.md
- captures/SEAMLESS-BOOT-RESEARCH-2026-12-07.md
- captures/SEAMLESS-FAST-2026-12-08.md
- LEGENDS-GEAR.md (`research/legends-gear`)
- CRUNCH-START-RESEARCH.md (`docs/big-crunch`)
