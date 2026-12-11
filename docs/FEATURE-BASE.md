# The feature base: one shape for every feature

**Status:** P0 and P1 built, 2026-12-10, branch `feat/feature-base`; P2 built the same day on
`feat/feature-base-p2`; P4 and then P3 the same day on `feat/feature-base-p34`; P5 the same day on
`feat/feature-base-p5`; P6 the same day on `feat/feature-base-p6`; P7 the same day on
`feat/feature-base-p7`. All selftested, not yet tested in the headset. P8 is not started.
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
        +OnBody(BodyCtx)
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
        +Body(BodyCtx, BodyPoint)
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
- **`FadeArbiter` and `PadPressArbiter` (P6).** They follow the same pattern for fades and one-shot
  presses. The pad's is an observer for now: see "As built (P6)".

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
  so they must not skip the images in between. P3 gives the installs it moved in their own places
  (install stages, below).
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

## As built (P4)

- **OnSteadyBlend's seven feature calls moved into rows.** fightblur, worldlook and legendsworld
  reuse their P2 rows; sunshine, mushin (wind, then storm), chihomura and grasstouch are new rows
  with only `OnBlend`.
- **The blend has two table calls, `BlendFirst` and `Blend`.** fightblur's watch ran first, while
  the set was still the game's own, before the hub's `SteadyDiagnose` and `FoliageBlend`. Those two
  stay in the hub (they are the hub's, not features). A new hook, `Feature::OnBlendFirst`, runs in
  the first call; fightblur is its only row. Everything else runs in `Blend`, after the foliage.
- **The `BlendCtx` carries exactly what the hub passed:** `owner`, `set`, `cutscene`, and
  `xrActive` (fightblur's `xr::Active()`). It is built once, before the first call. `xr::Active()`
  is now read once per blend, not twice; it is an atomic load.
- **Table order.** sunshine and mushin sit between worldlook and legendsworld; chihomura and
  grasstouch after legendsworld. `after`: sunshine after worldlook, mushin after sunshine,
  legendsworld after mushin. No new row has a switch or image hook, so those orders are unchanged.
- **Proof.** The golden test pins the hub's blend region (`LooksLikeSet`, `xr::Active`,
  `BlendFirst`, `SteadyDiagnose`, `FoliageBlend`, `Blend`). `TestEffective` expands each table
  call into the rows' calls for its hook and checks the pre-P4 sequence, with the hub's own two
  calls in their place and every argument. The same test binary passes that check on the pre-P4
  tree.

## As built (P3)

- **All 42 installs in `Start()` and all 26 removals in `Stop()` moved into rows.** 38 new rows;
  gear, sunshine, chihomura and grasstouch gained `Install`; chihomura, grasstouch, jinbuffs,
  systemicdump and combatfxprobe gained `Remove` (the last three never had an install in `Start()`).
  `Stop()` is now one `feature::Table().RemoveAll()`. Every `Install` today returns void, so
  every row's `Install` returns true. A row that says no is logged by name
  (`features: X: NOT installed`) and its other hooks do not run.
- **Features with no `Remove` before have none now.** No removal was added: smokeatpoint, movesolve,
  mushinloco, Mushin's layers and storm, sunshine, syncstereo, upscale, damagepower, hitskill, gear,
  equipment, dismember, blood, gash, headwear, arrows, ghostclones, jutsu.
- **Install stages.** The hub's own hooks sit between the installs, so one table call could not
  keep every install at its place. `Order::stage` (`Feature.h InstallStage`) names the point, and
  the hub calls `InstallTable(base, stage)` at each one:

  | Stage | Where in `Start()` | Rows |
  |---|---|---|
  | `BeforeHooks` | before the SetPose hook (P2's place) | every row with no install of its own |
  | `AfterArrowCounts` | after the bow's arrow-count hooks | infiniteresolve, noglints |
  | `AfterGadgetCounts` | after `CountPath()`, before the grass and blend hooks | smokeatpoint, chihomura, grasstouch, legends |
  | `AfterBlendHook` | after the grass and volume-blend hooks | mushinlayers, movesolve, mushinloco, mushinstorm, sunshine, syncstereo, upscale |
  | `AfterSwordTimer` | after the near-plane and sword-timer hooks | groundray … sneaknotice (29 rows) |

  Install order is by stage, then table order. Every other hook still runs in table order.
- **Mushin has three rows.** The hub installed Mushin's layers, then movesolve and mushinloco,
  then Mushin's storm, then sunshine. The blend runs sunshine before Mushin's wind and storm. One
  row per feature cannot keep both orders, as with P2's seamless+mainmenu. So `mushinlayers`
  (`MushinLayers.cpp`) and `mushinstorm` (`MushinStormGame.cpp`) are install-only rows before
  sunshine, and `mushin` (`Mushin.cpp`) is the blend row after it.
- **Rows that gained a later stage keep their timing.**
  - gear's switch read runs on the control thread, which starts after the last stage.
  - chihomura and grasstouch are installed before the blend hook goes in.
  - sunshine is installed after the blend hook, so the table skips its `Tick` until then. Its
    `Tick` returned at once with no base before its `Install`, so nothing is lost.
  - gear moved down the table to the combat block. No row between overrun and it reads a switch,
    so the switch order is unchanged (the golden test checks this).
- **`after` fields** from the hub's comments: enemydefend before fakeattack, and fakeattack before
  hitlog. Two more record dependencies the removals rely on: foreignweapon after enemyweapons, and
  enemydefend after enemydodge.
- **The removal order changed, on purpose.** The old hand list ran roughly in install order. The
  table removes in the reverse of the install order, as `Feature.h` promised. The set is the same
  26, none added and none lost. Why the new order is safe:
  - **Shared hook sites.** Among these features only one site is hooked by two: +0xA7B0D0,
    realhit's solo fire and fakeattack's react-ability probe. fakeattack checks the bytes first, so
    the two are never installed together. enemydefend and fakeattack's response hook share a
    function, at different addresses (+0xA7DD5B, +0xA7DD30). Unhooking order cannot matter for any
    of them, and last-in-first-out is the safe order for stacked hooks anyway.
  - **Removals that call each other.** foreignweapon's removal gives a taken weapon back through
    `enemyweapons::SetTaken`: it still runs before enemyweapons' removal, as before. enemydefend's
    removal clears its watcher in enemydodge: it now runs before enemydodge's removal, so the
    watcher goes before the hook that calls it (before, it went after).
  - **Threads.** standoff and combatfxprobe join their own threads, and nothing else waits on them.
  - **Everything else** only drops its own hooks and flags. `Stop()` runs only at shutdown, after
    the control and rig threads have stopped, as before.
- **Proof.** The golden test pins the five `InstallTable` calls in order, and pins that the hub has
  no install of its own left.
  - `TestEffective` expands each call into its stage's rows' `Install` calls. It checks the result
    against the pre-P3 sequence of `Start()`: all 62 calls, including every `safetyhook::create_mid`
    with its site, `CountPath()`, and every install with its arguments (fakeattack's and standoff's
    switch reads included).
  - `RemoveAll` expands into the rows' `Remove` calls in reverse install order, pinned. A second
    check shows the set equals the old hand list.
  - The same binary, run on the pre-P3 tree, passes the start check and the same-set check. It
    fails only the pinned new removal order.

## As built (P5)

- **OnSetPose's combat and body steps moved into rows**: `seamless::GameTick`, the hit log's
  `Sample`/`WatchTags`/`AimScan`, `arbiter::Update`, `realhit::Update`, `dismember::Step`,
  `gash::Step`, `deathprobe::Step`, `ragdoll::Step`, `enemyweapons::Step`, `foreignweapon::Step`,
  `blockhit::LogSparks`, `enemies::HordeTick` and `legends::Tick`. Each is the row's `OnBody`,
  with the same arguments. The nested ticks inside RealHit, MoreEnemies and HitLog stay where
  they are (they are inside the features).
- **A new hook, `Feature::OnBody(const BodyCtx&)`, at four points.** The hub's own body code
  sits between the steps, so one table call could not keep the order (as P4's `BlendFirst`).
  `Order::body` (`Feature.h BodyPoint`) names the point, and the hub calls
  `feature::Table().Body(body, point)` at each one; within a point, table order.

  | Point | Where in OnSetPose | Rows |
  |---|---|---|
  | `AfterJin` | after `ReadJin` | seamless+mainmenu (`seamless::GameTick`) |
  | `AfterDash` | after the hub's `DashGround` | hitlogsample, arbiter, realhit |
  | `AfterGadgets` | after the hub's `ThrowReleasedGadgets` | dismember, gashwipe, deathprobe, ragdoll, enemyweapons, foreignweapon, blockhit |
  | `AfterGaze` | after the hub's `FollowSteps` and `GazeHeading` | enemies, legends |

- **What stays in the hub:** `ReadJin`, `DashGround`, `ThrowReleasedGadgets`, `FollowSteps`,
  the gaze heading and the horse's steer. They are the hub's own body code, not features. The
  values the steps take are still worked out by the hub.
- **The `BodyCtx` carries exactly what the hub passed:** `jin` (`jinKnown ? jin : 0`), `ignore`
  (as is), `onFoot`, `twoHands`, `tickMs`, `bodyHero`, `eye` (`centre + 12`) and `gaze`. Each is
  set just before the first point that uses it. `tickMs` is `GetTickCount64()` read after
  `ThrowReleasedGadgets`, where dismember's call read it. `twoHands` is read after `DashGround`,
  as before, but now before the hit log's and the arbiter's steps instead of after them (a few
  microseconds). Its atomics are written only by the hub's pose code, never by those steps.
- **New rows.** The table order is the run order of every hook, so three steps needed a place
  of their own (as P3's Mushin rows):
  - `hitlogsample` (`hitlog::SampleRow`, HitLog.cpp): the hit log's install row comes after
    fakeattack's, but its samples run before the arbiter and realhit.
  - `gashwipe` (`gash::WipeRow`, GashGame.cpp): gash's install row comes after blood's, but its
    step runs right after dismember's.
  - `arbiter` (`arbiter::TableRow`, CombatArbiter.cpp): the arbiter had no row.

  These three have only `OnBody` and no install stage (`BeforeHooks`), so no other hook's order
  changes.
- **The legends row moved** down the table, after enemies: the horde's step runs before the
  Legends enemies'. Its install stage is `AfterGadgetCounts`, where it stays last, so its install
  and removal order are unchanged. It has no other hook.
- **`after` fields:** realhit after arbiter (the arbiter decides who has Jin's body before the
  swing path asks it), foreignweapon after enemyweapons (its step reads enemyweapons' `take`, as
  well as the P3 removal reason), and legends after enemies.
- **When a step starts running.** A row runs only once installed. realhit, dismember,
  deathprobe, ragdoll, the weapons, blockhit, enemies (AfterSwordTimer) and legends
  (AfterGadgetCounts) are installed after the SetPose hook goes in. Before P5 their steps ran
  from the first image the hook saw. `Start()` runs in the probe's setup, before the game's
  first frame (`Probe.cpp`, with the splash skip), so no image falls in between. Also, all but
  `realhit::Update` and `blockhit::LogSparks` return at once before their own install (their
  installed or ready flags, or nothing pending).
- **Proof.** The golden test pins the hub's body region (the four `Body` calls, `DashGround`,
  `ThrowReleasedGadgets`, `FollowSteps`, `GazeHeading`). It also checks that each `BodyCtx` field
  is written once, before its point and after the hub code it was read after.
  - `TestEffective` expands each `Body` call into its point's rows' `OnBody` calls. It checks the
    pre-P5 sequence: all 19 calls with every argument, normalised to the same words
    (`jinKnown ? jin : 0` and `c.jin` as `jin`, and so on).
  - A row's class can be named in the test's file map (`HitLog#SampleRowFeature`) when its file
    holds two rows.
  - The same binary, run on the pre-P5 tree, passes every `effective:` check, the body included.
    It fails only the new pins: the hub's body calls, the snapshot's writes, the table's rows and
    `BodyPoint`.
  - `feature_registry_selftest` checks `Registry::Body`: only that point's installed rows run, in
    table order, and a later-stage row waits for its install.

## As built (P6)

- **The XR thread's feature calls moved into rows.** In `HeadTracking.cpp`'s `ThreadMain`,
  `seamless::XrTick`, the fade's `FullBlack()` check and `debugpanellayer::Update` are now the
  `OnXr` of three new rows: `seamlessxr` (`seamless::XrRow`, SeamlessBootGame.cpp), `fade`
  (`fade::TableRow`, xr/Fade.cpp) and `debugpanel` (`xr::debugpanellayer::TableRow`,
  DebugPanelLayer.cpp). They have no other hook.
- **Two points, `XrPoint`** (`Feature.h`), as P5's body points: the hub's own frame code sits
  between. `Order::xr` names a row's point; `Registry::Xr(ctx, point)` runs that point's rows.

  | Point | Where in the frame | Rows |
  |---|---|---|
  | `AfterViews` | the eyes' views chosen (native stereo, pairs), before the black cover and the render | seamlessxr, fade |
  | `AfterEndFrame` | after `xrEndFrame` and `StarveTick` (the next `xrWaitFrame` absorbs it) | debugpanel |

- **The `XrCtx` carries exactly what the hub passed:** `projection` (`showVr && !diagnosticView`),
  `bDown` (`g_actionsReady && BoolState(g_bAction, ...)`), `canFade` (`vignette::Ready()`), read
  in the same place and order, and, after the end frame, the debug panel's six `Frame` fields.
  The rows' answers come back through `XrCtx::out` (`XrFrameOut`): the seamless boot's `cover`
  and `hud` (seamless::Frame's defaults when no row writes them), and `fadeBlack`. The fade row
  asks `FullBlack()` only when the boot's black is not on, as `!boot.cover && FullBlack()` did
  (it has no side effect either way).
- **What stays in the hub:** the layers (`debugpanellayer::Layer`, `mainmenuxr::InGameLayers`,
  `mainmenuxr::Layers`) and `ingamemenu::GameMenuScreen()`. They are queries that build the
  frame's OpenXR layers or decide `showVr`; they return XR structs the hub composes, so they are
  the hub's frame code, not steps. The input path's `vrmainmenu`/`ingamemenu::XrUpdate` (inside
  `PollActions`, they rewrite the pad) and the session's `Init`/`Destroy` calls also stay: P8.
- **A new install stage, `XrThread`, installed by `xr::Start`** before the XR thread starts.
  These calls ran in every XR frame before, whether the camera hooks went in or not (an
  unsupported game build starts the XR thread without `camera::Start`). `camera::Start` runs
  first, on the same thread, so the table's install list is never touched by two threads. The
  table removes them at the camera's `Stop()`, after `xr::Stop()` joined the XR thread; they
  have no `Remove`.
- **Thread rule:** `OnXr` runs on the XR thread only, at its two points. A row with `OnXr` must
  not touch the XR session from another hook.
- **Proof.** The golden test now also reads `HeadTracking.cpp`. It pins the frame's sequence
  (`vignette::Ready`, the two `Xr` calls among `MakeBlackCover`, `RenderTestPattern`, the three
  layer calls, `xrEndFrame` and `StarveTick`), each `XrCtx` write (once, before its point, and
  the panel's after `xrEndFrame` and `StarveTick`), the rows' field copies, the install before
  the thread, and that the table's `Xr` is called nowhere else. `TestEffective` expands the two
  points into the rows' `OnXr` calls and checks the pre-P6 sequence with every argument. The same
  binary, run on the pre-P6 tree, passes that `effective:` check; it fails only the new pins.

### FadeArbiter (`src/feature/FadeArbiter.h`, applied by `xr/Fade.h OwnedFader`)

- **Who fades today:** only the story stamp's spirit start (`StoryStampGame.cpp`: one
  `ToBlack` at the fade out, one `FromBlack` at the fade in). `HeadTracking.cpp` only reads the
  fade (`Now`, `FullBlack`, `Wanted`); the seamless boot's black is its own (`seamless::`), not
  through `fade::`. So nothing in today's code is refused.
- **Owners and priorities:** `SpiritStart` (100), `Mod` (10, `fade::ToBlack`'s default).
  `ToBlack(who)` is granted when the fade is free, lapsed, `who`'s own (a renewal) or held by a
  lower priority; refused otherwise. `FromBlack(who)` is granted when `who` holds it (and frees
  it) or it is free; refused while another owner holds it, so a FromBlack can never lift
  another owner's black, even by naming its reason.
- **A higher owner takes over without a gap:** its reason is added first, then the pushed-out
  owner's reason is dropped, so the level never moves. The pushed-out owner's later `FromBlack`
  is refused.
- **The hold lapses** 120 s after the last `ToBlack`, the fader's own safety cap
  (`kMostHoldMs`; a `static_assert` keeps them equal).
- **Logs:** a refusal is logged once per (owner, ask) and holder (`fade: ToBlack from ... REFUSED:
  ... holds the fade`); a take-over is logged each time.
- **The spirit start is unchanged:** `fade_arbiter_selftest` runs its sequence (fade out, the
  stamp, dismount and place under the black with no fade asks, fade in) through the arbitrated
  fader and the plain one, and the level is the same every 50 ms. Both of its asks are granted:
  the fade is free at the fade out (nothing else asks), and its own at the fade in. If the
  sequence outlives 120 s, the fader's cap has already let the black go (as before), and the
  late `FromBlack` finds the fade free and is granted.

### PadPressArbiter (`src/feature/PadPressArbiter.h`): an observer

- **Every one-shot press now names its part** (`input::PressWho`, a defaulted last argument):
  `PressA/B/Start/Back`, `PressAttack`, `LetGoOfLbThenPressAttack`, `HoldLeftShoulder`,
  `ReleaseThenHoldLeftShoulder`, `HoldY`, `PressRightTrigger`, `PressDpadUp/Down/Right`. The
  callers: BlockHit, the thatch hop, the blade wipe and the crouch keeper (CameraProbe.cpp and
  ViGEmGamepad.cpp's `ToggleCrouch`), CutsceneSkip, InGameMenu, GameMenu (progression),
  PromptStop, MainMenu, Mushin, RealHit, StoryStamp and the map scroll (HeadTracking.cpp).
- **No conflict was found that is certain in today's code.** The pairs that could meet (prompt
  stop's auto A and progression's or the title menu's A; another part's X under BlockHit's LB)
  are kept apart by when they run (play, a game menu, the title), not by anything shared. So,
  as agreed, it is an **observer**: it never blocks a press and press behaviour is unchanged.
- **How it decides an overlap:** buttons are grouped by what they mean together (`Menu`: A, B,
  START, BACK, D-pad up and down; `Guard`: LB and X, since X does nothing under LB; Y, RT and
  D-pad right alone). Each group is one `Arbiter` lease, held by the latest presser until its
  press ends plus 150 ms. A press while another part holds the group is an overlap: logged as
  `pad press: OVERLAP: <who> pressed <button> (<ms>) while <other>'s <button>, pressed <n> ms
  ago, was still on`, with what an enforcing arbiter would do by the owners' priorities
  (`wouldRefuse`), at most one line per pair of parts each 5 s (the rest counted). A part's own
  presses never overlap.
- **Next:** if the headset logs show real overlaps, turn the observer's `wouldRefuse` into a
  refusal for that pair only.

## As built (P7)

- **The control thread's reads on behalf of features moved into 34 rows' `ReadSwitch`.** Every
  `foo::SetX(switches::SwitchOn(g_dir, L"x.txt"))` and `foo::SetFile(exists, text)` block (and
  the like) whose feature has a row: blockhit, realhit, roommove, damagepower, hitskill,
  dismember, deathprobe, ragdoll, enemyweapons, blood, gash, headwear (`Poll`), enemydodge,
  enemydefend, enemyreaction, fakeattack, arbiter, standoff, challenge, mushin, sunshine,
  legendsworld, fightblur, movesolve, chihomura, grasstouch, legends, attackers, enemies,
  infiniteresolve, noglints, arrows, hitlog and equipment (`ReadSwitch`). The code moved as it
  was, `g_dir` now `v.Dir()`: the same files, the same values, the same thread.
- **24 new points, `SwitchPoint`** (`Feature.h`), as P5's body points: the hub's own reads sit
  between the features' reads. `Order::reads` lists a row's points (P2's place, `AfterViewNear`,
  when it names none); `Registry::ReadSwitches(dir, point)` runs that point's rows in table
  order, and `SwitchView::Point()` tells a row with several points which one it is (a `switch`
  over the point, one `case` each). Where the hub had no code of its own between two features'
  reads but the next feature's row comes earlier in the table (realhit, then roommove, then
  realhit again), the next read gets a point of its own, so the order of every read is exactly
  the old one. realhit reads at 8 points, blockhit at 6, mushin at 3.
- **The hub now makes 25 table calls on the control thread**, in `SwitchPoint` order, each with a
  comment naming the files and rows it reads.
- **Special cases, all in the old order:**
  - ragdoll.txt and enemy_weapons.txt were one loop in the hub; each row now reads its own file
    (ragdoll's row first, as the loop did). death_probe.txt and death_anims.txt stay one loop,
    in deathprobe's row.
  - recoil.txt is blockhit's, and its row still tells the hit log (`hitlog::WatchBlocks(on)`), as
    the hub did with the same read.
  - infinite_resolve.txt's `TopUp` takes the game's base, which the row keeps from its `Install`
    (the same value as the hub's `g_mainImageBase`).
  - The parry kick's log and its `static` last value moved with it into realhit's row; challenge's
    once-only note about the retired standoffs.txt moved into challenge's row.
- **When a read starts running.** A row runs only once installed. Every row is installed before
  `Start()` starts the control thread, and `Start()` returns before the thread when the camera
  hooks fail, as before; the rows are removed only at `Stop()`, after the thread has stopped.
- **What stays in the hub (the P8 list).** The hub's own code reads these, so they move with
  their glue in P8, not here:
  - configs parsed into hub globals that the hub's body code reads: steady_render.txt,
    foliage.txt and grass_detail.txt, weapon_finder.txt (`g_finderConfig`), sword_curve.txt,
    sword_weight.txt, force_pull_speed.txt, auto_center.txt, ride_camera.txt,
    shadow_distance.txt, camera_legacy.txt, eye_sphere_hide.txt, eye_anchor.txt, sneak.txt
    (`g_sneak`; `sneak::SetNotice`/`SetRunCrouch` ride on the hub's parse), lean_body.txt,
    anchor_bubble.txt, collar.txt, body_cull.txt, eye_offset.txt, blade_wipe.txt, scabbard.txt,
    hand_to_hand.txt, tanto.txt with dual_wield.txt, grab_prefer.txt, grab_system.txt and
    tanto_probe.txt, first_person_cameras.txt, infinite_arrows.txt (the hub's count hooks),
    no_katana.txt and `ApplyKit`, room_scale.txt (`roommove::SetStrict` rides on the hub's
    parse), cutscene_pov.txt, view_near.txt, cutscene_arms.txt, and the hub's on/off flags
    (no_block_effects, bow_bend, the reins, fingers, the body and horse toggles, and so on);
  - reads for code with no row yet: the recorder (`capture::`: eye_tag, controller_overlay,
    window_sparks), kage_kubi.txt, iai.txt, oni.txt (`onigroups`), and the XR thread's settings
    the hub hands over (`xr::`: stereo toe and IPD, haptics.txt, the bow's files, map_scroll,
    torso_gadgets, ride_steer, reach);
  - `mushin::SetUnlocked(true)`: not a read.
- **HeadTracking.cpp's 18 reads all stay.** They run on the XR thread, each behind its own 1 or
  2 s timer (xr_game_queue, horse_call, reins, rein_mount, the auto- and sprint files,
  hand_interact, the turn and comfort files, combat_fx for the pulse, no_vr_menu, prayer_pose,
  jutsu and hand_signs, proj_test, proj_slice1, debug_overlay, training_mode, no_floating_ui).
  `ReadSwitch` runs on the control thread, so moving any would change its thread and timing,
  and none belongs to the three XR rows (seamlessxr, fade, debugpanel).
- **Proof.** `feature_order_selftest`'s `TestControl` reads the whole `ControlThread`: every
  switch file it names (`L"x.txt"`) and every call into a feature with a row, with its normalised
  arguments, in order. Each `ReadSwitches(g_dir, point)` expands into that point's rows'
  `case`s in table order, and the two read loops are unrolled into their run order. The result
  is the P6 tree's sequence, all 314 entries (`kControlBefore`). The same binary, run on the P6
  tree, passes that check; it fails only the new pins: the hub's 25 points, the `SwitchPoint`
  names, and who reads what at each point (`kControlWho`, "<point> <row>: <files>").
  `feature_registry_selftest` checks `ReadSwitches` by point.
- **The hub:** `CameraProbe.cpp` 25,681 → 25,160 lines; the control thread 2,580 → 2,058 lines,
  and its `switches::` calls 192 → 122.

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
| P3 | `Install`/`Remove` (about 45) moves into the Registry, and `Stop()`'s hand list goes away (built, after P4) | Nothing can be left un-removed |
| P4 | The `OnSteadyBlend` features (fightblur, worldlook, sunshine, mushin, legendsworld, chihomura, grasstouch) (built, before P3) | A small, self-contained block |
| P5 | The combat steps in `OnSetPose` (realhit, dismember, gash, ragdoll, weapons, horde…) (built) | Ordering matters, so the `after` fields go in here |
| P6 | The XR-thread hub in HeadTracking (seamless, fade, debug panel), plus `FadeArbiter` and `PadPressArbiter` (built; the pad's as an observer) | A second thread and a second hub |
| P7 | The control thread's reads on behalf of features move into each feature's `ReadSwitch` (built; the configs the hub itself reads — tanto, dualwield, sneak, finder, eyeanchor… — wait for P8) | The control thread shrinks by its largest share |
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
