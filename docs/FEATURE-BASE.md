# The feature base: one shape for every feature

**Status:** P0 and P1 built, 2026-12-10, branch `feat/feature-base`; P2 built the same day on
`feat/feature-base-p2`. All selftested, not yet tested in the headset. P3 to P8 are not started.
What changed from the design while building is under "As built" below.

**Goal:** new code inherits a base, or is registered into it. It is never wired into the hub by hand.
Decoupled, modular OOP, done in phases that each change no behaviour.

## Why

Today's numbers (main at 0.2.12):

- **The hub, `src/game/CameraProbe.cpp`, is 25,802 lines.** It drives about 110 features by hand:
  - about 45 `Install` calls in `Start()`, plus a separate hand-kept list of about 26 `Remove` calls in `Stop()`;
  - a 2,600-line control thread that reads 210 switch files;
  - the per-image block in `OnSetPose`, and the blend block in `OnSteadyBlend`.
- **`src/xr/HeadTracking.cpp` (9,170 lines) is a second hub,** on the XR thread.
- **No base class and no `virtual` anywhere.** Each feature is free functions plus static state.
  They hook in through four ad-hoc shapes: `Install/Remove`, `ReadSwitch(dir)` or `SetX/SetFile`,
  `NoteImage(...)` / `Step` / `Tick`, and `GameTick`.
- **Shared game state has several writers and no owner.** This caused yesterday's bugs:
  - **Story task graph:** written by StoryStamp, Overrun, Fortress, Tutorials and Occupation. Three of them check
    `storystamp::HoldsWorldRequests()` themselves. Occupation's own path doesn't check it.
  - **Fades:** written by StoryStamp and HeadTracking.
  - **One-shot pad presses:** about 10 writers.
  - **Time dilation:** this one already has a working arbiter, `clockslot` (Challenge, Mushin, InGameMenu).
    It is the model for the others.

The seams already exist. Almost every feature is split into `Foo.h`, logic with no game code that is
self-tested, and `FooGame.cpp`, the game side. The base class formalises the game side and leaves `Foo.h` alone.

## The design

```mermaid
classDiagram
    direction LR

    class Feature {
        <<abstract>>
        +Name() string_view
        +Switch() wstring_view
        +Install(InstallCtx) bool
        +Remove()
        +ReadSwitch(SwitchView)
        +OnImage(ImageCtx)
        +OnBlend(BlendCtx)
        +OnXr(XrCtx)
        +Health() FeatureHealth
    }
    class Registry {
        -Entry entries[]
        +Add(Feature*, Order)
        +InstallAll(InstallCtx)
        +RemoveAll()
        +ReadSwitches(dir)
        +Image(ImageCtx)
        +Blend(BlendCtx)
        +Xr(XrCtx)
        +OrderNames() list
    }
    class ImageCtx {
        <<snapshot>>
        +bool gameplay
        +bool menu
        +bool cutscene
        +CameraKind kind
        +uintptr_t jin
        +uint64 nowMs
    }
    class Arbiter~Resource~ {
        <<template, pure, self-tested>>
        +Ask(owner, priority, untilMs) Lease
        +Release(Lease)
        +Owner() Owner
        +Allows(owner) bool
    }
    class TaskGraphGate {
        +Request(owner, task, state) Verdict
        +Hold(owner, untilMs) Lease
    }
    class FadeArbiter
    class PadPressArbiter
    class ClockSlot {
        <<exists: clockslot>>
    }

    Feature <|-- StoryStampFeature
    Feature <|-- TutorialsFeature
    Feature <|-- OverrunFeature
    Feature <|-- FortressFeature
    Feature <|-- HeadwearFeature
    Feature <|-- MoreFeatures : about 110 more
    Registry o-- Feature : runs in fixed order
    Registry ..> ImageCtx : builds once per image
    Arbiter <|-- TaskGraphGate
    Arbiter <|-- FadeArbiter
    Arbiter <|-- PadPressArbiter
    Arbiter <|-- ClockSlot
    StoryStampFeature ..> TaskGraphGate : Hold during the spirit start
    TutorialsFeature ..> TaskGraphGate : Request
    OverrunFeature ..> TaskGraphGate : Request
    FortressFeature ..> TaskGraphGate : Request
    TaskGraphGate ..> Occupation : the one call to the game
```

