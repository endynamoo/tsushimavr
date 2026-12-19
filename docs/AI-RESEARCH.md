# Genkō: Fallen Tsushima: AI Research Notes

2026-12-06, updated 2026-12-10 · [The live doc](https://claude.ai/artifact/TUtHJvPZJizQQjh532w9Vf)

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

In 99 working hours (before the 2026-12-06 night session), the project went from nothing to a public open alpha and a rolling release line. By the end of 2026-12-10 the total was 138 hours and the 0.2 line ("the Onryō update") was out as a full release.

| Measure | 2026-12-06 | 2026-12-10 |
| --- | --- | --- |
| First frame in a headset | 2026-11-21 | |
| Open alpha released | v0.1.263, 2026-12-05 | |
| Full release | | v0.2.36, the Onryō update |
| Rolling version on main | v0.1.421 | v0.2.44 |
| Working hours (README) | 99 | 138 |
| Pull requests merged | 51 | 83 on main (numbered up to #136) |
| Selftest programs | 118, all passing on every merge | 261, all passing on every merge |
| Game addresses with signatures | 184 of 198 unique patterns | |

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

## Lessons from 2026-12-09: learn the game's rules before writing to them

On 2026-12-09 (about 09:45 to 17:15) 145 commits and 53 branches went into one test branch, most of them for the beta's new start: a fresh game that skips the prologue and puts the player on the shore as Jin's spirit. The owner played ten bouts (247 to 256), two of them long flat runs for data. The day's lessons are less about writing code than about learning a closed game's rules before trusting a build to them.

### Probe, then data, then build

Every big unknown got a read-only probe before anything was written into the game. A probe is a word in a text file that turns on logging only; it changes nothing in the game.

| Probe | What the owner did | What it gave |
| --- | --- | --- |
| Story probe (`story.txt probe`) | Played the whole prologue in flat mode with the mod off, 72.5 minutes, pressing Ctrl+F8 at named moments to write a snapshot of the game's task list | Every story task change with its time and Jin's place; the shore's spawn point; which tasks give the katana and the armour; that 33 of the 72.5 minutes are cutscenes; the list for a stamp of about 270 requests |
| Voice probe (`story.txt probe voices`) | A second flat run, from Yuna's bed | Each voice line the game loads, named and timed, so a later filter can keep Yuna's everyday barks and drop her scripted story lines |
| Battlefield probe (`battlefield.txt probe`) | Built to log the dead near Jin | Ready for the next run; the game's own logs had already shown its roadside-dead pool holds only 0 to 2 bodies, always 123 to 145 m away |
| Menu probe (`game_menu.txt probe`) and the owner's walk | The owner walked every page of the title's Options | How each menu screen opens and closes and with which button, before the mod's VR menu took over the menu button |

The order mattered. The story stamp was written against the probe's lists, not against guesses from task names. Each research doc numbers its unknowns and strikes them out as a run answers them, and every fact carries a tag: [live] seen in the game, [static] read in the player's own exe, [data] names read from the player's own game files, [guess] inferred.

### The game's rules run on our requests, both ways

The story stamp asks the game's task graph (its list of story missions and their steps) to mark missions done. The main unknown was whether such a queued change only sets a state or also runs the missions' own rules. The first headset run of the stamp (bout 253) answered it: it runs them, forward and backward.

- **Forward.** When the overrun feature asked 55 camps to open, the rules completed everything those camps stand on: the whole prologue, 5557 tasks at once.
- **Backward.** The stamp asked one temple mission back to unavailable. The rules un-completed the mission before it and every mission after it, and the game started the teen-Jin training flashback with its own warp. The player arrived on the shore as young Jin.

The fix: never ask anything back; ask only completions; read back what took; ask again what a rule undid; and check that the grown Jin's skeleton is the one on screen before the view returns. In a game run by a rules graph, one small "undo" can be the biggest write of the session.

### Systems meet in ways no single test shows

Three of the day's bugs came from two features that each worked alone:

- **Overrun opened Iki.** Overrun's camp requests included four of Iki's roadblocks. The rules completed what they stand on, the start of the Iki story, and Jin's line about Iki played (bout 256). Fix: one Iki gate that overrun, the fortress feature and the stamp all obey, watched after the stamp.
- **Sunshine whitened a cutscene.** An intro cutscene went white (bouts 254 to 256). The logs showed the sunshine feature moving the cutscene's own dusk clock to noon and asking for clear weather over the game's thunder; turning it off live did not help, because off left the clock at noon. Fix: one world-look gate that closes in the prologue, in cutscenes and in loads, and gives the game its clock back.
- **The intro looked like a menu.** The New game's opening cutscene poses its camera from the title menu's camera site, so the mod thought a menu was up for the whole intro and showed it flat on the floating screen (bout 254). Fix: decide "a menu is up" from the game's menu screens themselves, never from the camera or the time scale.

The pattern: a sign that is right in one place (a camera's position, a clock) is wrong in another. Read the game's own direct state rather than a side effect, and when a feature lets go, give back what the game owned (its clock, its weather, its fade).

### The headset is the ground truth; the log is the explanation

Every headset run found something the build and the selftests had not: young Jin (253), a black screen that stayed and Jin back in the saddle (256), a white cutscene (254 to 256), a whole session in the wrong render mode (249). Each cause was found by lining up the owner's one-line report with the mod's log and the probe's snapshots, down to the millisecond: in bout 253 the temple request, the game's fade 39 ms later, the story rolled back a second after that, then the game's warp. The docs keep each run as a timed table, so the next agent starts from the evidence, not from a summary.

### No silent fallbacks the player would be fooled by

The guardrails say a failed address check falls back to the old behaviour instead of crashing. Bout 249 showed the limit: a stale crash-guard file from three starts earlier made native stereo (both eyes rendered each frame) quietly fall back to the older alternating-eye mode, and a whole session ran in the wrong mode with only a warning in the log. The owner's rule: if the player turned a feature on and it does not work, say so and close the game, "because people would think they have it on and they don't". Native stereo now shows the reason in the headset and in a message box, then closes the game; it falls back only if the player picked "On, alternating eyes if it fails".

A fallback is fine for an internal detail. For something the player chose and will judge the mod by, it has to be loud. The day's other fallback, the head view's (below), logs itself in capitals.

### Work at the engine's level, not the graphics API's

The goal: hide Jin's head from the player's own view but keep it in his shadow. The first plan skipped the head's draws in the D3D12 command lists. Two draw traces found almost none of the character's draws at that level, so the plan's keys were dead. The build that worked skips the head one level up, where the engine walks its own draw lists: each list carries its camera, so the skip lets the main camera's list drop the head while the shadow passes, which draw through their own cameras, keep it. An earlier version had never hidden anything because it compared the wrong value; a probe showed it. If the mod cannot find its places in the game, the old way (collapsing the head) comes back and the log says so.

The same "the engine assumed one view" lesson showed in the upscaler: the game makes one FSR context, whose history blended each eye with the other's last image under native stereo. The right eye now gets its own context (built, not yet tested in the headset).

### Clean-room limits on new kinds of research

The day's research reached past the exe: the game's archives, public web pages, other projects. The same limits held.

- Static reads are of a copy of the player's own exe. From the player's own game files only ids and names are read, and nothing of the game's goes into the repo.
- Public research (the Quest 3 port study, the look of the Legends lobby) cites every page inline and keeps facts and ideas only; no other project's code is read. Pages that refuse automated reading are left out, not worked around.
- The Quest 3 study ended in a verdict, not code: a native port is not realistic for the stable release; playing on a Quest 3 streamed from the player's own PC is, and a "does it even boot" test is worth a day at most.

### The snowball build

The day ran as one snowball: no restart per feature. Up to 5 agents at a time built or researched on their own branches; the main session merged each into the day's test branch, rebuilt and ran every selftest; the owner tested the pile together in a few runs, and the running test sheet listed only what to try in the next build. Research branches merged too: their probes ride along, read only, so a headset run for one feature also gathers data for the next. Features that write to the game's story ship off by default until a headset run has seen them.

### The main agent is the orchestrator, and it fixes what goes wrong itself

The session the owner talks to is the orchestrator. It briefs the sub-agents, merges their work, builds, deploys and reads the logs. When something breaks, the orchestrator does not just send the symptom back to another sub-agent: it reads the code and the logs itself, finds the deep cause, fixes it, and changes the plan so the same class of failure can't come back.

The owner's rule, set on 2026-12-09 after bout 259: "the main agent you interact with is the orchestrator; when things go wrong, the orchestrator has to fix it, see what the deep root issues were, and adjust the plan as needed. This leads to more success."

The day's example. A sub-agent built the tutorials switch: it asks the game's tutorial tasks complete before they show. Its own tests passed, and its brief said to wait for the spirit start. In the headset, the New game opened on a frozen shot of the sky on the floating screen. The orchestrator traced it in the log: 3 s into the New game, before the spirit start had armed, the switch asked 117 tutorials complete; 0.8 s later the game's rules had pushed the intro mission to Complete. Each piece was right on its own. The fault was between them: two systems writing to the same task graph with no shared rule about when that is safe. The orchestrator fixed it in the code (tutorials now wait until every prologue mission is Complete), left a comment at the fix, and put the real repair on the plan: after 0.2, one shared gate for every system that writes to the task graph (the story stamp, overrun, fortress, tutorials).

Why it works better:

- **The orchestrator holds the whole picture.** It knows what every branch changed and what the owner saw, so it can see the seam between two systems that no single sub-agent was looking at.
- **A sub-agent briefed with a symptom fixes the symptom.** The orchestrator, reading the root cause, can change the design and the next briefs.
- **Fix, then decouple.** For a release, the orchestrator ships a small, commented fix; the structural change goes on the plan for after the release, as its own task.

### Long-term memory still fades, and story systems multiply testing

Two problems from 2026-12-09, in the owner's words and with what we'll try next.

**AI memory over long runs still regresses.** Over a long day the AI's grip on earlier decisions fades: a rule set in the morning has to be restated in the evening, and a fact from one run is lost by the next. Today's tools help only partly: the session has a scratch pad for temporary files and a set of saved memory notes, and long conversations are summarised, which loses detail. The experiment: a framework the AI keeps up to date as it works, something like a **whiteboard**: one short, always-current page of the goals, the decisions made, what is built and tested, and what is open, read at the start of every step and rewritten when anything changes. The aim is to see whether a single, structured, living page keeps a long project on track better than scattered notes.

**Quest systems inflate testing time.** Missions, cutscenes and scripted events each need their own runs, in order, with long waits (the prologue alone took 72 minutes flat, 33 of them cutscenes). Every fix to one part of the story means replaying up to it. Testing time has to come down; today's partial answers were the cutscene fast-forward, the read-only probes that record a whole run at once, and skipping to the state under test.

**For every game going forward:** if a game's story or event system means work at every single step, **stamp it out first**. Record the whole of it once with probes, analyse the data, and build from that, instead of fixing it piece by piece as each step is reached. In this project that is what the spirit start did: one flat run of the prologue, analysed offline, became a stamp that skips it in 12 seconds.

### Batch the work, then test once, thoroughly, before shipping

Another lesson from 2026-12-09, in the owner's words. When you want to develop fast and have the energy, you can test and develop in parallel: build, restart, test, fix, all day. It works, but it is exhausting for the person in the headset. The better rhythm is to **batch the work** during the day and run **one exhaustive test at the end of it**, so what ships has been tested as a whole. A rolling alpha ships often, but that doesn't mean it ships untested: test before every release.

## Lessons from 2026-12-10: the headset decides, and briefs carry the evidence

On 2026-12-10 the owner put in about 8.7 hours. About 30 README pull requests (#106 to #136) went through, bouts 269 to 291 were recorded, and about 25 sub-agent tasks ran, never more than 5 at once. The day ended with v0.2.36, "the Onryō update", published as a full release, with three risky features shipped off by default and said so: the enemy spawner, the item banner and the stall guard. The owner reported from the headset in short lines; the main session read the logs for that moment and answered in a few sentences.

| Lesson | What happened | The rule it became |
| --- | --- | --- |
| Put the log lines in the brief | Briefs about twice as long found root causes in minutes | Every brief carries the owner's words, the files and the exact log lines |
| Offline green is not live green | Three "fixed" items failed in the headset | Release only what the headset verified; the rest ships off by default |
| Fix crashes at the root, with evidence from the crash site | 13 spawn crashes traced through the game's encounter lists | Features stay on in tests; a crash listener and a minidump replace guessing |
| Never lower the headset frame rate | A stall "backoff" lowered fps; the owner rejected it | Frame rate only follows the headset up, never ramps down |
| Deploy everything the test runs | A stale launcher rewrote settings on every Play | Deploy installs the launcher too; the launcher no longer touches mod settings |
| Hotfix by cherry-pick | Squash merges left old branches conflicting | A hotfix is only the fix commits, cherry-picked onto main |
| Tune live through switch files | Parry speed went through five values in one session, no restart | Numbers the owner feels are read live from a text file |
| Manage the disk before it fails | 4+ GB of traces and about 117 GB of bouts moved off the system drive | Bulk output moves to the archive drive after each session |

### Briefs twice as long: give the agent the evidence, not just the symptom

The day's experiment: sub-agent briefs about twice as long as before, each with the owner's ask word for word, the files to read, the exact log lines from the bout, the project's rules, and what the other running agents were touching.

- **The double-jump kick.** A jump threw the player off at 73 degrees. With the log's numbers in the brief, the agent found the cause in about three minutes: a sine and a cosine swapped, so the push was turned 90 degrees.
- **The left-hand hilt grab.** The brief guessed the grab's scoring was wrong. The agent read the logged lines, found the score was fine and the grab was blocked by a gate that required the right hand not to be gripping, and said so. The evidence in the brief let the agent correct the brief.

The lesson: an agent with the exact lines from the moment of the bug reasons from data; an agent with a summary reasons from the summary's guess. Longer briefs cost a little more to write and save whole rounds of wrong fixes.

### Offline green is not live green

Several items the agents reported fixed, with passing selftests, failed the first time in the headset:

- **A HUD card that would not go away.** A "new weapon" card stayed on screen. The first fix measured the card with a pixel probe that counted only pixels brighter than the scene, so it saw nothing. A second agent searched the game's text boxes and found four in six screens, none of them the card: the card is not a text box there at all. Two plausible models of the screen, both wrong, each found only by the next live test.
- **Perfect parries.** An agent found that the test save lacks the game's Perfect Parry skill, so the game never grants one, and the mod granted the window itself. It still failed live: either the mod met the enemy's hit before the game graded it, or the guard was down at that moment.

The rule: selftests prove the logic the agent wrote; only the headset and the log prove the game agrees. A release carries only what was verified live; the rest ships behind a switch that is off by default, and the notes say which is which.

### Fix crashes at the root, with evidence from the crash site

The owner's rule is to keep every feature on in tests and never switch one off to dodge a crash. The enemy spawner crashed 13 times. Each crash was traced through the game's encounter bookkeeping, and each layer turned out to be a different rule of the game's:

- the roster's slots are weak: the game zeroes a slot when its object dies;
- the encounter director walks its lists with no null check;
- holding a reference to an object did not keep its slot alive;
- crash 13: a roster was destroyed without being ended first.

What made this tractable was evidence at the moment of the crash: a crash listener that logs the encounter lists where the game fell over, and a minidump written to the archive drive, so an agent could read the game's memory as it was instead of guessing from the code. For the release, the owner made the one exception: the spawner shipped off by default, with the reason in the notes, while the root-cause work goes on.

### Performance: measure what is slow, and never lower the frame rate

- **A load at 1 fps** was the game running on the integrated GPU, not the mod. The owner turned the integrated GPU off.
- **Headset stalls** came in whole steps of 100 or 200 ms. The logs ruled out the two first suspects: it stalled with only 2 layers, so it was not the layer count, and it stalled at about 100 fps, so it was not the game running above 144. The likely cause is outside the mod, in the streaming app's encoder or compositor.
- **A frame cap that follows the headset.** The mod now caps the game at twice the headset's refresh rate and follows the refresh live when it changes.
- **The rejected backoff.** An agent added a stall "backoff" that lowered the frame rate after a stall. The owner rejected it: a lower frame rate in a headset causes motion sickness. The rule: never ramp the headset frame rate down to work around a problem.

An agent optimises the number it was given; only the person in the headset knows which numbers make them ill. That belongs in every performance brief.

### The process lessons

- **Deploy what the test runs.** A launcher binary from an older build rewrote settings on every Play, so a test kept running with the wrong values. The root cause: deploy copied only the mod. Deploy now installs the launcher too, and the launcher was decoupled from the mod's settings entirely (it only lists them).
- **Hotfix by cherry-pick.** Squash merges leave the old feature branches conflicting with main. For a hotfix, only the fix commits are cherry-picked onto a fresh branch from main.
- **Tune live.** Parry speed was tuned in one session through a switch file the mod rereads: 100, then 40, 20, 10, then 120 cm/s, set against the player's own swings, measured in the log at about 140 cm/s. No restart between values. The measurement, not the guess, set the final number.
- **Manage the disk before it fails.** The main session moved more than 4 GB of traces and about 117 GB of old bouts to the archive drive and turned off leftover debug writers, without being asked; the owner praised it.
- **Every doc pull request reviewed.** Even README-only pull requests got a recorded security review of their head commit before merge.

## Lessons from 2026-12-17: two experiments, kept as rules

On Day 4 of the beta week the owner ran two experiments for one day, each with its own ledger, and kept both as standing
rules at the end of the day.

### Every sub-agent hand-back is a prototype

The owner: "Make sure you consider sub works prototypes that you must inspect and finish if needed ... Make it the rule for
the day as an experiment to see how it affects the production quality." Before each merge the main session read the whole
diff, checked it against the owner's words and their live settings files, finished what was missing, then built and tested.

- **21 hand-backs inspected, 6 needed finishing, and 4 of those would have broken something** the owner had verified or
  played with that day: the bow could not shoot near a bamboo stand; a repaired stumble would have locked the player in an
  animation after every interrupted finisher; an ordinary hop next to an enemy would have killed them; a shield would have
  stopped real swings that the owner had just verified landing.
- **Two features were off on the owner's PC** although they shipped on: a new switch file is only written into a fresh
  install, so it had to be made by hand for the test.
- **The comparison:** the day before, without the rule, four features passed their own tests and were reported done, yet
  never worked in the game (one pressed the wrong button for everyone).
- At midday the owner, unprompted: **"Just an observation but it seems our production quality has improved."**
- One agent's report also found that an older "verified" feature of the main session's had never once met its target in
  the game. Inspection works in both directions.

### Build only what the change needs

The owner: "Only build what's needed so we don't lose too much time to compiling." Each iteration built the mod's DLL and
only the one or two self-tests whose code changed, agents included; the full build and every self-test ran once, before
the merge to main and the release.

- **Most iterations took 1 to 2 minutes** with the game running beside them (13 s for the DLL alone, 147 s at worst with
  four agents compiling at once).
- **The cost was small:** the full run before the release found 2 stale tests out of 365 (a HUD change that morning had
  outdated their expected numbers), fixed in two minutes. A test that lists the order of the settings files broke twice at
  merges and was caught at the next merge.
- The saving was not measured against a baseline; the gain the owner felt was fewer waits between headset runs.

### Two misses of the day

- **A release candidate that was never played.** The owner started the last build and then took the headset off; the log
  showed no controllers and no head movement. It shipped on the owner's word, and everything new in it stayed marked as
  untested in the notes.
- **A control documented from its trigger, not its effect.** The war horn was added to the README because its gesture
  was logged. Its effect line said "0 encounters" in all 15 uses: it had never called anyone. The rule now: before a
  control goes into the README, find its effect in the logs, not only its trigger.

## Limits found and open questions

The edge so far is not writing code; it is knowing whether the code is right inside a closed game. Agents cannot wear the headset.

- **Feel needs a human.** "Janky", "too easy" or "locked in an animation" only shows in the headset; logs explain it after the fact. Each fix still waits on a test run.
- **Unverified game calls.** A call can pass every static check and still show nothing (a reaction that starts but plays no animation), so new paths ship behind switches with logs that say what happened.
- **Parallel merges collide.** Generated files (the signature table, the changelog) conflicted on most merges; regenerating them once after each merge fixed it.
- **Systems meet.** Features that each pass their own test can break each other through the game's shared state (its story rules, its clock, its camera); 2026-12-09 had three such bugs in one day.
- **Agents' fixes are hypotheses.** On 2026-12-10 three reported fixes failed live; a passing selftest means the agent's model of the game is consistent, not that it is right.
- **Quick patches cost restarts.** Deep problems patched quickly came back; research first, then one fix, costs less headset time.
- **Open:** how far native stereo (rendering each frame twice) can go at full frame rate; how many agents a night can feed before merging and testing become the bottleneck; how to measure "jank" from logs alone; where the remaining headset stalls come from, since the layer count and a game frame rate above 144 have been ruled out.
