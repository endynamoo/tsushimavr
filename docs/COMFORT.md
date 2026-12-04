# Comfort: snap turn and the vignette

Built on 2026-12-04 on `feat/comfort` (from `feat/alpha-next`), from items 3.2 and 3.3 of
[ACCESSIBILITY-PLAN.md](ACCESSIBILITY-PLAN.md). **Not headset-tested yet**: the steps are
at the end. Both are off by default, so a player who changes nothing plays as before.

| What | File | Default |
|---|---|---|
| Turning with the right stick | `turn_mode.txt`: `smooth`, or `snap <degrees>` (10 to 180; `snap` alone is 45), optionally with `fade` | smooth (no file) |
| A quick fade at each snap | `snap_fade.txt` (the same as `fade` in `turn_mode.txt`) | off |
| Comfort vignette | `comfort_vignette.txt`: `off`, `low`, `medium`, `high` (or 0 to 3; an empty file is medium) | off (no file) |
| Its pipeline | `no_vignette_pipeline.txt` keeps it from being made | made when first needed |

The mod reads the three files once a second, so they can be changed while playing. Each
change is logged (`comfort: ...` in `tsushimavr.log`).

**In the launcher**, they are on a new **Comfort** page in the side bar, under Graphics,
that players see (comfort is accessibility, not a mod setting; Mod settings stays hidden
from players). They are also rows of the Movement tab on Mod settings; the two pages show
the same values. The launcher offers smooth, or snap by 30, 45, 60 or 90 degrees; a file
with another line (`snap 40 fade`) is shown as "As in the file" and kept as it is.

## Snap turn

**Smooth turn** (today, and the default) is the game's own: the right stick's X goes to
the game, its camera turns, and the view follows the game camera's turn while the stick is
pushed (`ViewHeading` in `CameraMath.h`, from `PlayerTurning`).

**Snap turn** (`SnapTurn` in `src/xr/Comfort.h`):

- A flick is the right stick pushed past 0.7 to a side, more sideways than forward or back.
  It turns the view by the step at once, **once per flick**: the stick has to come back
  within 0.35 of the middle before the next one, and two snaps are at least 0.25 s apart.
  A stick already held when snap turn starts (after a menu) has to come back first.
- In `PollActions` (`SnapTurnStick` in `HeadTracking.cpp`), only while the headset shows
  gameplay from the head. The snap's angle is added to a pending turn, and the game is sent
  **no right stick X**, so its camera does not turn. In menus, the map and cutscenes the
  stick goes to the game as it is (map panning, menus).
- The camera hook (`CameraProbe.cpp`) takes the pending turn (`xr::TakeSnapTurn`) and adds
  it to the view's heading (`ViewHeading::Turn`). A snap to the right turns clockwise (the
  game's heading is counter-clockwise from above). The view then only follows the game
  camera's turns during a smooth turn (`xr::SmoothTurning`), so the game camera's own
  drift never pulls the view back. A snap the hook did not take within 0.5 s is dropped.
- Jin turns with the view as he does after a smooth turn (`NativeTurn.h`), and the left
  stick moves him relative to the view the mod gives the game.
- **On the horse** the left stick alone steers the horse from its own heading
  (`RideSteer.h`), whichever way the player looks, so a snap only turns the view: the horse
  keeps its line. `horse_gaze_steer.txt` (steer by the view, as the game does) would make
  the horse follow the view's new heading, as it follows a smooth turn.
- `PlayerTurning()` is also true for 0.25 s after a snap, so room-scale follow waits for it
  as it waits for a smooth turn.
- A light 15 ms tick in the right controller with each snap. The log says each snap (at
  most once a second).
- **The fade** (`SnapFade`): dark within 40 ms, held to 120 ms (the game's image with the
  turned view reaches the headset a few frames after the snap), clear again at 220 ms, so
  before the next snap may come.
- **The bow** (modes 2 and 3 steer the game camera to the bow's line with the right stick
  while drawn): unchanged. Its steering goes to the game as before; a flick while drawn
  snaps the view.

## The vignette

The edges of the view darken while the **sticks** move or turn Jin, and clear when they
stop. Head motion never darkens it.

- **What drives it** (`UpdateVignette` in `HeadTracking.cpp`, `Comfort.h`): the left stick's
  push past a 0.2 dead zone (0 to 1), on the horse the horse's speed (full from 1200 cm/s),
  whichever is more; and the turn: the right stick's X past 0.15 for smooth turn, or a full
  turn for 0.2 s after a snap. The larger of moving and turning is the amount. It closes
  quickly (0.08 s) and opens slowly (0.35 s), so it does not flicker with the stick. While
  the right stick click holds the D-pad, the left stick does not count.