### `Feature`: the base class (`src/feature/Feature.h`)

- **Every hook is a virtual with an empty default.** A feature overrides only the hooks it uses.
  - `Install(ctx)` / `Remove()`: hooks and byte checks. `Remove` is called for everything `Install` installed,
    so no list is kept by hand.
  - `ReadSwitch(view)`: on the control thread every 500 ms. `SwitchView` wraps `switches::` for this feature's
    file: present, on, text, and word lookups.
  - `OnImage(ctx)`: on the game thread, once per main-view image. It replaces `NoteImage`, `Step` and `Tick`.
  - `OnBlend(ctx)`: on the game thread, the volume-blend hook. It replaces `GameTick`.
  - `OnXr(ctx)`: on the XR thread.
  - `Health()`: whether it is installed and active, with its last error. The debug panel lists these, so the logs
    can show why a feature didn't run.
- **The contexts are read-only snapshots, built once per call by the hub.**
  - Features stop working out `gameplay`, `menu` and `cutscene` for themselves.
  - Today about 15 features each take their own mix of `NoteImage(gameplay, menu, cutscene)`.
- **Threading rule:** `ReadSwitch` writes to atomics or a mutex-guarded config, and `OnImage`/`OnBlend` read them.
  That is the pattern today, now in one place.

### `Registry`: one ordered table (`src/feature/Features.cpp`)

- **One line per feature, in an explicit table. No static self-registration.** This matches AGENTS.md:
  "per-item data in one table". The order is deterministic, with no static-initialisation-order surprises.
- **Ordering is data:** the table's order is the run order. Today's comments, such as "enemydefend before
  fakeattack, fakeattack before hitlog", become `after` fields, and a selftest checks them.
- **`OrderNames()` and a golden test:** a selftest pins today's exact call order. Every migration phase must keep
  it identical. That is how each phase is proven to change no behaviour.
- **A feature added later is one class plus one table row.** The hub isn't touched.

### `Arbiter<Resource>`: one owner per shared thing (`src/feature/Arbiter.h`)

- **Pure logic, header-only, self-tested.** It generalises `clockslot`: an owner asks with a priority and an
  expiry, gets a lease, and releases it.
- **`TaskGraphGate` wraps `occupation::RequestState`/`RunRequests`, the single funnel to the game.**
  - StoryStamp holds the gate for the whole spirit start.
  - Every other writer asks through the gate and gets `Granted`, `Queued` or `Refused(reason)`, logged.
  - The four `HoldsWorldRequests()` checks go away. Occupation's own path gets gated too.
  - This closes the class of bug that pushed the story forward during the prologue and rolled Jin back to his
    teens.
- **`FadeArbiter` and `PadPressArbiter` come later.** They follow the same pattern for fades and one-shot presses.

### What stays the same

- `Foo.h` logic files and their selftests are unchanged.
- `FooGame.cpp` keeps its free functions during migration. The `FooFeature` class calls them, and then they are
  folded in.
- Switch files, ShippedDefaults, the launcher and `uninstall.ps1` registration are unchanged.
- **Layer rule:** the `feature/` layer may depend on `core/` and `platform/`, and features depend on `feature/`.
  The hub depends only on the Registry. Nothing in `Foo.h` depends on `feature/`.

## As built (P0 and P1)

