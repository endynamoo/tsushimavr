# The start-up hang (bouts 402-404, 2026-12-18)

The README's known issue: "the game sometimes hangs at start". Three hung starts on 12-18 were
compared with the good start between them (`bout403-good-start.log`, 17:54:52). The logs are in
`build/housekeeping/captures/` (outside git).

## Evidence

### Where each log stops

| Start | Mod loaded | Last line | After load |
|---|---|---|---|
| bout402-hang | 17:45:13.225 | `[17:45:13.750] probe: armed (frame stats every 300 presents)` | 525 ms |
| bout403-hang | 17:50:04.430 | `[17:50:04.648] probe: armed (frame stats every 300 presents)` | 218 ms |
| bout404-hang | 18:10:46.393 | `[18:10:46.573] blood: the Blood option found (+0x1CF535B); ...` | 180 ms |
| good start   | 17:54:52.157 | (runs on: title at 17:55:00, play) | |

402 and 403 hold the same 498 lines; once the module list and the timestamps are taken out they
match the good start line for line, **except that every line from a thread started at the end of
`camera::Start` is missing**. In the good start those threads log within 1 ms of starting:

```
[17:54:52.388] camera: hooks at module+0xEF1D90 / +0xB2E6AC; ...     (start thread, after the threads are made)
[17:54:52.389] rigscan: off unless rig_scan.txt exists ...          (RigScanThread's first line)
[17:54:52.389] camera: head anchor boom=273.00 cm                    (ControlThread's first loop)
[17:54:52.389] calibrate: start: calibrated before ...               (autocal's thread)
[17:54:52.389] steady: ON (hook 1); ...                              (ControlThread)
```

In 402 and 403 the start thread goes on for another 10 ms (scan, enemy, the self-tests, the XR
thread's start, input's four inline hooks) and logs `probe: armed`, but none of `rigscan:`,
`camera: head anchor`, `calibrate:`, `steady:`, `foliage:` ever comes, and neither does the XR
thread's first line, which the good start logs 12 ms after `armed`:

```
[17:54:52.402] probe: armed (frame stats every 300 presents)
[17:54:52.414] xr: controller profiles: controller_profiles.txt; extensions on: none listed by the runtime
```

nor the game's D3D12 device (`device: D3D12CreateDevice succeeded` at +650 ms in the good start).
Nothing at all is logged afterwards, by any thread: threads already running stop too.

In 404 the start thread itself stops, inside the first hook of the blood feature. The good start
logs the next line 1 ms later:

```
[17:54:52.311] blood: the Blood option found (+0x1CF535B); ...
[17:54:52.312] blood: the blood request's amount and limits found, hooked (+0x9D6C2C)
```

That line comes right after `safetyhook::create_mid(base + 0x9D6C2C, ...)` (src/game/BloodGame.cpp
`Install`, the `hook` lambda, line ~568). So in 404 a `create_mid` call never returned.

402 also shows the start thread slowed down before the stop: 320 ms between
`gash: the blood record's layout ...` (13.400) and `headwear: the skinned palette binder found`
(13.720), against 24 ms in the good start; that stretch is hook creation.

`bout403-quick-exit.log` and `bout408-black.log` run well past this point (1,635 and 8,931 lines,
the device and the session made): a different issue, not this hang.

No older write-up of the hang was found in docs/ or TURNOVER-2026-12-18.md.

### What stops every thread at once

Every inline and mid hook (`safetyhook::create_inline`, `create_mid`, and their enable) goes
through `safetyhook::execute_while_frozen` (externals/safetyhook/safetyhook.cpp, the
`thread_freezer.cpp` part): it **suspends every other thread of the game**, patches, and resumes.
The vendored version (from before upstream replaced freezing with page-protection traps) had:

1. **No lock between freezes.** Two threads making hooks at the same moment each enumerate and
   `SuspendThread` the other's threads, each other included. When both suspend each other, neither
   ever reaches its resume pass: every thread either one had suspended stays suspended, which is the
   whole game. The log writer thread is one of them, so lines queued but not yet written are lost
   too (the log just stops).
2. **A resume pass that resumes every thread it can enumerate**, not the ones this freeze suspended:
   with two freezes overlapping, one resumes threads the other still needs frozen, and the other's
   loop then counts them as new, loops again, and so on.
3. Its stop test (`suspend_count != 0 && !first_run`) assumes it is the only freezer.