- **The shape** (`ShapeFor`): a clear middle and a dark edge, as half-angles from straight
  ahead. With no amount they are at 80 and 88 degrees, outside any headset's view; at a full
  amount, low is 48 to 70 degrees, medium 36 to 58, high 26 to 46. A headset shows about
  45 to 55 degrees to each side, so low only shades the outer edge, and high leaves a
  clear circle of about 50 degrees across.
- **Drawn** in the headset's pass (`RenderTestPattern`), after the game's image and the
  mod's overlays (highlight, gadget meshes, sparks), before the HUD's quads, which are
  layers of their own and stay readable. Only over gameplay from the head, never on the
  floating screen. `shaders/vignette.hlsl` is black with alpha, blended over the image
  (`render/Vignette.cpp`). Each pixel's tangents from straight ahead come from the frustum
  the image is shown with (`ShownFrustum`: its eye's in stereo, the union of both in mono),
  so the ring is round in the view and centred where the eye looks, the same in both eyes.
- **Straight code** (render/ShaderSet.h): no loops, no indexing of constants, no branches,
  no discard; DXIL from the build, DXBC at run time if a device refuses it.
- **Its pipeline is lazy**: it is made after all the other overlays, 3 s after the last,
  and only when `comfort_vignette.txt` or the snap's fade asks for it, so players who do
  not use it never have it compiled. Its name is in the progress file while it is made;
  after a crash in the driver's shader compiler there, the next start writes
  `no_vignette_pipeline.txt` (`kOverlayPipelines` in `core/LaunchProgress.h`), and the mod
  plays without it. Safe mode leaves it out too.

## Tests

`comfort_selftest` (77 checks): the files' parsing, the flick (once per flick, the dead zone,
forward pushes, the cooldown, a held stick at the start, a stick hovering at the line), the
fade's timing, the amount's closing and opening, the shape for each strength, and the
vignette drawn on the software device as DXIL and as DXBC (clear middle, dark edge, centred
where an asymmetric eye looks, nothing at rest, the fade). `camera_math_selftest` has
`ViewHeading::Turn`; `launcher_selftest` the Choice settings and the Comfort page's number
(`--page 6`); `diagnostics_selftest` the vignette's kill switch.

## Headset test steps

Record the bout as usual. Start from the launcher's Comfort page.

1. **Defaults.** Comfort page: smooth turn, vignette off. Play: turning, walking and riding
   are as before; the log says `comfort: smooth turn` and `comfort: vignette off`, and no
   `pipeline: making vignette`.
2. **Snap 45.** Choose "Snap turn, 45 degrees a flick", Save (the game may run: it takes it
   within a second; the log says `comfort: SNAP turn, 45 degrees`). On foot:
   - Flick right: the view turns 45 degrees right at once, one tick in the right hand.
     Holding the stick does not turn further. Flick left: back. Four flicks right: about
     180 degrees.
   - Push the stick forward or back: no turn.
   - Walk forward after a snap: Jin walks where you now look, not the old way.
   - Stand still for 10 s after several snaps: the view does not drift back.
   - Open the map and pan with the right stick: it pans (the stick reaches the game).
3. **Snap on the horse.** Ride straight with the left stick, flick the right stick: the view
   turns, the horse keeps its line. Push the left stick forward: the horse still goes the
   horse's forward. Look at `ride:` log lines for the horse's heading.
4. **Snap and the bow** (vr_bow.txt): draw, aim, flick: the view snaps; the bow's steering
   still aims after it.
5. **Fade.** Tick "A quick fade to black at each snap turn": each snap is a short blink to
   black; the log line `pipeline: vignette made` comes once. No crash.
6. **Vignette medium.** Vignette: Medium. Walk: the edges darken in proportion to the push,
   clear within about a second after stopping. Turn the head quickly while standing: no
   darkening. Smooth turn (set turning back to smooth): the edges darken while turning.
   Snap: a short darkening at each snap. Gallop: dark edges; walk the horse: lighter.
   Check that the clear middle is centred in each eye, and that the HUD stays readable.
7. **Low and high.** Low barely shades the outer edge; high leaves a small clear circle.
8. **Off again.** Vignette off and smooth turn: as in step 1 (the pipeline stays made until
   the game closes, but draws nothing).
9. **Kill switch.** Make `no_vignette_pipeline.txt`, restart: the log says
   `pipeline: vignette is not made (no_vignette_pipeline.txt is in the game folder)`; snap
   turn still works, without the fade and vignette.

Things to watch: whether the game camera drifting far from the view (it no longer turns
with the player) changes the game's lock-on, its camera collision or enemy targeting; and
whether 45 degrees feels right as the launcher's usual choice.