- **Files.** `src/feature/Feature.h` (the base and the contexts), `Registry.h/.cpp`, `Arbiter.h`,
  `TaskGraphGate.h` (pure decisions), `Features.h/.cpp` (the hub's one table, `feature::Table()`).
  The gate's game side is `src/game/TaskGraphGateGame.h/.cpp` (`tsv::taskgate`), so `feature/` stays
  free of game code, as the `Foo.h` / `FooGame.cpp` split elsewhere.
- **The hub calls the table after its own hand-wired calls** in each place: `Start()` (after the last
  `Install`, before the threads), `Stop()` (last), the control thread's switch block, `OnSetPose`'s
  per-image block, and `OnSteadyBlend`. `OnXr` is not called yet: the XR hub moves in P6.
- **The table has one row in P1:** `taskgraphgate`, for its health. No feature logic moved.
- **The golden order test** (`feature_order_selftest`) reads `CameraProbe.cpp` and pins today's
  installs, removes, switch reads, per-image calls and blend calls, and the table's rows.
  A phase that moves a call updates that list and the table together.
- **Arbiter** takes the clock as an argument (`Ask(owner, priority, nowMs, untilMs)`). A lease is
  renewed by asking again, and lapses at `untilMs`.
- **TaskGraphGate: where the hold begins and ends.** The story stamp holds the gate on exactly the
  condition `HoldsWorldRequests()` already had, so nothing waits longer or shorter than before:
  - **begins** when the spirit start is armed (a new game in the mod's save, settled), or when a
    stamp starts (`at_start`);
  - **ends** when the spirit start's sequence is done (after the fade back in and its summary) and
    the stamp is done, at the title, or when `story.txt` drops `stamp`.
  - It is renewed each image and lapses 60 s after the last renewal (`taskgate::kHoldLeaseMs`).
- **Two checks, both through the gate.**
  - `taskgate::Allows(writer)` is the pre-check before a batch. It replaces the hand-written
    `HoldsWorldRequests()` checks in Fortress, Overrun and Tutorials, and is new for Occupation's
    `crunch_occupy`, which now stays due after a load until the gate is free.
  - `taskgate::RequestState/RunRequests(writer, ...)` gate every single write, including
    Occupation's own `CallRequest`/`CallProcess` path (`taskgate::Admit/AdmitRun`). A write by
    another writer during a hold is refused and logged once per kind and hold. This is the fix: a
    batch already under way when the hold starts can no longer slip into the stamp's queue run.
  - The stamp's tutorials pass under the black (`tutorials::PassNow`) writes as the stamp.
- **Queued is built and selftested, but no writer uses it yet.** A queued write keeps a runtime task
  pointer that belongs to one load, so replaying it after the hold could land in another world. The
  pure gate tags each queued write with an epoch and drops other epochs at `TakeQueued`; the game
  side needs a trusted load counter before any writer opts in.
- **`HoldsWorldRequests()` stays** as a query: the world look's gate reads it, with `SpiritStartDone()`.
- **`tsv_selftest(name [SOURCES ...] [SOURCE_DIR])`** builds the new tests; `block_selftest` and
  `swing_selftest` use it too. The other blocks are unchanged.

## As built (P2)

- **21 features moved into 21 table rows** (22 rows with the gate). Each row is a small
  `TableRowFeature` class at the end of the feature's own `FooGame.cpp`, reached through
  `foo::TableRow()` in `FooGame.h`. It calls the feature's existing free functions with the same
  arguments. No feature's internals changed.
- **What the hub lost:**
  - On the control thread, 16 hand-written reads became one `feature::Table().ReadSwitches(g_dir)`:
    `cutsceneskip::ReadSettings`, then `ReadSwitch` for skipseek, skipprobe, seamless, mainmenu,
    occupation, fortress, overrun, gear, systemicdump, jinbuffs, storyprobe, storystamp, tutorials,
    placejin and combatfxprobe.
  - In `OnSetPose`, 18 per-image calls became one `feature::Table().Image(image)`: `NoteImage` for
    cutsceneskip, mainmenu, seamless, occupation, fortress, overrun, battlefield, worldlook,
    legendsworld, fightblur, systemicdump, storyprobe, storystamp, tutorials, placejin and
    combatfxprobe, plus `challenge::GameThreadStep` and `gamesound::Tick`.
- **Rows the brief did not name.** `challenge::GameThreadStep` and `gamesound::Tick` sat between
  the migrated image calls. Their rows have only `OnImage`. They became rows because otherwise one
  table call could not keep the order. `skipseek::OnScriptedPose` stays in the hub: it runs before
  the camera's kind is known, and for a scripted main view only.
- **One row holds two features: `seamless+mainmenu`** (in `MainMenuGame.cpp`). The two run in
  opposite orders on the two threads:
  - the switch reads go seamless first, because `main_menu.txt`'s read uses it;
  - the images go the menu first, because it takes the seamless boot's load.

  No pair of separate rows can keep both orders, so the row makes both calls in the old order.
- **The image context gives each row what the hub passed it before:**
  - `gameplay`: `kind == Player`;
  - `menu`: `Scripted && site == kMenuReturn`;
  - `cutscene`: `Scripted && site != kMenuReturn`;
  - `kind` is never `Other` at that point.

  The snapshot is now built before the first row instead of after the last call.
- **The table is installed before the SetPose hook goes in, no longer after the hand installs.** A
  row runs only once it is installed. The calls it carries ran from the first image the hook saw,
  so they must not skip the images in between. The installs P3 moves in will need their own place
  in this order.
- **`after` fields:** fortress and overrun come after occupation (its funnel), legendsworld after
  worldlook (its gate), storystamp after storyprobe, and tutorials and placejin after storystamp
  (the stamp drives them).
- **How the golden test proves the order did not change.**
  - The hub's two regions now pin a single table call each.
  - `TestEffective` reads each row's class from its file and expands that call into the rows'
    calls, with their arguments.
  - It normalises the hub's old argument expressions and the rows' context fields to the same
    words.
  - It checks the result against the pre-P2 sequence, call for call. The same binary, run on the
    pre-P2 tree, passes the same `effective:` checks.

## Migration phases

**Rules for every phase:**
- No behaviour change.
- The golden order test passes.
- All selftests pass.
- A flat boot smoke check: the log's feature list matches the previous build's.
- One PR per phase or two, merged through Sentinel.

| Phase | What moves | Why this order |
|---|---|---|
| P0 | `Feature`, `Registry`, `Arbiter`, the contexts, the golden order test, a `tsv_selftest()` CMake helper | The base, with nothing migrated yet |
| P1 | **TaskGraphGate**, and the 5 task-graph writers ask through it | Yesterday's bug class, and the highest value |
| P2 | The ~15 `ReadSwitch` + `NoteImage` features (story, menus, world look, battlefield…) become `Feature`s | They already have the right shape, so the risk is lowest |
| P3 | `Install`/`Remove` (about 45) moves into the Registry, and `Stop()`'s hand list goes away | Nothing can be left un-removed |
| P4 | The `OnSteadyBlend` features (fightblur, worldlook, sunshine, mushin, legendsworld, chihomura, grasstouch) | A small, self-contained block |
| P5 | The combat steps in `OnSetPose` (realhit, dismember, gash, ragdoll, weapons, horde…) | Ordering matters, so the `after` fields go in here |
| P6 | The XR-thread hub in HeadTracking (seamless, menus, fade, debug panel), plus `FadeArbiter` and `PadPressArbiter` | A second thread and a second hub |
| P7 | Switches the hub parses for features (tanto, dualwield, sneak, finder, eyeanchor…) move into each feature's `ReadSwitch` | The control thread shrinks by its largest share |
| P8 | Glue that exists only as a header inside the hub (reins, bow grips, lean body…) gets its own `FooGame.cpp` + Feature | The hub ends as a thin driver |

**Order of the next phases:** P0 and P1 come first. After them, a new feature already plugs into the base, and the
gate fixes the known bug class. P2 to P8 then go one at a time, without blocking feature work.

## Today: yellow to green

The README has **61 🟡, 1 🔧 and 51 ✅**. Because the refactor changes no behaviour, the green pass and the
refactor can run side by side.

1. **Fix what we already know is wrong before the test:**
   - the 🔧 cutscene skip into the spirit start: read the ride task;
   - the HUD red flash;
   - the Mushin README wording, which doesn't match the code's default mode;
   - STATUS.md's stale roadmap ("no VR HUD");
   - the UML section 4 out-of-date items: war scale x9 and Oni 4x6.
2. **One test sheet, grouped by area, for one exhaustive headset run at the end of the day:**
   view/HUD, body and movement, weapons, combat, hand-to-hand, skills and Jutsu, world and enemies, gadgets and
   loot, riding and input, story and menus.
3. **Turn each item green from the recording and the log.** Anything that fails becomes a fix, not a yellow.
