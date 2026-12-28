# Architecture in UML

**As of v0.2.36, the Onryō update, 2026-12-10, updated for the pre-beta on 2026-12-11, for v0.4.0, Kuji 九字 (the beta), on 2026-12-18, and for v0.4.1, Tameshigiri 試し斬り (mesh slicing), on 2026-12-22** (section 9 adds the beta: jutsu, classes, the woman body, the fallen samurai, the enemy defence, memory safety and the war for the island; sections 1 to 3 as of v0.1.445 + rolling-22, with the Onryō update's systems added to section 1 and the launcher's start in 3.4; section 4 adds 0.2; section 5 adds the Onryō update; section 6 adds the pre-beta's new modules). The diagrams below are kept current with each
release (see [How to update this diagram](#how-to-update-this-diagram-with-each-release)).
The written design is in [ARCHITECTURE.md](ARCHITECTURE.md); the feature docs are listed in
[STATUS.md](STATUS.md#documentation). GitHub draws the Mermaid blocks below as pictures.

Contents:

1. [Components](#1-components): the processes, the mod's subsystems and how they depend on each other
2. [Key types](#2-key-types): the decoupled, self-tested types that the features are built on
3. [Sequences](#3-sequences): one frame, a sword strike, a force pull, and starting the game from the launcher
4. [Added in 0.2](#4-added-in-02-the-samurai-update-2026-12-09): the spirit start, the world look, the view, menus and items, combat
5. [Added in the Onryō update](#5-added-in-the-onryō-update-v0236-2026-12-10): the weapon system, interactions, spawns, frame pacing, the spirit and the new moves
6. [Added in the pre-beta](#6-added-in-the-pre-beta-v02x-2026-12-11): hit reactions, decapitation, weapon types, the slicing probe and the Legends spawn-in effect
7. [How to update this diagram with each release](#how-to-update-this-diagram-with-each-release)

A word on layout: almost every feature is split in two. `src/game/Foo.h` is the logic, with
no game or Windows code, tested by `tests/foo_selftest.cpp`; `src/game/FooGame.cpp` (or a part
of `CameraProbe.cpp`, the per-image update in namespace `camera`) reads and writes the game.
A feature's switch is a text file in the game folder (`foo.txt`): there, it is on, and its
words tune it.

## 1. Components

The processes, and the mod's subsystems inside the game. An arrow means "calls / depends on".

```mermaid
flowchart TB
    subgraph PC["Player's PC"]
        Launcher["TsushimaVR.exe<br/>launcher, installer, updater<br/>(src/launcher)"]
        Steam["Steam<br/>steam://rungameid"]
        Folder[("Game folder<br/>switch files *.txt, launcher_run.txt,<br/>tsushimavr_shipped.txt, tsushimavr.log")]
        Runtime["OpenXR runtime<br/>VDXR / SteamVR / Quest Link"]
        ViGEmBus["ViGEmBus driver<br/>(legacy virtual pad: vr_input.txt vigem)"]

        subgraph GameProc["GhostOfTsushima.exe"]
            Engine["The game's engine<br/>D3D12 renderer, tick, damage, AI, pad object"]
            AsiLoader["Ultimate ASI Loader<br/>(d3d12.dll in the game folder)"]

            subgraph Mod["tsushimavr.asi (src/)"]
                Loader["loader/AsiMain<br/>DllMain, worker thread"]

                subgraph Platform["platform + core + common"]
                    Hooks["Probe: D3D12 + Present hooks<br/>PatternScan, Signatures, SigScan"]
                    Guards["CrashGuard, ExitGuard,<br/>DriverStack, PageGuard, GameBuild"]
                    LogIni["Log, Ini, LaunchProgress"]
                end

                subgraph RenderXr["render + xr"]
                    Capture["FrameCapture<br/>game image + depth into slots"]
                    XrLoop["HeadTracking: OpenXR session,<br/>actions, frame loop, headset queue"]
                    Stereo["Native stereo (off; 0.2 renders AER)<br/>StereoReproject (depth warp),<br/>SyncStereo (second render, early test)"]
                    Overlays["HUD layer, VR menu, Highlight,<br/>Sparks, Vignette, Upscale,<br/>Headset resolution, item banner"]
                    Pacing["FpsCap: the game's cap at the headset rate<br/>LayerStall: end time by layers, stall guard"]
                    Input["Input: GamepadState,<br/>ViGEmGamepad, PadInject,<br/>Haptics, Comfort"]
                end

                Hub["CameraProbe (namespace camera)<br/>the per-image update: reads the<br/>switches, runs every feature"]

                subgraph Settings["settings"]
                    Switches["Switch files<br/>(per feature, read live)"]
                    Shipped["ShippedDefaults<br/>(written once a folder)"]
                    RunOv["RunOverride<br/>(launcher_run.txt, one run)"]
                end

                subgraph Combat["combat"]
                    RealHit["RealHit<br/>blade rays to game hits"]
                    BlockHit["BlockHit, Clash"]
                    Defense["DefenseEvents bus"]
                    H2K["HitsToKill, DamagePower"]
                    Moves["Backstab and the lethal tanto, Iai,<br/>Challenge, Mushin, Kage-Kubi,<br/>EnemyDefend, Rescue"]
                end

                subgraph Weapons["weapons"]
                    WObjects["WeaponObjects table"]
                    WeaponSys["Weapon system: WeaponDef + WeaponState,<br/>WeaponKit, HandWeapon, Koiguchi"]
                    ForcePull["ForcePull"]
                    Foreign["ForeignWeapon"]
                    DrawDrop["NativeDraw, NativeDrop,<br/>DualWield, Regrip, Tanto"]
                    BloodW["WeaponBlood, BladeWipe,<br/>BladeCleaning (flick, wipe, arm wipe)"]
                end

                subgraph H2H["hand-to-hand"]
                    FistGate["FistGate"]
                    HeadKnock["HeadKnock"]
                end

                subgraph World["world and enemies"]
                    MoreEnemies["MoreEnemies groups"]
                    Horde["IntroHorde sides"]
                    Legends["LegendsEnemies, LegendsLooks,<br/>LegendsWorld red"]
                    Fortress["Fortress"]
                    AutoInt["Interaction system<br/>(Interaction.h, AutoInteract)"]
                    SpawnSys["SpawnSystem: one spawn path,<br/>encounter and roster bookkeeping, OniGroups"]
                    SpiritN["Spirit: spawn-in smoke, final death"]
                end

                subgraph Visuals["visuals"]
                    ChiHomura["Chi-Homura<br/>PsysLookup, PsysIndex"]
                    Gash["Gash, Blood"]
                    Sun["Sunshine, FoliageLayers"]
                end

                subgraph Loco["locomotion"]
                    RoomMove["RoomMove"]
                    MushinSpeed["MushinSpeed"]
                    ArmSprint["ArmSprint"]
                    BigJump["BigJump: Onryō's Leap"]
                    Sneak["Sneak / crouch"]
                end

                subgraph Riding["riding"]
                    Reins["Reins, ReinFree"]
                    AutoMount["AutoMount"]
                end
            end
        end
    end

    Launcher -.->|"lists switch files, read only"| Folder
    Launcher -->|"launcher settings, launcher_run.txt (developer mode)"| Folder
    Launcher -->|"starts the game"| Steam
    Steam --> Engine
    AsiLoader -->|"loads"| Loader
    Loader --> Guards
    Loader --> Hooks
    Hooks -->|"vtable / mid hooks"| Engine
    Hooks -->|"Present callback"| XrLoop
    Hooks --> Hub
    XrLoop --> Capture
    XrLoop --> Stereo
    XrLoop --> Overlays
    XrLoop --> Pacing
    Pacing -->|"sleeps the game before its present"| Engine
    XrLoop <-->|"xrWaitFrame / xrEndFrame"| Runtime
    XrLoop --> Input
    Input -.->|"legacy virtual pad (vigem)"| ViGEmBus
    Input -->|"PadInject: the game's own pad object (default)"| Engine
    Stereo -->|"SyncStereo hooks the tick's frame end"| Engine
    Shipped --> Folder
    RunOv --> Folder
    Switches --> Folder
    Hub --> Settings
    Hub --> Combat
    Hub --> Weapons
    Hub --> H2H
    Hub --> World
    Hub --> Visuals
    Hub --> Loco
    Hub --> Riding
    XrLoop -->|"controller poses, buttons"| Hub
    Weapons --> RealHit
    FistGate --> RealHit
    RealHit --> H2K
    RealHit --> Defense
    BlockHit --> Defense
    Moves --> Defense
    RealHit -->|"the game's damage function"| Engine
    RealHit --> Gash
    BloodW --> Gash
    ForcePull --> WObjects
    Foreign --> WObjects
    DrawDrop --> WObjects
    WObjects --> WeaponSys
    BloodW --> WeaponSys
    MoreEnemies --> SpawnSys
    SpiritN --> SpawnSys
    AutoInt --> Input
    World -->|"spawns, rosters, looks"| Engine
    Visuals -->|"particles, lighting, LOD"| Engine
    Guards --> LogIni
```

What each group is for, in a line:

| Group | Main files | Role |
|---|---|---|
| Processes | `src/launcher/Launcher.cpp`, `src/loader/AsiMain.cpp` | The launcher sets things up and starts the game through Steam; the ASI loader loads `tsushimavr.asi` into the game |
| Platform | `src/platform/Probe.cpp`, `CrashGuard`, `ExitGuard`, `DriverStack`, `src/core/Signatures.h` | Finds the game's code (signatures), hooks D3D12 and Present, keeps a crash and progress record |
| Render + XR | `src/render/FrameCapture.cpp`, `src/xr/HeadTracking.cpp`, `StereoReproject`, `SyncStereoGame.cpp`, `src/xr/FpsCap.h`, `src/xr/LayerStall.h` | Copies the game's image to the headset on its own thread and queue; native stereo makes the two eyes; the game's frame cap follows the headset's rate (never lower), and xrEndFrame stalls are measured by layer set |
| Input | `src/xr/ViGEmGamepad.cpp`, `src/game/PadInjectGame.cpp`, `src/xr/Haptics.h` | VR controllers into the game's own pad object (PadInject, the default) or the legacy ViGEm pad; a 10 s count per way (`xr/InputPath.h`) |
| Hub | `src/game/CameraProbe.cpp` | Each image: read the switches, the hands and the game, and run every feature's update |
| Combat | `RealHit`, `BlockHit`, `DefenseEvents.h`, `HitsToKill`, `Backstab` (the lethal tanto), `Iai`, `Challenge`, `Mushin`, `KageKubi.h` | Real swings become the game's hits; guards publish events others subscribe to |
| Weapons | `WeaponObjects.h`, `ForcePull.h`, `ForeignWeapon`, `NativeDraw.h`, `NativeDrop.h`, `DualWield.h`, `Regrip.h`, `WeaponBlood.h`, `BladeWipe.h`, `BladeCleaning.h`, `Tanto.h`, `Weapon.h`, `WeaponKit.h`, `HandWeapon.h`, `Koiguchi.h` | One table of things that can be held, pulled, dropped and bloodied; every weapon is data (a WeaponDef) on shared code |
| Hand-to-hand | `FistGate.h`, `HeadKnock.h` | Free fists punch; the stance keeps grabs off |
| World | `MoreEnemies`, `IntroHorde.h`, `LegendsEnemies`, `LegendsLooks.h`, `LegendsWorld`, `Fortress`, `AutoInteract.h`, `Interaction.h`, `SpawnSystem.h`, `OniGroups.h`, `Spirit.h` | More and other enemies through one spawn path, the Legends look, one interaction system for the trigger and walking in, the spirit's spawn-in |
| Visuals | `ChiHomuraGame.cpp`, `PsysLookupGame.cpp`, `PsysIndex`, `Gash`, `BloodGame`, `Sunshine`, `FoliageLayers.h`, `Upscale`, `HeadsetResolution` | Effects, blood, light, grass and the picture's sharpness |
| Locomotion | `RoomMove`, `MushinSpeed.h`, `ArmSprint.h`, `Sneak.h`, `BigJump.h` | Walking in the room, running by swinging the arms, crouching for real, the big jump |
| Riding | `Reins.h`, `ReinFree.h`, `AutoMount.h` | Steering by the reins, getting on by the saddle |
| Settings | `src/core/ShippedDefaults.h`, `RunOverride.h`, `ModSwitches.h`, `src/launcher/LauncherCore.h` | What is on, who wrote it, and for how long. The mod owns its switch files; the launcher never writes, removes or renames one (`LauncherMayWrite`) |

## 2. Key types

The types that decouple the features: tables and buses that a new feature adds to, rather than
editing the callers. Fields and methods are the main ones only.

```mermaid
classDiagram
    direction LR

    class ObjectDef {
        <<weapon>>
        +string name
        +string lit
        +ObjectKind kind
        +HandRule hands
        +PullTuning tuning
        +Drive drive
        +int holds
    }
    class ObjectTable {
        <<weapon>>
        +ObjectDef defs[kMostItems]
        +int count
        +Add(ObjectDef d) int
        +At(int i) ObjectDef
    }
    class WeaponObjectsFns {
        <<functions>>
        +Objects() ObjectTable
        +BuildItems(table, tunings, seen, hand, side, leftBlades, out) int
        +ClaimFor(table, claim, drive) bool
        +WithDynamic(base, extra, count) ObjectTable
        +HandMay(def, side, leftBlades) bool
    }
    class PullItem {
        <<forcepull>>
        +float distance
        +float aim
        +bool loose
        +bool held
        +bool handMay
    }
    class PullVerdict {
        <<forcepull>>
        +int target
        +Why why
    }
    class BloodProfile {
        <<weapon>>
        +BladeId id
        +int object
        +float fromZ, toZ, guardZ, tipZ
        +int spots
        +int killSpots
        +float focus
        +float radius
    }
    class BloodTable {
        <<weapon>>
        +BloodProfile defs[kBloodBlades]
        +int count
        +Add(BloodProfile p) int
        +Of(BladeId b) BloodProfile
    }

    class DefenseEvent {
        <<defense Event>>
        +Kind kind
        +Source source
        +Weapon weapon
        +uintptr attacker
        +int hand
        +float quality
        +bool gameWindow
        +uint32 id
    }
    class SharedBus {
        <<defense>>
        +Publish(Event e) uint32
        +Subscribe(uint32 mask) Cursor
        +Next(Cursor c, Event out) bool
        +Latest(uint32 mask, Event out) bool
    }
    class Cursor {
        <<defense>>
        +uint32 mask
        +uint32 next
        +uint32 missed
    }
    class ModWindow {
        <<defense>>
        +Feed(Event e, Rules r, uint32 swing) Change
        +Live(now, r, gameWindow, swing) bool
        +Use()
        +Disarm()
    }

    class AutoInteractRegistry {
        <<autointeract Registry>>
        -Machine machines_[Count]
        +Update(Config c, Frame f, uint64 now, Decision out)
    }
    class AutoInteractMachine {
        <<autointeract Machine>>
        +Update(Rules r, Sample s, Blockers b, now, others) Decision
        +holding() bool
        +Reset()
    }
    class AutoInteractRules {
        <<autointeract Rules>>
        +bool on
        +float radius
        +float speed
        +float cooldown
        +Button button
        +Via via
    }

    class HitsToKillConfig {
        <<hitskill Config>>
        +bool on
        +int hits[Kind Count]
        +float bonus
        +Difficulty difficulty
    }
    class HitsToKillFns {
        <<functions>>
        +KindOf(flags, archetype) Kind
        +HitsFor(config, flags, archetype, difficulty, kind) int
        +Floor(most, n) float
        +Strike(amount, floor, factor, bonus) float
    }

    class FistGateSettings {
        <<fistgate Settings>>
        +bool on
        +bool form
        +float enter
        +float stay
    }
    class FistGate {
        <<fistgate Gate>>
        -Fist fists_[2]
        +Update(grip, trigger, empty, known, now, s) Output
        +stance() bool
    }
    class FistStance {
        <<xr>>
        +bool gate
        +bool stance
        +bool fist[2]
        +bool punch[2]
    }

    class ShippedDefault {
        <<shipped Default>>
        +wstring file
        +string text
        +All()$ vector
        +Apply(dir, failed)$ vector
    }
    class RunOverrideLine {
        <<runoverride Line>>
        +string file
        +Say say
        +Parse(text)$ vector
        +Find(lines, file)$ Say
    }
    class LauncherSetting {
        <<launcher Setting>>
        +Tab tab
        +wstring file
        +Kind kind
        +float def[2]
        +bool advanced
        +bool runOnly
    }
    class SyncStereoSettings {
        <<syncstereo Settings>>
        +Mode mode
        +bool eyes
        +bool particles
        +int waitMs
    }

    class Feature {
        <<feature abstract>>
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
    class FeatureRegistry {
        <<feature Registry>>
        +Add(Feature*, Order) bool
        +Validate() list
        +InstallAll(InstallCtx) int
        +RemoveAll()
        +ReadSwitches(dir)
        +Image(ImageCtx)
        +Blend(BlendCtx)
        +Body(BodyCtx, BodyPoint)
        +Xr(XrCtx, XrPoint)
        +OrderNames() list
    }
    class XrCtx {
        <<feature snapshot>>
        +bool projection
        +bool bDown
        +bool canFade
        +XrFrameOut* out
        +bool rendered
        +uint64 displayPeriodNs
    }
    class ImageCtx {
        <<feature snapshot>>
        +View view
        +bool gameplay
        +bool menu
        +bool cutscene
        +uint64 nowMs
    }
    class Arbiter~Owner~ {
        <<feature template>>
        +Ask(owner, priority, nowMs, untilMs) Lease
        +Release(Lease) bool
        +Owner(nowMs) Owner
        +Allows(owner, nowMs) bool
    }
    class TaskGraphGate {
        <<taskgraph Gate>>
        +Hold(writer, nowMs, untilMs) Lease
        +Allows(writer, nowMs) bool
        +Request(writer, task, state, nowMs, wait) Decision
        +RequestRun(writer, nowMs, wait) Decision
        +TakeQueued(nowMs, epoch) list
    }
    class FadeArbiter {
        <<fadearb FadeArbiter>>
        +ToBlack(owner, nowMs) Decision
        +FromBlack(owner, nowMs) Decision
        +Holder(nowMs) Owner
    }
    class OwnedFader {
        <<fade OwnedFader>>
        +ToBlack(owner, reason, seconds, now) Decision
        +FromBlack(owner, reason, seconds, now) Decision
    }
    class PadPressObserver {
        <<padpress Observer>>
        +Note(who, button, nowMs, holdMs) Overlap
        +Holder(group, nowMs) Who
    }

    ObjectTable "1" *-- "many" ObjectDef
    WeaponObjectsFns ..> ObjectTable : reads
    WeaponObjectsFns ..> PullItem : builds
    PullItem ..> PullVerdict : Choose
    BloodTable "1" *-- "many" BloodProfile
    BloodProfile ..> ObjectTable : object index
    SharedBus "1" o-- "many" DefenseEvent : ring of 64
    SharedBus ..> Cursor : hands out
    ModWindow ..> DefenseEvent : fed by
    AutoInteractRegistry "1" *-- "4" AutoInteractMachine : Horse, Squeeze, Crawl, Door
    AutoInteractMachine ..> AutoInteractRules : uses
    HitsToKillFns ..> HitsToKillConfig : uses
    FistGate ..> FistGateSettings : uses
    FistGate ..> FistStance : published as
    LauncherSetting ..> RunOverrideLine : runOnly writes
    ShippedDefault ..> LauncherSetting : known lists kept apart
    FeatureRegistry o-- Feature : runs in table order
    FeatureRegistry ..> ImageCtx : hands each row
    FeatureRegistry ..> XrCtx : hands the XR rows
    TaskGraphGate *-- Arbiter : the story stamp's hold
    FadeArbiter *-- Arbiter : one owner of the black
    OwnedFader *-- FadeArbiter : asks first
    PadPressObserver *-- Arbiter : one lease per button group
```

Notes on the diagram:

- `WeaponObjectsFns`, `HitsToKillFns` are free functions in a namespace (`tsv::weapon`,
  `tsv::hitskill`), drawn as a class to show what they offer.
- The class names carry their namespace in the stereotype: `DefenseEvent` is
  `tsv::defense::Event`, `AutoInteractRegistry` is `tsv::autointeract::Registry`, and so on.
- The weapon table's first four entries are the katana, its scabbard, the tanto and its
  sheath; loose enemy weapons are dynamic entries after them (`WithDynamic`).
- `FistStance` is what the XR thread publishes for the rest of the mod (`xr::FistGateNow()`).
- The feature base (docs/FEATURE-BASE.md): `Feature` is `tsv::feature::Feature`, `FeatureRegistry`
  is `tsv::feature::Registry` (the hub's one table is `feature::Table()` in `Features.cpp`), and
  `TaskGraphGate` is `tsv::feature::taskgraph::Gate`. Every write to the story task graph (story
  stamp, tutorials, fortress, overrun, crunch_occupy) goes through it (`tsv::taskgate`,
  `TaskGraphGateGame.cpp`); the story stamp holds it through the spirit start.
- Since P2 the table has 22 rows: the gate, then 21 features whose switch reads and per-image
  calls the hub used to make by hand (the cutscene skip, the title menu and seamless boot,
  occupation, fortress, overrun, the world look, the story probe and stamp, tutorials, Jin's
  place and others). Each row is a `TableRowFeature` in the feature's own `FooGame.cpp` that
  calls its free functions; the hub makes one `ReadSwitches` call on the control thread and one
  `Image` call per image.
- Since P6 the XR thread's frame (`HeadTracking.cpp`, the second hub) calls the table at two
  points (`Xr(ctx, AfterViews)`, `Xr(ctx, AfterEndFrame)`): the seamless boot's `XrTick`, the
  fade's full-black check and the debug panel's `Update` are rows (`seamlessxr`, `fade`,
  `debugpanel`), installed from `xr::Start`. `OnXr` runs on the XR thread only.
- **The fade has one owner** (`tsv::feature::fadearb::FadeArbiter`, applied by
  `tsv::fade::OwnedFader` in `xr/Fade.h`): `fade::ToBlack`/`FromBlack` name their owner; a
  lower priority cannot darken or lift another owner's black (refused, logged once), and a
  higher one takes it over without it lifting. Today only the spirit start fades.
- **The mod's pad presses are observed** (`tsv::feature::padpress::Observer`, in
  `ViGEmGamepad.cpp`): each one-shot press (`PressA`, `HoldLeftShoulder`, `PressAttack`...) names
  its part; two parts pressing in the same button group and window are logged (`pad press:
  OVERLAP`). It blocks nothing.

## 3. Sequences

### 3.1 One frame

The game renders and presents on its own threads; the headset has its own thread and its own
high-priority D3D12 queue (`HeadsetQueue`, or the game's with `xr_game_queue.txt`), so neither
waits for the other. 0.2 renders with alternate eyes (one eye per tick). With native stereo's
`on` (an early test, off by default), the game's tick renders twice: the second
render, with the clock frozen and the camera posed for the other eye, runs right after the
tick's frame end.

```mermaid
sequenceDiagram
    autonumber
    participant Tick as Game tick (game thread)
    participant SS as SyncStereoGame
    participant Hub as camera update (CameraProbe)
    participant GPU as Game D3D12 queue
    participant Probe as Probe Present hook
    participant Cap as FrameCapture
    participant XR as XR thread (HeadTracking)
    participant HQ as Headset queue
    participant RT as OpenXR runtime

    Tick->>Hub: camera update: hands, head pose, every feature
    Hub->>Tick: pose the camera from the head (left eye, or middle)
    Tick->>GPU: render the frame
    Tick->>SS: frame end returns (mid hook)
    opt native_stereo.txt on (SyncStereo)
        SS->>Tick: render again, clock frozen, camera posed for the right eye
        Tick->>GPU: second render
    end
    GPU->>Probe: IDXGISwapChain Present
    Probe->>XR: present callback (backbuffer, size)
    XR->>Cap: Submit(backbuffer, present queue, rendered view, frame index)
    Cap->>GPU: copy image and depth into a free slot, signal its fence
    loop every headset frame
        XR->>RT: xrWaitFrame, xrBeginFrame
        XR->>RT: xrLocateViews (predicted head)
        XR->>Cap: Acquire newest left and right (or middle) slots
        alt native stereo depth warp
            XR->>HQ: StereoReproject: middle image and depth into both eyes
        else one image per eye
            XR->>HQ: blit each eye's image into its swapchain
        end
        XR->>HQ: HUD layer, highlights, sparks, vignette, upscale
        XR->>RT: xrEndFrame (projection layers posed as rendered)
    end
    RT-->>XR: runtime reprojects to the live head
```

### 3.2 A sword strike

From the swing in the room to the game's own damage, blood on the blade and the gash on the
enemy. The blade's rays are cast on the camera thread, or posted to the game's threads and
read an image later (`RayBatch.h`).

```mermaid
sequenceDiagram
    autonumber
    participant Ctl as Controller (XR thread)
    participant Hub as camera update
    participant RH as RealHit
    participant Ray as GroundRay / RayBatch
    participant DP as DamagePower
    participant HK as HitsToKill
    participant Bus as DefenseEvents bus
    participant Game as Game damage function
    participant Log as HitLog damage hook
    participant Gash as GashGame / BloodGame

    Ctl->>Hub: grip pose of the hand holding the katana
    Hub->>RH: SetBlade(model points, world points)
    RH->>Ray: cast rays along the blade's sweep
    Ray-->>RH: BladeHit (target, part, point)
    alt hit a guard (shield or drawn weapon)
        RH->>Bus: Publish Block / Parry event
        RH->>Game: block damage only (guard break)
    else hit a body
        RH->>DP: Compute(melee, weapon, swing speed)
        DP-->>RH: amount by power and body part
        RH->>HK: StrikeFloor: HitsFor(kind, difficulty), Floor, Strike
        HK-->>RH: amount raised to the floor (N hits to kill)
        RH->>Game: MakeHit: the game's own hit (tags, amount, reaction)
        Game->>Log: OnDamage (mid hook)
        Log->>HK: OnDamage: keep the noted least
        RH->>Gash: NoteHit(blow): blood spots along the cut
        Gash->>Gash: WeaponBlood profile: spots on the blade by its focus
    end
```

### 3.3 A force pull

A grip press with an empty hand, aimed at a loose thing. Every thing comes from the one
weapon table; nothing has pull code of its own.

```mermaid
sequenceDiagram
    autonumber
    participant Ctl as Controller (XR thread)
    participant Hub as camera update
    participant WO as WeaponObjects
    participant FP as ForcePull
    participant Own as Drive owner (DriveDraw, DriveTanto, ForeignWeapon)
    participant Game as Game

    Ctl->>Hub: grip pressed, hand pose
    Hub->>Game: read each thing: loose, held, stuck
    Hub->>WO: Objects(), WithDynamic(loose enemy weapons)
    loop each hand
        Hub->>WO: BuildItems(table, tunings, seen, hand measures, side)
        WO->>FP: MakeItem(SpecOf(def), seen)
    end
    Hub->>FP: ChooseBoth(items, gates)
    FP-->>Hub: PullVerdict per hand (target, why)
    Hub->>WO: ClaimFor(table, claim, Drive)
    alt the claim's Drive owns the press
        Hub->>Own: take: fly it to the hand (SnapSeconds)
        Own->>Game: move the thing, attach to the hand
        Own-->>Hub: held (keeps the last grip)
    else no claim
        Hub-->>Ctl: the press is a holster take or a grab
    end
```

### 3.4 The launcher starts the game

```mermaid
sequenceDiagram
    autonumber
    actor Player
    participant L as TsushimaVR.exe
    participant F as Game folder
    participant S as Steam
    participant Mod as tsushimavr.asi
    participant Hub as camera Start

    Player->>L: Play
    L->>L: Preflight checks (runtime, loader, build)
    L->>F: read tsushimavr_progress (last start's stage)
    opt last start never reached the headset
        L->>Player: offer safe mode
    end
    Note over L,F: the launcher never writes a mod switch file (LauncherMayWrite)
    alt developer mode
        L->>F: write launcher_run.txt (runOnly switches)
    else
        L->>F: remove launcher_run.txt
    end
    L->>L: pre-game calibration in the headset
    L->>S: steam://rungameid/2215430
    L->>L: hand the headset over and close
    S->>Mod: game starts, ASI loader loads the mod
    Mod->>Mod: CrashGuard, ExitGuard, DriverStack, Probe Start
    Mod->>Hub: camera Start(game folder)
    Hub->>F: shipped Apply: write defaults new to this folder
    Hub->>F: read and delete launcher_run.txt
    Hub->>Hub: RunOverride Find per switch, over the switch files
    Mod->>Mod: xr Start: OpenXR session, progress stages
```

## 4. Added in 0.2, the Samurai update (2026-12-09)

```mermaid
flowchart LR
    subgraph Story["The spirit start"]
        SP[StoryProbe: the task graph] --> SS[StoryStamp: prologue requests]
        SS --> SPS[SpiritStart: trigger, fade, stamp, dismount, place, stay, fade in]
        SPS --> PJ[PlaceJin: the game's hero placement]
        SPS --> FD[Fade: black and back]
        SPS --> GF[GameFade: the game's own black let go]
        SS --> TU[Tutorials: trainers complete under the black]
        SS --> IK[IkiGate: Iki's start kept shut]
        PR[Progression: the flat game's cards stamped out]
    end
    subgraph Look["World look"]
        WL[WorldLook gate] --> SUN[Sunshine]
        WL --> LW[LegendsWorld red sky]
    end
    subgraph View["The view"]
        HV[Headwear head_view: per-pass draw skip] --> HF[HeadFollow: the head turns with the headset]
        HUD[HudLayout: banner and pop-up quads] --> HL[HudLayer]
        HL --> CHD[CrossHold: regions the UI crosses held; the level-up card on its own quad]
        NS[SyncStereo: early same-frame test, off; 0.2 ships AER] --> DP[DebugPanel alert]
        UP[Upscale: FSR per eye]
    end
    subgraph Menus["Menus and items"]
        VMM[VrMainMenu: hand-off to the game] --> SB[SeamlessBoot]
        IGM[InGameMenu: the menu button] --> GM[GameMenu: the game's 88 screens]
        IGM --> EQP[Equipment page: the VR inventory, 7 pages, side rows, OpenPage]
        EQP --> GI[GameInventory: the game's counts and 25 slots, read only]
        EQP --> GRQ[Gear: wear, stash, drop queued to the game's thread]
        GM --> GTAB[Gear tab 32 focused: B, then our Equipment page]
        IGR[ItemGrants: grants and the slot table blocked]
        PS[PromptStop: grants never pause]
        EQ[Equipment: per-save record]
        MS[MapScroll]
    end
    subgraph Combat
        CH[Challenge: chain-slash] --> RH[RealHit dash]
        AS[ArmSprint: speed by the arms]
        BD[BattlefieldDead: the dead pools]
        HK[HitsToKill: 5 6 8 9 8 6]
        ME[MoreEnemies: triple, size 3 garrison 3] --> SPW[SpawnSystem]
        ONI[OniGroups: 2 groups of 3, every 45 s] --> SPW
    end
```

Done in the Onryō update: one shared gate for every system that writes to the task graph (`TaskGraphGate`,
section 2), so none of them writes while another's sequence is running.

## 5. Added in the Onryō update (v0.2.36, 2026-12-10)

### 5.1 The weapon system and the interaction system

A weapon is data on shared code: a `WeaponDef` (geometry, two grips, handle, anchors) and a
`WeaponState` per weapon (hand, grip, last grip). The katana, the tanto and enemies' swords are
`WeaponDef`s; the hands are a `HandWeaponDef` built on one. There is no C++ inheritance: a new
weapon "inherits" the system by being a def that the shared functions (`WeaponKit.h`,
`BladeCleaning.h`, force pull) take. The interaction system is one machine per kind, picked by
one registry.

```mermaid
classDiagram
    class WeaponDef {
        name
        bladed
        grips forward and reverse
        defaultGrip
        handle
        anchors
        throwScale
    }
    class WeaponState {
        hand
        grip
        lastGrip
        Take(side, grip)
        Release()
    }
    class WeaponKit {
        <<functions>>
        FingersAt()
        DecideGrip()
        LastGripFor()
    }
    class HandWeaponDef {
        base WeaponDef
        strikes
        blocks
        retractBlades
        stagger
    }
    class Thumb {
        <<koiguchi>>
        Floor()
        Loose()
    }
    class CleanTable {
        <<blade cleaning>>
        CleanState per weapon
    }
    class FlickDetector
    class ArmWiper
    class InteractionRegistry {
        kKinds Horse Squeeze Crawl Door Loot Talk Prompt
        Update(config, frame, now)
    }
    class InteractionMachine {
        Update(rules, sample, blockers, now)
    }
    class InteractionRules {
        range
        threshold
        dwell
        cooldown
    }
    class TriggerEdge {
        <<the right trigger>>
    }
    HandWeaponDef *-- WeaponDef : base
    WeaponState ..> WeaponDef : For(def)
    WeaponKit ..> WeaponDef : reads
    WeaponKit ..> WeaponState : last grip
    CleanTable ..> WeaponDef : blood profile
    FlickDetector ..> CleanTable : flick cleans the blade
    ArmWiper ..> CleanTable : arm wipe cleans blade and hilt
    InteractionRegistry *-- InteractionMachine : one per kind
    InteractionMachine ..> InteractionRules : uses
    InteractionRegistry ..> TriggerEdge : takes the trigger in range
```

### 5.2 Spawns, the spirit and frame pacing

```mermaid
flowchart LR
    subgraph Spawn["One spawn system (SpawnSystem.h)"]
        CALL["Callers: Groups, Horde, Legends, Oni,<br/>Fortress, Clones, Spirit, Overrun, Yard"] --> POL["Policy, Budget, Bans, Calm:<br/>may it spawn now"]
        POL --> SPN["Spawn: the game's MaySpawn,<br/>MakeMember, AddToList"]
        SPN --> BOOK["Bookkeeping: MadePeople, BusyRosters,<br/>LeftMembers, RosterHolds"]
        BOOK --> RET["Retire unspawned, LeaveMember:<br/>never the game's defeat for our people"]
        ONI["OniGroups: rosters of their own"] --> CALL
        REL{{"Release default: person 0<br/>(the spawner is off)"}} -.-> SPN
    end
    subgraph Spirit["The vengeful spirit (Spirit.h)"]
        SW["SpawnWatch: load, death,<br/>travel, wake"] --> SMK["Legends spawn-in smoke and sound"]
        DW["DeathWatch, DeathMemory"] --> FIN["Final death; hard mode keeps<br/>dropped weapons where they fell"]
    end
    subgraph Pace["Frame pacing (xr)"]
        RT["RefreshTracker: the headset's period"] --> PC["FpsCap Pacer: sleep before the<br/>game's present, 2x rate with AER"]
        EM["LayerStall EndMeter: xrEndFrame<br/>time by layer set"] --> GD["Guard: cut HUD part quads<br/>(off by default)"]
        LG["Ledger: swapchains per chain"]
        NB{{"Never lowers the headset rate:<br/>backoff off by default"}} -.-> PC
    end
```

### 5.3 The new moves

```mermaid
flowchart LR
    subgraph Jump["Onryō's Leap (BigJump.h, jump.txt)"]
        J1["CJumpSkill launch: vertical x sqrt(2.5)"] --> J2["DoubleGate: one more leap,<br/>turned to the gaze"]
        J3["Fall level clamped: no fall damage"]
        SM["SpeedMeter: the run's speed carried"] --> J1
    end
    subgraph Tanto["The tanto"]
        LT["Backstab: lethal neck and head stabs"] --> AS["Trigger held: the game's assassination"]
        KK["KageKubi Gate: R3 tap, a target in front"] --> KR["Run: blink, strike, pair, death"]
        KR --> SD["SmokeDrop: the game's smoke bomb"]
        SD --> SC["SmokeChain: assassinations in the smoke"]
    end
    subgraph Feed["Shared paths"]
        RH["RealHit"]
        RD["R3Tap: crouch or Kage-Kubi"]
    end
    AS --> RH
    KR --> RH
    RD --> KK
```

The item banner (`ItemBanner.h`, drawn by `xr/DebugPanelLayer.cpp`) shows a new item as a small banner
in the bottom left instead of a freeze or a full-screen card; it ships off in v0.2.36 (`item_banner.txt`).
The launcher's change is in section 1 and sequence 3.4: it only lists the mod's switch files, read only.

## 6. Added in the pre-beta (v0.2.x, 2026-12-11)

```mermaid
flowchart LR
    RH["RealHit"]
    subgraph Hits["Hits and kills"]
        HR["HitReact.h: head punch spring,<br/>hit_react.txt (probe by default)"]
        DC["Dismember.h: neck kills,<br/>HeadGroups.h, head_row own"]
        KK["KageKubiCut"] --> DC
    end
    subgraph Weap["Weapons"]
        WT["WeaponTypes.h: the game's 80 types"]
        WT --> EG["EnemyGuard, Recoil,<br/>EnemyWeaponProbe"]
    end
    subgraph Fx["Spirit and render probes"]
        SF["SpiritFx.h: Legends fxp_spawn,<br/>spawn_fx legends|smoke|off"]
        SP["slice.txt probe on DrawTrace hooks<br/>(read only)"]
    end
    RH --> HR
    RH --> DC
    SPW["SpawnSystem: per-member array grown<br/>after each of our members"]
```

The pre-beta's fixes live in existing modules: `SpawnSystem` (the roster array and the destructor guard),
`ParryWindow.h` and `DodgeWindowGame` (perfect parries the game counts), `GameMenuGame` (the reminder message
switched off at its source).

## 7. Added in the beta: the training yard (2026-12-14)

```mermaid
flowchart LR
    IGM["InGameMenu: Training yard page<br/>(Start / Leave, Reset, Sparring, Next lesson)"]
    VMM["VrMainMenu: Training yard row<br/>(loads the newest save, then arms)"]
    subgraph Yard["Training yard"]
        PY["PracticeYard.h + PracticeYardGame:<br/>posts, far post, dummies, the hold,<br/>safety rules while it runs"]
        TY["TrainingYard.h + TrainingYardGame:<br/>12 lessons, the coach's strip,<br/>page, first-run hint"]
        PY --> TY
    end
    IH["InstructionHook: one owner of<br/>SetInstruction (+0xA84280), at mod start"]
    MA["MoreAttackers"]
    JB["JinBuffs: lethal guard chain<br/>(Genjutsu, the yard)"]
    SPW["SpawnSystem (caller Yard)"]
    SITES["12 note sites: draw, two hands, pull,<br/>Ibuki/Raiken, jutsu, RealHit, tanto,<br/>Kage-Kubi, bow, gadgets, BlockHit"]
    IGM --> PY
    IGM --> TY
    VMM --> PY
    PY -->|filter| IH
    MA -->|kept byte check| IH
    PY --> JB
    PY --> SPW
    SITES -->|"training::Note"| TY
    PY -.->|"Running()"| SPIRIT["Spirit final death, Challenge,<br/>infinite ammo"]
```

```mermaid
classDiagram
    class Yard {
        +Arm(now)
        +StartHere(now)
        +Stop(why) Out
        +ClearSlots(now) bool
        +Step(In) Out
        +Made() Refused() Appeared() Died() Lost()
    }
    class Coach {
        +Note(Skill, dummy) Event
        +Next()
        +Select(lesson)
        +Cards() vector~string~
        +DoneLine() string
        +wantsFar() bool
        +wantsSpar() bool
    }
    class Lesson {
        +name
        +parts (ControlsTable labels)
        +needs (Skill, count, dummy)
        +wantFar
        +spar
    }
    Coach --> Lesson : kLessons
```

The yard's hold moved from its own lazily made hook to `InstructionHook` (one owner, made at the mod's
start); MoreAttackers reads its kept byte check instead of the bytes. `jinbuffs::SetLethalGuard` is now a
chain (Genjutsu's guard first, as before). While the yard runs: no final death (`SpiritGame`), the
challenge gesture is refused (`ChallengeGame`), and no ammo is used up (`CameraProbe` KeepArrows).

## 8. Added in v0.3.6: finishers, solid blades, Ki gadgets (2026-12-17)

```mermaid
flowchart LR
    BH["BlockHit: a perfect parry or dodge"] --> PS["PerfectSlow: the world slowed"]
    PS --> CF["RealHit: CounterFinisher"]
    TH["RealHit: TwoHandFinish (both hands + RT)"] --> PK
    ML["RealHit: a killing swing"] --> PK
    AD["AirDash: the leap"] --> PK
    CF --> PK["RealHit: PlayKill"]
    PK --> KF["KatanaFinish: Picker (how the blade met him, never the last two)"]
    PK --> GM["GameMove: lands, then ends by the game's action, the weapon at rest, or the player"]
    GM --> MF["MoveFollow: the still eye"]
    SS["ShieldStop: an enemy's board"] --> CP["CameraProbe: the held blade drawn where it stops"]
    BB["BladeBody: 17 bone capsules"] --> CP
    SS --> RH["RealHit: Meet (the hit refused)"]
    SS --> SO["ShieldSound: the game's shield impacts"]
    BB --> HR["HitReactBody: the body gives"]
    GK["GadgetKi: what a gadget costs"] --> KI["Ki"]
```

## 9. Added in v0.4.0, Kuji 九字, the beta (2026-12-18)

### 9.1 Jutsu, classes and the body

```mermaid
flowchart LR
    HS["HandSigns: clap and seal"] --> JS["JutsuSigns: the sign chain"]
    JS --> JG["JutsuGame: cast"]
    ST["SkillTree: learned, levels"] --> JG
    CL["Classes: the school's cost and power, a passive"] --> KI["Ki"]
    CL --> JG
    JG --> FX["Bolt, Flame, Paper, IaiFx: drawn by the mod"]
    SC["SamuraiCreator: Body row"] --> BBR["BodyBridge: asked, loading, applied or held"]
    BBR --> ML["HeroineLooks: each body's own look and voice"]
    BBR --> RM["RigMap: the 658-joint rig mapped by name"]
    RM --> WJ["WeaponJoint: her bones for the blades"]
    SPC["SpiritCreator: the spirit start"] --> DS["DeadSamurai: the fallen samurai"]
    DS --> HB["HeroBody: Jin's model read from the install"]
    DS --> FR["FallenRagdoll: settled on the ground's rays"]
    HB --> GMS["GadgetMesh: runtime model"]
```

### 9.2 Combat and memory safety

```mermaid
flowchart LR
    RH["RealHit: a swing"] --> EAR["EnemyAIReact: one answer per swing"]
    EAR -->|"out of reach: not told"| RH
    EAR --> ER["EnemyReaction: his own Blocked or Reversed"]
    RH --> HRR["HurtReact: the stumble's way, the flesh cue"]
    HL["HitLog: the damage hook"] --> HRR
    GO["GameObjectRef: ListedRef, PartRef, HeroRef, CarriedThingRef, AmmoRef, MenuRowRef"] --> GW["GameWrite: one gate for remembered writes"]
    NW["NoteWorld: the world's generation"] --> GO
```

### 9.3 The war for the island (the macro loop's first packages)

```mermaid
flowchart LR
    FG["FortressGame: garrisons by mission"] --> TG["TerritoryGame: the book, phases, falls"]
    TG --> FRR["FortressReact: relief by region, the death cap, alarmed on sight"]
    AH["AlarmHold: one held alarm per place"] --> FG
    FG -->|"HeldAlarm: held level, who knows"| TG
    FG -->|"HeldAlarm"| FRR
    FG -->|"HeldAlarm"| RF
    TG --> RD["Raids: by threat, the ink banner"]
    HT["Heat: per contested place"] --> RF["Reinforce: the relief director"]
    RF -->|"spotted, relief arrived"| TG
    RF -->|"HandOffWaves"| FG
    RF --> SS["SpawnSystem: the Relief caller"]
    TG --> WT["WarTable: the phases page"]
    TG -->|"PeopleGround: who holds what, whose life mission"| OV["Overrun: villagers and travellers let in"]
    ME["MoreEnemies: a roster's start asks for each member"] --> OV
    GR["Gear: perks by rarity"] --> GF["GearForge: upgrade, reroll, salvage"]
    GF --> MEN["InGameMenuEquipment: the Smith row"]
```

## 10. Added in v0.4.1 (mesh slicing, 2026-12-22)

```mermaid
flowchart LR
    RG["RagdollGame: a man killed by the player's blade"] --> SK["SliceKill: who may be cut, room for new kills"]
    SK --> BP["BodyPieces: strokes, pieces, their physics"]
    SK --> SD["SliceDraw: his meshes copied, a worker"]
    SD --> MC["MeshCut: each mesh split by the blade's plane"]
    MC --> SP["SlicePieces: one palette with rows for every piece"]
    SP --> DR["the game's own draws, both eyes and shadows"]
    BP -->|"each piece's pose, every frame"| SP
    DT["the game takes him out of the world"] -->|"Leave"| SD
    EC["Economy: villages produce"] --> WP["War page: Collect"]
    MO["Morale: food, water, shelter, supplies"] --> EC
```

## How to update this diagram with each release

Every release PR (the one that bumps README's "Rolling alpha" line) checks this file:

1. **The version line** at the top: the release's version and the date.
2. **A new feature** (`src/game/Foo.h` + `FooGame.cpp`): add a node to its group in
   section 1 (combat, weapons, hand-to-hand, world, visuals, locomotion, riding) and its
   file to the group's row in the table; draw an arrow only to what it calls that is already on the diagram
   (RealHit, the DefenseEvents bus, the weapon table, Input, the engine).
3. **A new group or process** (a new executable, a new thread, a second queue): a subgraph or
   node in section 1, and a step in the sequence it joins (3.1 for anything on the frame path).
4. **A new decoupled type** (a table, registry or bus others add to): a class in section 2 with
   its main fields and methods; keep the diagram to about 20 classes, dropping the least used.
5. **A changed flow** (a new step in the strike, the pull, the frame, the start): edit the
   sequence in section 3.
6. **A removed or renamed file**: search this file for its name.
7. Check that it still draws: open the file on GitHub (or paste a block into
   [mermaid.live](https://mermaid.live)). Quote labels that have brackets, colons, slashes or
   `#`; do not use `end` as a node id; avoid `;` in sequence messages.
