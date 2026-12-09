# Genkō: Fallen Tsushima: AI Research Notes

2026-12-06 · [The live doc](https://claude.ai/artifact/TUtHJvPZJizQQjh532w9Vf)

## Purpose

TsushimaVR is a research effort to find the edge of what is possible when one developer builds a total-conversion VR mod with AI agents. The game is Ghost of Tsushima: Director's Cut on PC, a closed-source D3D12 title with no mod tools and no VR support.

The mod is the test bed. Every feature (6DoF stereo, Jin's body following the player's, a physical katana, parries, gadgets, a slowed-time skill, a new single-player campaign built from Legends content) is also a probe of how far an agent-driven workflow can go on reverse engineering, real-time rendering and game feel, and where it breaks.

The project is open source (MIT) at [github.com/endynamoo/tsushimavr](https://github.com/endynamoo/tsushimavr). The first frame in a headset was 2026-11-21; the open alpha (v0.1.263) shipped 2026-12-05.

## Setup

One developer directs; Claude Code does the engineering, research and testing support. The model is Opus 5.5 with a 1M-token context, at its default effort, with xhigh used rarely for the hardest problems.

| Part | What it is | Role |
| --- | --- | --- |
| Claude Code | Agentic CLI on the developer's Windows PC | Main session: plans, merges, deploys, reads logs |
| Opus 5.5, 1M context | The model behind the main session and every sub-agent | A whole night's work stays in one context |
| Effort | Default; high for sub-agents on hard tasks; xhigh rare | Spend matched to difficulty |
| Sub-agents | Up to 5 at once, each in its own git worktree | Parallel research and implementation |
| Sentinel | The developer's own guard on every GitHub write | Pushes and PRs go through it; merges need a human click |
| Launcher + test cycle | Build, deploy to the game folder, start the game, record | Every change is tried in the headset the same night |
| Bout recorder | 60 fps desktop video + the game's own audio only | Every test is on video, lined up with the mod's log |
| Memory | Notes Claude keeps between sessions | Rules and decisions carry over between sessions |

## Swarm management

At most 5 sub-agents live at once, and their existence oscillates: each is born for one task, works, hands back a report and is gone, and its slot goes to the next task in the queue. Usage is managed by how many exist at a moment, not by keeping a fixed team alive.

- **Born with a brief.** Each agent gets the goal, the owner's words, the files to read, what to avoid (other agents' areas), the build and test commands, and the shape of its report. The brief is its whole world.
- **Isolated.** Each works in its own git worktree on its own branch, so five can edit the same codebase at once.
- **Retired on hand-back.** The main session reads the report, merges the branch into one test branch, rebuilds, runs every selftest, and frees the slot.
- **Queued when full.** New requests wait for a slot; work that would collide with a running agent's files waits for it to land.
- **Redirected mid-flight.** When the owner changes a requirement, the running agent gets a message instead of being restarted.
- **Effort by difficulty.** Research, reverse engineering and anything the owner has seen fail get high effort; small edits stay in the main session.

```mermaid
flowchart LR
    Q[Request queued] --> B[Born with a brief] --> W[Works in a worktree] --> R[Hands back a report]
    R --> M[Merged and tested]
    M -- agent retired --> F[Slot freed]
    F -- next task --> Q
```

The loop runs all night: an agent exists only between its brief and its merge.

## Working method and guardrails

The agents move fast; the guardrails keep that speed safe for the developer's account, the codebase and other modders.

1. **Research first.** Any moderately complex task starts with a research pass (logs, the game's executable, our docs) written into a note, then code. Hard problems get one well-reasoned fix, not stacked patches.
2. **Evidence from the headset.** Every test is deployed, recorded and logged; fixes cite the log lines and timestamps of the bout that showed the bug.
3. **Verified addresses.** Every game address is checked against the executable at startup (signatures and byte checks) and logged as found or not; a failed check falls back to the old behaviour instead of crashing.
4. **Selftests.** Game-free logic lives in headers with selftests; every merge runs all of them (118 tonight).
5. **Clean-room research.** Another modder's VR mod (GoTVR) has no licence, so one agent reads it and writes a facts-only spec; implementers read only the spec, never the source. The research is credited in our README.
6. **Human gates.** Every GitHub write goes through Sentinel; merges and releases need the owner's click; nothing touches the owner's saves or installs without asking.

## Testing in waves with a test sheet

The owner estimates this workflow is most likely a 2 to 3 times speed-up on testing. It started on 2026-12-07.

One running test sheet holds every feature: a "ready to test now" list at the top, then unverified, then verified at the bottom, plus a queue of the next agent tasks and a list of known bugs with the bout and time. The owner tests small items in the headset and reports each result in a line or two. Each report goes straight to work while the owner moves on to the next item.

- **Owner:** tests one small item, reports, and moves to the next without waiting.
- **Claude:** reads the log for that moment, updates the sheet, and sends the finding to a running agent or queues a new one.
- **Agents (up to 5):** research first, then build, in separate worktrees, while testing goes on.
- **Back to the headset:** finished builds go in at the next restart, and their items return to the top of the sheet for retest.

Testing and building run at the same time in a back-and-forth wave, instead of one long test, then one long fix. A feature is verified only when the owner confirms it in the headset.

## Results so far

In 99 working hours (before the 2026-12-06 night session), the project went from nothing to a public open alpha and a rolling release line.

| Measure | Value |
| --- | --- |
| First frame in a headset | 2026-11-21 |
| Open alpha released | v0.1.263, 2026-12-05 |
| Rolling version on main | v0.1.421 (2026-12-06) |
| Pull requests merged | 51 |
| Selftest programs | 118, all passing on every merge |
| Game addresses with signatures | 184 of 198 unique patterns |

Shipped and seen working in the headset: stereo 6DoF view, room-scale walking, Jin's arms and body following the player's, drawing and sheathing the katana by hand, real hits with damage by speed and body part, the game's own blocks and parries from the real blade, sparks and haptics, finishers, standoffs, the tanto, the VR bow and Mushin (slowed time).

## Case study: the 2026-12-06 night session

In about two hours from an 8 pm clock-in, the owner gave requests from the headset and 20 sub-agents were born, 15 finished and merged into one test build, and 5 were still running at the time of writing; never more than 5 at once. The owner verified parries, defence, crouching and sheathing in the headset the same night.

| Task | Agent's result |
| --- | --- |
| Review another mod (3 reviewers) | Facts-only specs: game addresses, missions and scripted scenes, combat |
| Instant sheath on a held scabbard | Two loose gates found in 13 logged cases; one rule replaced both |
| Crouch-slide while running | The mod pressed crouch by itself after sprints; now only after a real press |
| Assassinations only with the tanto | The game's assassination plan refused unless the tanto is in hand |
| Enemy block animation | The enemy plays the game's own Blocked reaction, never taking Jin's body |
| Smoke bomb at a point | The game's real smoke bomb spawned primed, no throw |
| Damage by power and body part | Anchored to the game's own melee-damage stat |
| Enemy sidesteps | The game's own dodge through the enemy's AI; 2 of about 300 asks played before |
| Mushin without animations | The player's own hits, no finisher or pair locks |
| Mushin storm | The game's weather and Thunder request; the sky restored exactly after |
| Game-only audio recorder | Per-process capture, so background music never reaches a clip |
| Native stereo spec | How the other mod renders both eyes, for a clean-room build |
| Dismemberment research | The game's own unused dismember commands found |
| Running at writing | Gadget release, dual wield, native stereo build, jank audit, dismemberment build |

## Limits found and open questions

The edge so far is not writing code; it is knowing whether the code is right inside a closed game. Agents cannot wear the headset.

- **Feel needs a human.** "Janky", "too easy" or "locked in an animation" only shows in the headset; logs explain it after the fact. Each fix still waits on a test run.
- **Unverified game calls.** A call can pass every static check and still show nothing (a reaction that starts but plays no animation), so new paths ship behind switches with logs that say what happened.
- **Parallel merges collide.** Generated files (the signature table, the changelog) conflicted on most merges; regenerating them once after each merge fixed it.
- **Quick patches cost restarts.** Deep problems patched quickly came back; research first, then one fix, costs less headset time.
- **Open:** how far native stereo (rendering each frame twice) can go at full frame rate; how many agents a night can feed before merging and testing become the bottleneck; how to measure "jank" from logs alone.