It was reproduced off the game: `tests/freeze_race_selftest.cpp` runs three threads freezing at once
(400 times each) while six workers spin. With the vendored code the test **never finished** (killed
at 120 s with no output; the main thread was suspended too). With the patch below it finishes in
seconds, three runs in a row, with no thread left suspended.

Thread starts and the loader lock make it worse: a new thread runs `DLL_THREAD_ATTACH` under the
loader lock before its own code. A thread suspended for good in that step holds the loader lock for
good, so every later thread start, `LoadLibrary` (the OpenXR runtime's, the D3D12 driver's) and
thread exit blocks too. That fits 402/403: the three new threads never ran a line, the XR thread
(the OpenXR loader loads the runtime first) never logged, and the game never made its device.

### Ranked causes

1. **Two hook-making freezes at once (most likely).** The mod makes hooks from several threads at
   start: the start thread (patterns, camera::Start's table, input::Start's four inline hooks right
   before `armed`), the camera's ControlThread (each feature's switch read makes its hooks there:
   `progression:`, `fast travel:`, `jump:`, `items:` ... in the good start at 52.427-52.445), and the
   game's own threads through the D3D12 hooks. Confirmed when: the next start logs
   `hooks: N thread freezes so far, M waited for another thread's` with M > 0 (the patch's counter:
   each M is a moment that hung or could have hung before).
2. **A freeze of the mod's against another program's** (a runtime, overlay or tool in the game that
   also suspends threads). The patch cannot serialise those. Confirmed when a hang still happens
   with the patch: the start-up watch's report then names the suspended threads, their start
   addresses (match them to the `module:` lines at the top of the log) and the loader lock's owner.
3. **A thread holding the loader lock and waiting on something else** (a DllMain waiting for a
   thread). The watch report names the owner; its start address says whose thread it is.

## The fix (commit on fix/startup-hang)

- **externals/safetyhook/safetyhook.cpp `execute_while_frozen`** (TsushimaVR patch, like the 12-09
  mid-hook patch): one freeze at a time in the process (a mutex), and each freeze suspends each
  thread once, keeps its handle in a fixed table (nothing allocated while threads are suspended:
  one may hold the heap's lock), and resumes exactly those threads. Freezing goes on pass after
  pass until a pass finds no new thread, as before. A thread waiting for the mutex can be frozen by
  the holder and is resumed by it; no freeze runs inside another, so no lock order changes.
  Counters: `safetyhook::freeze_stats()` (freezes, waits, the thread freezing now).
- **One log line at `probe: armed`**: `hooks: N thread freezes so far, M waited for another
  thread's (the last: thread A for thread B); one at a time, each resumes only its own`.
- **The start-up watch** (src/platform/StartupWatch.h/.cpp, started right after the log, before
  any hook): until the game's first frame reaches the headset (or 300 s), if no log line comes for
  10 s it writes one report straight to the file (`LogRaw`, so it works with the log's writer
  suspended): the launch stage, the loader lock's owner (PEB->LoaderLock), the freeze counters and
  the thread freezing now, then one line for each suspended thread, the loader lock's owner and the
  freezing thread, with its suspend count (NtQueryInformationThread ThreadSuspendCount, no
  suspending) and start address. It only reads: it never suspends, waits on or signals another
  thread. A new log line ends the quiet stretch, so a later stall is reported again.

Nothing is switched off and no frame rate changes.

## Tests

- `freeze_race_selftest`: three threads freezing at once; freezes while threads start and end;
  inside a freeze no worker moves; a thread suspended by someone else stays suspended after a
  freeze and runs once its owner resumes it. Vendored code: hung. Patched: 0 failures.
- `startup_watch_selftest`: the watch's decisions (when to report, when to stop, the lines).
- `mid_hook_race_selftest`, `driver_stack_hook_selftest` (both link safetyhook): 0 failures.

## What the next start should show

A good start, near the top and at `armed`:

```
startup watch: on (a quiet log for 10 s before the first frame in the headset: ...)
hooks: <N> thread freezes so far, <M> waited for another thread's (the last: thread <A> for thread <B>); ...
probe: armed (frame stats every 300 presents)
```

M > 0 on some starts confirms cause 1: those are the moments that could hang before. Starts
should no longer hang there; if one still does, the log ends with a `startup watch:` report, which
says whether threads are suspended (and whose), who holds the loader lock, and whether a freeze is
stuck in progress.
