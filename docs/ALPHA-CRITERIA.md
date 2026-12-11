# Alpha criteria

> **Status (2026-12-10):** Historical: the open alpha shipped as v0.1.263 on 2026-12-05 ([RELEASE-NOTES-v0.1.263.md](RELEASE-NOTES-v0.1.263.md)).

**The open alpha is planned for Friday, 2026-12-04.** It is a small release that will not
be advertised. These are its goals as of 2026-12-01, with the additions of 2026-12-02, updated after the combat update (PR #19). They replace the list of
2026-11-21, which is in the history of this file.

## Audit for the Alpha v0.1.0 (2026-12-05, `feat/alpha-next` at 159b5d2)

Each goal below checked against the code and the docs at that commit. **Met** = built and
seen working in the headset. **Partly** = built, but not all of it is seen in the headset,
or a part is still to do. **Open** = not built.

### What blocks the release

1. **The README still says "not a player release yet"** ("Players: stand by just one more
   day", "Development build ... pre-alpha source"), and links to docs/STATUS.md, which is
   from 2026-12-01 ("Not ready for players", "VR menus do not work"). Both need the Alpha's
   words before the tag. The player's page is docs/RELEASE-NOTES-v0.1.263.md.
2. **One headset bout of the build since the last candidate.** These are on by default and
   not seen in the headset: the frozen tutorial's buttons (261ad3a, 5be342c; without them the
   intro mission's "Point L to target" prompt stops the game), young Jin's flashback view
   (5be342c), prompts and markers in the eyes out of a fight and the crouch keeper (5cdace4),
   the near plane at 16.5 cm (6c5ffe2, 1141a17), the scabbard's colliders (9c9c47d), and A in
   a cutscene (f267b31). A crash or a stuck mission in any of them is a release blocker.
3. **The clean-folder install of the release zip** (docs/RELEASE.md, `dev_release.ps1
   -Install` and then `-RestoreDev`), started from the launcher. It was done for rc1, not yet
   for this build. The owner runs it: it touches the game folder.

The open goals below (surfaces, the head in the shadow, VR interactions, enemies who block
real swings) are not done. Whether they hold the release is the owner's call: the README
already says "defense in progress", and the release notes list them as known issues.

### Goal by goal

| Goal | At HEAD | Evidence |
|---|---|---|
| Hands do not go through things | Met | `hand_touch.txt`, `self_touch.txt` (HandTouch.h); headset 2026-12-02 |
| Haptic feedback for touches | Met | 5a7d0bf (combat haptics, one policy) |
| The fingers' bends | Met | `fingers.txt`, headset 2026-12-02 |
| The three surface problems (rocks, ornaments, flat things) | **Open** | Plan only: docs/SURFACES-PLAN.md (68c6bff) |
| Real hits | Met | `real_hits.txt`, `damage_by_hit.txt`; 540c3f5 (rays on the game's threads). Shields: real hits through guards in Mushin only (af46d6c) |
| Physical blocks and parries | Met, without sound | `game_parry.txt` approved 2026-12-02; blocks have no sound of their own (ACCESSIBILITY-PLAN.md 4.10); arrows: `arrow_deflect.txt` |
| Finishers and counters | Met | `finishers.txt`; misses hand back fast (16c3567). The dash strike: Mushin's (af46d6c), not in the headset |
| Enemies who guard | **Partly** | `fake_guard.txt`, `fake_events.txt` on: some classes play the paired deflect, most do not (JANK-LIST.md 4); asked-for evades did not play in bouts 94 to 123 (JANK-LIST.md 5); X can go to another enemy (JANK-LIST.md 2) |
| The bow with the hands | Partly | `vr_bow.txt`; seen in the headset (README clip `bow-assisted-shot.gif`, c15f150); the README calls it rough |
| Gadgets (kunai, bombs, healing) | Met, rough | `torso_gadgets.txt`; gourd, kunai, sticky and smoke bombs in the headset (README clips, c15f150); shading needs work |
| Animals can be attacked | Met | `animal_hits.txt`; blocking animals' attacks still to do |
| Blocking arrows by swinging | Partly | `arrow_deflect.txt` built; not confirmed in the headset in the docs |
| Standoffs | Partly | `standoffs.txt` (`any`): the start is verified (archive/VERIFY-LIST.md 2), the kick and the draw-cut chain are reworked and not retested (archive/VERIFY-LIST.md 3, STANDOFF-STATUS.md) |
| Jin's head in his shadow | **Open** | Plan and a read-only draw trace only: HEAD-SHADOW-PLAN.md (f78e8e1, 6eb709c) |
| Smoother riding | Met | Left stick steers (headset 2026-12-02). The reins that follow the hands are on and not in the headset (CHANGELOG) |
| Sword physics | Met | `physical_sword.txt`, Jin's own body (SwordBody.h), the scabbard and sheath (9c9c47d, not in the headset) |
| VR interactions | **Open** | Plan only: docs/VR-INTERACTIONS-PLAN.md (68c6bff). Prompts in the eyes out of a fight (5cdace4) help find them |
| Cutscenes as Jin | Partly | CUTSCENE-POV.md: 69% of the intro's scenes in his eyes (bout 131); the game moves its actors per shot (CUTSCENE-FLICKER.md 4); hold-A skip built (CUTSCENE-SKIP.md), a true skip is research |
| The intro mission and the open world | Partly | Bout 174 reached the night battle on the beach; the frozen tutorial fix (261ad3a) is not in the headset. `intro_horde.txt` not in the game yet (INTRO-HORDE.md) |

| For the release | At HEAD | Evidence |
|---|---|---|
| A zip with the tested settings | Met | `dev_release.ps1` (no settings in the zip; the launcher writes the tested ones on a first start, `--write-tested-settings` is checked in the build); launcher_selftest `TestNoProbesShipped` |
| Steps for players | Met in docs/INSTALL.md; the README needs its Alpha words (blocker 1) | docs/INSTALL.md, docs/RELEASE-NOTES-v0.1.263.md |
| Off on unsupported versions | Partly | The mod and the launcher check `v1053.9.1110.1020` (core/ModSwitches.h); not tried on another version |
| A test in a clean game folder | Partly | Done for rc1 (README); not for this build (blocker 3) |

## In the alpha (the table of 2026-12-02)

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
