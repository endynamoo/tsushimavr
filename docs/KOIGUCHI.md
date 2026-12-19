# The koiguchi (the L3 slide-up)

> **Status (2026-12-10):** ✅ verified in the headset (see below).

With the left grip on the katana's scabbard, a click of the left stick (L3) has the thumb push
the hilt up a few cm out of the scabbard, ready to draw (the *koiguchi wo kiru*). Verified in the
headset on 2026-12-07; the owner relies on it.

**2026-12-18: L3 is the koiguchi's again, and it fills Ki in combat.** Mushin moved to its stance
([MUSHIN.md](MUSHIN.md#the-stance)), so scabbard + L3 no longer starts Mushin (`mushin::KickTakesL3`
is false unless `kick l3` is in `mushin.txt`): the press is the slide-up's (and the game's run,
as always). The animation is unchanged (koiguchi_selftest's golden frames). The owner: "bring back
the hilt flick up with the animation we had built and make it so that gives you increase ki regen
during combat." In combat (an aware enemy within 30 m, the samurai up), while the thumb holds the
hilt up and 1 s after it comes down, Ki fills at `regen` x `koiguchi_regen` (ki.txt; 0.05 x 2 =
0.1 Ki/s by default, up to the most; 0 turns it off); out of combat nothing changes (the calm's
own regen). Ki.h `KoiguchiBoost` and `Pool::KoiguchiRegen` (ki_selftest), KiGame.cpp `Tick`
(`camera::KoiguchiUp`: the draw's `thumbUp` over half, within 150 ms). A soft tick in the left
hand as it begins; the log: `ki: the koiguchi in combat: Ki fills 0.10/s while the hilt is up and
1.0 s after ...`, `ki: +1 key from the koiguchi in combat ...`, `ki: the koiguchi's boost ends
after 4.2 s: +0.42 Ki (the hilt down)`.

**Why this page (the owner, 2026-12-10):** "The L3 hilt up function, we need to look into where
we're calling it from. Let's trace it back and let's decouple wherever we're calling it from,
because sometimes we make a change and this animation breaks, which means it needs its own system
and it needs to be decoupled from where it is right now."

On 2026-12-07 `ThumbPress.h` took the **routing** of L3 out (who gets a press). The **machine**
(when the hilt is up, how far, for how long, what it does to the draw) stayed spread through
`NativeDraw.h`'s draw machine. It now lives in `src/game/Koiguchi.h` (`koiguchi::Thumb`), and
`koiguchi_selftest` pins it frame by frame.

## What it does (unchanged, pinned by the golden test)

| What | Value | Where |
|---|---|---|
| How far up | 4 cm (`kLift`; 8 until 2026-12-06, "a few cm") | `Koiguchi.h` |
| Easing | the draw's travel follows `Floor()` with `exp(-dt / 0.08 s)`: 0.64 cm the first image at 72 Hz, 95% in about 0.25 s | `NativeDraw.h` `Settle` calls |
| How long | while the click is held, at least 250 ms (`kShowMs`: a one-image kick still shows) | `Thumb::Step` |
| Down again | the click let go (not in a standoff, not with the right hand on the hilt, put away or shown so): eased down; the scabbard let go: the lift ends at once | `Thumb::Step` |
| Only when | the press's first image, the left grip holding the scabbard, the blade in it (Stored, Sheathed, Drawing, or Sliding out) | `Thumb::Edge` |
| The draw after it | a pull of `kStartHeld` past the lift starts it (never the push alone, bout 208); the blade is free at 50% (43 cm, `kFreeShare`) instead of 60% | `Floor()`, `Loose()` read by `Step`/`PulledBack` |
| Push down (anchors) | 2 cm of slack (`kPushFree`), then the hilt and the thumb go down with the right hand; all the way in, the thumb has let go and the usual pull is back | `Thumb::PushDown`, `Thumb::Seat` |
| The guard under the thumb | `thumbUp` = travel / 4 cm, fading out between 6 and 12 cm | `koiguchi::GuardUp` |
| Not the tanto | the tanto's class has no slide-up (`WeaponClass thumbSlideUp`) | `ThumbPress.h` |

## The trace: every caller, writer and reader

Line numbers are at the commit that added this page.

### Who asks (the request)

| File:line | What | Depends on |
|---|---|---|
| `src/xr/ViGEmGamepad.cpp:664-677` | the pad's L3: `RouteL3` decides the miss mark (`miss_mark.txt`); the game always gets L3 too | `mushin::KickTakesL3` |
| `src/game/ThumbPress.h` `RouteL3` | the one arbitration point: the slide-up sees every L3 of a katana-class weapon; no consumer may block it (`blocksSlideUp` all false, `thumb_press_selftest`) | `WeaponClass` |
| `src/game/CameraProbe.cpp:2971-2991` (`DriveDraw`) | `l3.down = xr::LeftStickHeld()`, `in.thumb = route.slideUp`; logs `l3: the press goes to ...` | `xr::LeftStickHeld`, `last.hold[0]` |
| `src/game/CameraProbe.cpp:3161` | **reader**: the challenge's `ThumbRest` takes `in.thumb` (before the kick is added) as its click | `challenge::ThumbRest` |
| `src/game/CameraProbe.cpp:3166` | the kick joins the request: `koiguchi::Pressed(koiguchi::Ask(in.thumb, mushin::TakeKickPush))` | `mushin::TakeKickPush` |
| `src/game/Mushin.cpp:877, 886, 1116, 1118` | Mushin's kick: `g_kickCounts` (`KickTakesL3`, the press is no miss mark) and `g_push` set when a focus starts ("the hilt comes up"), taken once by `TakeKickPush` | Mushin's focus |
| `src/game/CameraProbe.cpp:3414` | **writer**: `no_katana.txt` (`JinArms.h MayDrawFromHip`): `in.thumb = false` | the kit |
| (retired 2026-12-08) | the standoff's kick (`standoff::TakeKickPush`, `in.standoff`); `in.standoff` is now always false at `CameraProbe.cpp:3167` | - |

### The machine

| File:line | What |
|---|---|
| `src/game/Koiguchi.h` | `koiguchi::Thumb`: all of the state (`was_`, `at_`, `up_`, `loose_`, `pushedIn_`, `lift_`, `liftFrom_`, `peak_`) and every rule: `Edge`, `Step`, `PushDown`, `Seat`, `Release`, `Restart`; `Floor`, `Loose`, `Up`, `Settle`, `GuardUp`; the request (`Request`, `Ask`, `Pressed`) |
| `src/game/NativeDraw.h:54-65` | `kFreeThumb`, `kThumb`, `kThumbShowMs`, `kPushFree`: the old names, now taken from `Koiguchi.h` |
| `NativeDraw.h:520-524` | `inside` and `koi_.Edge` (before the grips are taken) |
| `NativeDraw.h:554-556` | `koi_.Step` (after the grips), and `pushedAgain` (the draw's own: a new push starts the blade from where it is) |
| `NativeDraw.h:582-584` | `koi_.PushDown` with the right hand's place, `floor = koi_.Floor()` |
| `NativeDraw.h:631, 635-639` | the travel eases to the floor (`koi_.Settle`): with no right hand on a drawing blade, and the koiguchi itself |
| `NativeDraw.h:646` | `koi_.Seat`: all the way in |
| `NativeDraw.h:692-696` | the output: `pushed`, `lift = koi_.Floor()`, `thumbUp = GuardUp(travel)` while it shows |
| `NativeDraw.h:776` | `Restart`: `koi_.Restart(in.thumb)` (a click already held pushes nothing) |
| `NativeDraw.h:1073, 1339` | `koi_.Loose()`: the 50% free pull (`PulledBack`, `Step` Sliding) |
| `NativeDraw.h:1284` | `Step`'s `starts`: the right hand's pull must pass `koi_.Floor()` |
| `NativeDraw.h:1341` | Sliding with no hand and no thumb under 0.5 cm: Sheathed |
| `NativeDraw.h:1451` | the watchdog leaves the koiguchi alone |
| `NativeDraw.h:1486, 1563` | `koi_.Release()`: `Insert` (going in from the hand), `Let` (the hand let go) |

### Who reads the output

| File:line | Reads | For |
|---|---|---|
| `src/game/CameraProbe.cpp:3917-3931` | `out.pushed`, `out.lift`, `out.travel` | the logs `draw: L3 pushes the hilt up %.0f cm ...` and `draw: the thumb's push ends ...` |
| `CameraProbe.cpp:6861` `RaiseKatana` (called at 13508, 13516, 13620) | `state`, `travel` (> 0.05 cm, Stored or Drawing) | puts the stored katana's thing on joint 637 so the raised hilt shows (2026-12-06, "katana still not kicking up"); `g_katanaRaised` |
| `CameraProbe.cpp:7984, 8040` | `g_katanaRaised` | the tanto's `KatanaOnItsJoint`, its log |
| `CameraProbe.cpp:12781` | `draw.thumbUp` | the left thumb's pose (`FingerPose.h ThumbGoal`: on the guard while it is up) |
| `NativeDraw.h` `HiltFree` (1671), via `Tanto.h` | `state`, `hold[1]` | a sliding hilt is still the katana's for the grab choice (bout 208 cause B) |

## Why past changes broke it

The history (`git log -S kThumb`, `git log -S in.thumb`, `git log -- src/game/NativeDraw.h
src/game/ThumbPress.h`; the big merges are squashed, so the lines are traced, not the commits):

1. **Its state was the draw's.** Eight members of `SwordDraw` (`thumb_`, `thumbWas_`, `thumbAt_`,
   `loose_`, `pushedIn_`, `lift_`, `liftFrom_`, `peak_`) were written in about fifteen places:
   `Update`, `PushDown`, `Step` (`starts`, Sliding), `Watch`, `Insert`, `Let` and `Restart`. Any
   change there touched it: `Let()`'s reset line was edited for the sticky insert (f27e2546) on the
   same line that clears the thumb; `4e484c2d` added `inside`; `bab4f7f2` (bout 208) rewrote the
   koiguchi from a draw into a raise.
2. **Its request was assembled in three places in `DriveDraw`**, with other features in between:
   the standoff's kick and freeze (23cf6aab, dafed04e; removed in 29d4430f), the challenge's
   `ThumbRest` reading the click between the route and the kick (29d4430f), Mushin's kick, and
   `no_katana.txt` forcing it off (20f7bf8b). The kick's order matters: `in.thumb ||
   TakeKickPush()` leaves a kick sent on the same L3 (Mushin starts on it) waiting until L3 is let
   go, which keeps the request up one image longer. Now that is one call (`koiguchi::Ask`), and the
   test pins it ("mushin").
3. **Showing it lives elsewhere.** The draw raising the hilt was not enough: a stored katana hangs
   on joint 592, so nothing showed until `RaiseKatana` moved its thing to 637 (2026-12-06). A
   change to `state`/`travel` or to the carried things breaks the picture, not the machine.
4. **Nothing pinned the curve.** `native_draw_selftest` checks the slide-up with tolerances
   (within 0.1 cm of 4 cm, "eased"). A change to the easing, the timings or the order of the
   rules could pass it.

## The guard

`tests/koiguchi_selftest.cpp` (`build/bin/koiguchi_selftest.exe`):

- **Golden frames.** Eleven scenarios, driven as `DriveDraw` drives the draw (L3 through
  `RouteL3`, Mushin's kick through `koiguchi::Ask`): hold, tap, kick, the tanto class, no
  scabbard, the early draw, push down, shown sheathed, a standoff, pressed again on the way down,
  Mushin's kick on the same L3. Every image's state, travel, lift, thumbUp, pushed, holds, pull
  and draw press must match `tests/golden/koiguchi.txt` to 4 decimals. The file was written from
  the draw as it was before the move (59897539), and the moved code matches it exactly.
- **Checks in words** for each scenario (4 cm, 95% up within 0.25 s, 250 ms shown, 43 cm free,
  never a draw, nothing for the tanto or without the scabbard), and for `koiguchi::Thumb` alone.
- **Decoupled.** It fails if `NativeDraw.h` gets any thumb state back (`thumb_ =`, `lift_ =`,
  `loose_`, ...), or if the kick stops going through `koiguchi::Ask`.

An intended change to the slide-up: change `Koiguchi.h`, run `koiguchi_selftest.exe --write`,
say why in the commit, and test it in the headset.

## Logs (unchanged)

- `l3: the press goes to %s (the %s class's slide-up %s%s)` (each press)
- `draw: L3 pushes the hilt up %.0f cm (%s, %.1f cm out now%s; the game is not asked to draw)`
- `draw: the thumb's push ends (%s, %.1f cm out): %s`
- `thumb: %s (stick touched=%d, the sword is %.1f cm out, the guard up %.0f%%)`
