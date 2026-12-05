# Pointer chains

How the mod gets from the game's image to the things it reads and changes. Each chain
starts at a global that a signature finds (in **bold**, see [SIGNATURES.md](SIGNATURES.md)),
so it can be found again after a game update. The offsets inside objects are for build
`v1053.9.0623.1807`. A game update can move them too, and then the code that the
signatures point to shows the new ones.

Evidence, as in [RE-NOTES.md](RE-NOTES.md): **[live]** read in the running game,
**[static]** read from the code only, **[screen]** seen in a capture or the headset.

## Jin

```
[module + MainView]            the main View                                [live]
  +0x808 -> Jin's pawn          vtable HeroVtable, type 15                   [live]
    +0x150   root matrix (4x4 floats), position at +0x180                    [live]
    +0x220   his next position, copied over the current one by MoveCopy      [static]
    +0x278 -> world matrices: 0x40 bytes a joint, joint i at entry i + 1     [live]
              (655 joints; the skeleton is in RE-NOTES "Jin's skeleton")
    +0x1970  max health (float), written by SetMaxHealth                     [static], [live]
    +0x1974  current health (float), written by SetCurrentHealth             [static], [live]
    +0xAE8 -> his horse, or null on foot: vtable HorseVtable, the same
              offsets as Jin, 122 joints                                     [live]
    +0x9C8 -> a block with what he carries                                   [live]
      +0x1E8   the list of carried objects, 16 bytes each                     [live]
      +0x2B8 -> the drawn sword, or null                                      [live]
      +0x198   1 while the sword is being put away                            [live]
      +0x2A0   a count that changes on a draw or a put-away (of what: unknown) [live]
```

A carried object (vtable **CarriedVtable**: the sword, scabbard and others):

```
  +0x150   root matrix                                                       [live]
  +0xF0    the joint it hangs on (32-bit): 592 stored, 637 drawn             [live]
  +0x28 -> +0x290   its box (the katana's: Z -23.7 to +85.6 cm)              [live]
```

## The camera

```
[module + MainView]            the main View (vtable ViewVtable)            [live]
  +0x100   pose from SetPose: rows forward, left, up, position (cm, Z up)    [live]
  +0x140   final pose                                                         [static], values [live]
  +0x200   projection                                                         [static]
  +0x664   near, +0x668 far (10 and 1e7 cm)                                   [live]
  +0x670   vertical FOV in radians                                            [live]
  +0x67C   aspect, +0x680 tanH, +0x684 tanV                                   [live]
  +0x808 -> Jin's pawn (above)                                                [live]
```

**Who moves the camera.** Only 11 places in the game call `View::SetPose`, and only 7
call `View::SetFov` [static]. The return address of the call shows which one is in
control. All of them have signatures (`PoseOwner…` and `FovOwner…`):

| SetPose returns to | Owner | Seen live |
|---|---|---|
| `+0x6740C1` | the gameplay camera | yes |
| `+0xA38D31` | menus: the title screen and the pause menu (every scripted camera in the bouts of 2026-12-03) | yes |
| `+0x9170CC` | a spawn or warp | yes |
| `+0x642CF0` | the loop that poses extra views | yes |
| `+0xA33664` | the same function as GoTFix's cutscene FOV (`+0xA33709`): 2.1 s shots in free play, the FOV hook firing and Jin's skeleton posed throughout ([CUTSCENE-POV.md](CUTSCENE-POV.md)) | yes, on the old build as `+0xA33174` (2026-11-30) |
| `+0x5A0675`, `+0xA3381D`, `+0xA33899`, `+0xA34C6F`, `+0xA3517A`, `+0xA35DEF` | unknown | no |

The cutscene camera is almost certainly one of the `+0xA3xxxx` places, which are all near
the cutscene FOV code. Which one, needs a cutscene in the running game.

## Enemies and other people

```
actor (vtable PersonVtable, or another pawn vtable, see EnemyScan.cpp)
  +0x278 -> world matrices, or +0x38 -> rig, then rig +0x278                 [live]
  +0x1970, +0x1974   max and current health                                  [live]
  +0x9C8 -> a 12-slot target ring (not checked against Jin's +0x9C8 block)    [static]
```

## Globals read directly

| Global | What | |
|---|---|---|
| **Clock** | the game's clock, a whole number, 1440 a second. Stops in a pause, restarts when an area loads | [live] |
| **World** | what the game's ray (`Ray`) is given | [live] |
| **ShadowDistance** | the sun's shadow distance (CSM2, float, cm) | [live] |
| **PutAwayLimit** | the 15 s limit before the sword is put away (only read) | [static] |

## Not found yet

These need the running game:

- **The cutscene camera:** which of the unknown SetPose owners it is. A log of the return
  address during a cutscene gives it at once.
- **A "cutscene is playing" flag.** GoTFix's letterbox place (`+0x6E7DFE`) reads two
  flags at `+0x75A` and `+0x75B` of an object in `rdi`. Which object that is, is not
  known.
- **Jin in a cutscene:** whether `View +0x808` is still his pawn, or the cutscene uses its
  own copy of him.
- **Where the game keeps the restart flags** (`FastTravelFlag` names them, with 0x10
  FastTravel and 0x100 SkipCutscene).
