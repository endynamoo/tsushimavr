# Camera injection

> **Status (2026-12-10):** Historical (2026-11). The "palette camera" turned out to be skeleton data. The camera now: [EYE-ANCHOR.md](EYE-ANCHOR.md), [CAMERA-ANCHOR.md](CAMERA-ANCHOR.md), [NATIVE-STEREO.md](NATIVE-STEREO.md).

Status: a **live camera transform has been found and written to**. This document
records what that means and how to turn it into head tracking without corrupting
the game's camera rig.

## What was found

- A 4×4 row-major matrix with an orthonormal basis and translation in
  `m12..m14`, living in a heap object (`0x203C90E81A0` in the first session).
- Writing a 25° yaw into its basis rotated the whole view into Jin's shoulder and
  up at the sky. A 10° yaw on the neighbouring paired matrix changed it further.
- This is camera state, not a prop. The address is session-specific.
- Restoring the original bytes did **not** restore the camera: the rig integrates
  the written orientation. A save reload is required after a bad poke.

## Why it is not a simple "write the HMD pose"

The game owns a third-person camera rig: boom length, collision, target, follow
springs, cutscene control. The matrix is both an **output** (used to render) and
likely an **input** to the next update. If we overwrite it with an absolute VR
pose, the rig integrates our value and drifts (exactly what the poke showed).

## Injection strategy

### Stage A — look-around (cockpit)

Keep the game's camera position, replace only the orientation with the game's
orientation composed with the HMD's yaw/pitch/roll (and a recenter transform).

1. Let the game update its camera.
2. Read the game pose `G` (position + orientation) **before** we write.
3. Compose `V = HmdRecenter * HmdPose` and target orientation `R = R_G * R_HMD`.
4. Write the target matrix.
5. At `Present` (after the frame is recorded), restore the unmodified `G` so the
   next game update does not see our pose.

This gives immediate 6DoF look in third person without the game fighting us.

### Stage B — first-person

- Move the camera to the HMD position relative to Jin's chest/eyes (not the boom).
- Hide or shrink the first-person head; keep the body for VRIK.
- Handle near clipping, shoulders, and weapon models (push them out or hide).
- Cutscenes and finishers take the camera back (state flag).

### Stage C — stereo

Once the camera pose is ours, per-eye rendering still needs either an engine
second view or D3D12 command replay. Do not conflate the two: camera ownership is
independent of stereo.

## The two unknowns to close

1. **Stable identification.** The address changes per launch. A pointer scan from
   the matrix to a module-rooted chain (or a signature on the object) is needed.
2. **Read-back semantics.** Does the game read this matrix as its camera state, or
   only use it to render? The restore-at-Present experiment answers this.

## Experiments

| # | Experiment | Expected result |
|---|---|---|
| 1 | Pointer scan from the matrix address | A chain rooted in the main module or a stable allocator |
| 2 | Hold a small yaw offset for 5 s, then release | If the view springs back, the game recomputes from its own state; if it stays, it integrates |
| 3 | Write at frame start, restore at Present | No drift over 60 s |
| 4 | Compose HMD yaw only | 1:1 look, body stays third-person |
| 5 | Move camera to eye position | First-person view, body still visible (clipping check) |

## Safety

- Always save the original 64 bytes and restore on release.
- Expect to reload after a failed experiment; keep a save at a safe spot.
- Never poke a matrix while a cutscene is running (the rig is scripted).
