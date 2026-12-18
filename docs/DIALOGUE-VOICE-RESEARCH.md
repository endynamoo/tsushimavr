# Dialogue voice and prompts: the game's own lines and prompts at the mod's NPCs (WP0-B research, 2026-12-18)

The plan: [MACRO-LOOP.md](MACRO-LOOP.md) section 6 (the headman, recruiter, smith and trader of a freed
village; a Talk page in the VR menu with one-word answers; version 1 silent) and section 9, WP0-B.
This document answers what v2 needs: how to make a person **speak one of the game's own lines**,
which generic lines exist for villagers, merchants and smiths, where the smiths and traders stand in
the 14 villages, and how the game's **Talk / Trade prompt** can serve the mod's roles.

**Research only.** No game code was written, no probe was built, nothing ran in the game, and nothing
was written to the game folder or saves. Marks: **[static]** the pinned exe (v1053.9.1110.1020,
29,413,840 bytes, md5 `9cdf2ca5...`, a read-only copy; capstone and the scratch `all.asm`),
**[data]** the voice archive's file list (names only, no audio read) and the newest occupation dump
(`occupation_dump_319.csv`, 2026-12-18 15:15, read only), **[log]** the game folder's logs (read
only), **[guess]** inferred. Offsets are from the image base.

Builds on: [OWN-STORY.md](OWN-STORY.md) section 3 and "Voice run 2026-12-09" (the line player, the
loader probe), [SAMURAI-CREATOR-RESEARCH.md](SAMURAI-CREATOR-RESEARCH.md) 7.3 (the resolver),
`src/game/HeroVoice.h` / `HeroVoiceGame.cpp` (the resolver hook), [FEMALE-SAMURAI.md](FEMALE-SAMURAI.md) 3
(the speakers), [WALKUP-INTERACTIONS.md](WALKUP-INTERACTIONS.md) (the prompts and their text ids),
`build/housekeeping/captures/HAND-INTERACT-RESEARCH-2026-12-08.md` (CInteract),
[FORTRESS-REACT-RESEARCH.md](FORTRESS-REACT-RESEARCH.md) 2.2 (the `_cleared` / `_shops` missions).

## 1. The answer in short

1. **There is a direct "this person says this line" call, and it needs no conversation and no bark
   table.** `+0x9979A0(lib, &handle, line, pawn)` (and `+0x997BC0` with one more argument) wraps
   **`+0x5B4DB0`**, which asks the resolver `+0xAC8290` for `<line>~<the pawn's own voice>` and plays
   the file it finds through `+0x5B48C0`. Two script natives use it (`+0xD09660`, `+0xD09830`). The
   take (`+01..+07`) is the resolver's choice [static, medium-high]. **This is the v2 route.**
2. **The line player the plan names, `+0xB63450`, is a method of a running conversation**, not a call
   the mod can make alone: it takes a conversation object (actors, speaker and listener slots, a
   queue), a line record and a role (`speaker` / `listener` / an actor name). Everything the
   2026-12-09 voice run heard (villagers, Mongol barks, Yuna) came through it (`+0xB636CB`, 240 of 240
   line loads in four probe logs) [static + log]. The mod has no conversation of its own to give it.
3. **The systemic bark entry is `+0x699F30(pawn, &handle, barkId, flags, priority, metres, f)`** ->
   `+0xB6B2E0`, on the dialogue manager `+0x35045A0`: it picks a line from a **bark id**'s weighted
   list (conditions, cooldowns), checks distance and the pawn's "barking enabled" byte, resolves and
   plays. The bark ids are data hashes (not in the exe) and need a probe [static, medium].
4. **`REQUEST_WARNING_BARK`** is one AI job's warning shout (`+0xCEDA30` -> `+0xCCEDB0` -> `+0xAF1C30`
   -> `+0x699F30` with flags 3, priority 6, 1000 m). **`PLAY_CONVERSATION`** (three of them) and
   `PLAY_CONVERSATION_WITH_ACTORS`, `ADD_BARK`, `VOICE_LINE` are **data fields with no function**:
   authored mission / sequence data the mod cannot call [static].
5. **The lines exist.** Every generic villager voice (`gv_male01..05`, `gv_female01..05`) has
   greetings (`c_chatter_greeting_hero` x7, `_daytime` x3, `_evening` x3, `_bow` x1), thanks
   (`c_prisoner_rescued_thankyou` x3, `_give_gift`, `_linger` x5). Every merchant voice
   (`vend_swordsmith`, `vend_armorer`, `vend_merchant`, `vend_bowyer`, `vend_trapper`, ...) has a
   greeting, a goodbye, an attract call, a purchase answer and "not enough" lines [data].
6. **Smiths and traders stand in 9 of the 14 villages, not all.** A Swordsmith (kind 15) is within
   100 m of 7 villages, a Tailor (16) of 7, a GeneralStore (18) of 7; 5 villages have no vendor
   location at all [data].
7. **The game's Talk / Trade prompt cannot be put on a mod-chosen person** with what is known: a
   prompt is a `CInteract` made by mission or shop data (the talk step's `TALKERS`, `PROMPT_TEXT`,
   `TalkInteractMod`). The vendor's own prompt can be **used** (it exists on the game's merchant when
   `_shops` is Available); the headman and recruiter need the **mod's own prompt** [static].

**Recommendation for v2** (section 8): the direct line call on the role's real person (the vendor's
own pawn, or the nearest villager at the village centre), with lines from the catalogue chosen so
every voice has them; the game's prompt for the smith and trader, the mod's prompt for the headman
and recruiter. One read-only probe (section 9) first, then a switch-guarded build.

## 2. How the game speaks a line [static]

### 2.1 The resolver and the tables

- **`+0xAC8290(out, line, speaker, a4, pawn)`** looks up `<line>~<speaker>` by the two name hashes
  (`h = h*101 + c`) and writes the found file's name (`[out+8]`, a counted string) and entry
  (`[out+0x10]`, -1 when not found). Already hooked by the mod (`HeroVoiceGame.cpp`, live today:
  `[15:43:52.130] voice: the game's line resolver +0xAC8290 hooked ...`, `[15:46:42.112] voice: the
  hero's line CB3184EC4FEFACF2: the class's voice -> PLAYS b_exert_combat_sword_block~ryuzo+02`). The
  hook only acts on the speaker `hero`; every other speaker passes untouched [code].
- **The line table is `+0x181CA80`** (lookup `+0xAC8160`), not `+0x1208500`. Two pure lookups on it:
  - **`+0xAC7FC0(line)`**: the line is in the table;
  - **`+0xAC7FE0(line, speaker)`**: the line has that speaker (`+0xAC8210`, the binary search the
    resolver's one-speaker fallback also uses).
  
  The mod can call both, read only, to check a catalogue entry before asking for it.
- **`+0x1208500`** holds the four Legends class voices as name hashes: `0x7007D308578D` shimura,
  `0x780A429` yuna, `0x286E9872706B6D` ishikawa, `0x2CA95EE45` ryuzo (checked against `NameHash`).
- **The line key is everything before `~`**: the file `c_vending_goodbye-01~vend_swordsmith+03` is line
  `c_vending_goodbye-01`, speaker `vend_swordsmith`, take 3. Lines without a `-NN` (`c_chatter_greeting_hero`)
  hash without it. This matches the hook's live results (`b_combat_taunt` asked, `b_combat_taunt~yuna+07`
  played) [code + log].

### 2.2 Whose voice a person speaks in

Every path below takes the speaker the same way when none is given:

1. For a pawn of kind 14..17 (`vtable+0x20`), the roster member's override **`[[pawn+0x3E90]+0x58]`**
   when it is not -1 (the line player `+0xB635F9`, the bark entry `+0xB6B475`).
2. Else the pawn's own voice, **`vtable+0x1A0`**:
   - persons (type 14 `+0x113FB70`, type 17 `+0x11849C0`): `+0x697090` = **`[[pawn+0x3E90]+0x40]`**,
     the member's default voice;
   - the hero (type 15 `+0x1214EF0`): `+0x8EF8D0` = `hero` (`0x672E5CE`), or `young_hero`
     (`0x3D62DE5AC49FCA6B`) for the young model.
3. The resolver may still replace it by `[pawn+0x3EA0]` (a Legends session's class voice,
   `+0xAC8430`).

So a villager speaks in whatever `gv_*` voice its roster gave it, and a merchant in its `vend_*` voice
[static; the vendor pawn's actual value is a guess until the probe reads it].

### 2.3 Path A: the direct line on a person (the v2 route)

```
+0x9979A0(lib, Handle* out, uint64 line, Pawn* pawn)                 // rcx is not used
  -> +0x5B4DB0(out, audioWorld, category, line, a4 = -1, pawn, speaker = -1, 0.0f, -1)
       if line == -1 or !+0xAC7FC0(line): *out = 0                     // unknown line: nothing
       speaker = (arg speaker != -1) ? it : pawn->vtable[0x1A0]()      // 2.2
       +0xAC8290(res, line, speaker, a4, pawn = 0)                      // no Legends override here
       if no file: *out = 0
       else +0x5B48C0(out, audioWorld, category, res, pawn, speaker, f, -1, n, speakerGiven)
+0x997BC0(lib, out, line, a4, pawn)                                    // the same, a4 passed through
```

- `audioWorld` is `[[+0x1823480 + 8*[+0x1823508]] + 8]` (the current audio world), `category` a
  string built from `+0x121F208`; both are read by the wrapper, so the mod only gives `out`, `line`,
  `pawn` [static].
- **The handle** is a ref-counted object (count at `+8`, the natives take a reference with
  `inc [rbx+8]` after the call and release it as `+0xB66FF9` does: `add [rcx+8], -1`, then
  `+0x7E0560` at zero). The mod must release what it is given [static, medium].
- **Callers**: the two static natives at `+0xD09660` (args: line, pawn; table entry `+0x1996428`,
  hash id `0x2C38D52AACB047`) and `+0xD09830` (entry `+0x1996450`), and the command handler around
  `+0x9E94D0` (which also calls the bark entry at `+0x9E9708`; a sequence-command interpreter
  [guess]). Their names were not recovered (the ids are not hashes of the obvious names).
- **Not seen live**: the 2026-12-09..12 loader probe (`story.txt voices`, a mid hook on `+0x5B60D0`)
  saw only `+0xB636CB` (the line player) and the movie/polycut loaders `+0x724C71/8A`,
  `+0xABD8DE/94B`. `+0x5B48C0` plays through the sound system (`+0x5B4600` -> `+0x5B5880`,
  `+0x5AF030`); whether its file load passes `+0x5B60D0` is [unknown] (the resolver hook's `PLAYS`
  line tells either way).
- **Threading**: every caller runs on the game thread; the mod must call it from its game-thread
  step (as `SetState` and the direct asks already are).

### 2.4 Path B: the systemic bark (a bark id, the game picks the line)

```
+0x699F30(Pawn* pawn, Handle* out, uint64 barkId, uint32 flags, int priority, float metres, float f)
  if !byte [pawn+0x6B3]: *out = 0                                  // barking disabled (setter +0x69F9B0)
  -> +0xB6B2E0(dialogue manager +0x35045A0, out, pawn, "", pawn, barkId, -1, -1.0 (always),
               metres (< 0: 60 m), flags, priority, f)
       +0xB66600: the bark registry (+0x1ED1FD0, buckets from 0x445) entry whose +0x18 == barkId;
                  its lines (+0x50, 0x48 each, count +0x58) filtered by their conditions on the
                  pawn's blackboard (+0x860070), one picked by weight
       speaker as 2.2; for kinds 14..17 the pawn's bark slot (+0x699B20, +0xB510B0) must accept the
       priority unless flags bit 0
       the listener (+0x20B6B90) within `metres`
       +0xAC8290(res, line, speaker, a4, pawn); not found: nothing
       not the hero: posts event 0xA `Bark` on the dispatcher +0x1CF2A30
       +0x5B48C0(...) plays
```

- Uses: `REQUEST_WARNING_BARK`'s job (flags 3, priority 6, 1000 m), a data command at `+0x6B8616`
  (`kind 1` = a bark on a pawn, flags 0, priority -1 = the line's own), and 6 more callers [static].
- **Why not first**: the bark ids are data hashes (the vendor and greeting barks' ids are not known),
  and the registry's conditions and cooldowns may refuse a bark at the moment the mod wants it.
  It is the natural route once the probe has logged the greeting's bark id (section 9).

### 2.5 Path C: the conversation (what the crowd and the AI actually use)

- **`+0xB627A0(conv, groupId, role, f, ..., index)`**: finds the line group (`+0xB6B210(groupId)`),
  filters its lines (`+0x50`, 0xA0 each, count `+0x58`) by conditions on the conversation's
  blackboard (`[conv+0x128]`), picks one by weight (`+0x58` of each), and calls the line player. 9
  callers, all in the conversation machine (`+0xB62776` .. `+0xB6E7D0`) [static].
- **`+0xB63450(conv, group, lineRecord, role, f)`**, the line player:
  - role `0x701B4D16058B` = NameHash(`speaker`) -> the actor at `[conv+0x1C8]`; `0x298993DFFE648A` =
    NameHash(`listener`) -> `[conv+0x1CC]`; any other hash -> that actor name in the definition's list
    (`[[conv+0x28]+0x78]`, count `+0x80`); or the line record's own actor (`+0x30`) through
    `+0xB67D30` / `+0xB659D0`;
  - the actor table `[conv+0x110]` (0x18 each: speaker key, pawn; count `+0x118`);
  - the speaker: the actor's key if the definition lists it and `+0xAC7FE0(line, key)` says it has
    the line, else 2.2 on the actor's pawn;
  - `+0xAC8290(res, [record+0x20] line, speaker, [record+0x28] or [conv+0x198], pawn)`, then the
    loader `+0x5B60D0` (return `+0xB636CB`), then the line is queued at `[conv+0x1A0]` (0x60 each).
  - A deferred "play line N of group X" message, `+0xB66F40` (group `+0x68`, index `+0x70`, role
    `+0x78`, float `+0x80`), calls it too (`+0xB670D2`); its special group ids `0x1FF4C9F12BCC5A2E`
    and `0x81956A18717C3521` end or redirect the conversation [guess on the meaning].
- **Conversations are made by data**: `PLAY_CONVERSATION` (a sequence command beside `PLAY_SOUND`,
  `TRIGGER_OBJECT`, `WAIT_FOR_COMMANDS`; a squad-activity field beside `CONVERSATION_KEY`,
  `DESIRED_MEMBERS`; a travel-step field beside `TRAVEL_KIND`), `PLAY_CONVERSATION_WITH_ACTORS`,
  `CONVERSATION_ACTORS`, `ATTRACT_CONVERSATION`, `FORCE_TALK`. All have no function in their
  descriptors (properties). `ADD_CONVERSATION`'s function (`+0xCE7B20` -> `+0xC4F5F0`) only stores a
  pointer in a squad chatter table [static].
- **The 2026-12-09 run**: every villager, Mongol and companion line came through here
  (`m_gp_occupation_peasant_flee_a-01~ped_male ... from +0xB636CB`, `b_combat_taunt~gv_mongol06+03 ...
  from +0xB636CB`) [log, `story_probe_2..5.log`].

### 2.6 Path D: the resolver re-speak (the fallback)

The existing hook can change **which file** answers a line the game already asked for (by line or
speaker), as `HeroVoice.h` does for the hero. With a thread-local "ours" flag around a path A or B
call, the hook could also swap the line for an exact one. It cannot start a line by itself.

## 3. The catalogue: the game's own lines for the roles [data]

From the file list of `lang_english_audio.psarc` (29,380 names, read 2026-12-09; no audio read).
Counts are takes. Every name hash below is `NameHash` (checked by script).

### 3.1 Villagers: `gv_male01..05`, `gv_female01..05` (the generic voices)

| Moment | Line | Takes per voice | NameHash |
|---|---|---|---|
| Greeting (any time) | `c_chatter_greeting_hero` | 7 (all 10 voices; monks 5; pirates 4; Iki voices 3; samurai, ronin, bandits 1) | `0x023CBA509D33B6EE` |
| Greeting by day | `c_chatter_greeting_hero_daytime` | 3 (all 10; monks 1) | `0xE7C3CC30ADC2A52E` |
| Greeting by evening | `c_chatter_greeting_hero_evening` | 3 (all 10; monks 1) | `0xE7C3CD5ABC573515` |
| Answer to a bow | `c_chatter_greeting_hero_bow` [guess: the hero bowed] | 1 (all 10; monks 1) | `0xA3EF004710322BA5` |
| After the story acts | `c_chatter_greeting_hero_post_act1..4` | 5, 5, 3, 2 | (story-tied: avoid) |
| Thanks | `c_prisoner_rescued_thankyou` | 3 (all 10; monks 3; Iki 1) | `0x0831A817BFE8C714` |
| Thanks with a gift | `c_prisoner_rescued_give_gift` | 1 (all 10) | `0x39A3A8402579A6A1` |
| Lingering after help (a farewell) | `c_prisoner_rescued_linger` [guess on the words] | 5 (all 10; monks 3) | `0xAB06F4BF5B377CE2` |
| Met again | `c_prisoner_rescued_reapproach` | 3 (all 10; monks 3) | `0x63E498D9CF3A75AE` |
| Fear (a raid) | `b_genpop_cowering` | 7 (all 10) | `0x9248EAD60955ED1F` |
| Village freed | `o_reactions_azamo_*_congrats` / `_callout` | `gv_male01` 16, `gv_female01` 6, with `hero` 11 | Azamo's only; two-speaker exchanges |

- No generic villager has a "goodbye". The headman's farewell is `c_prisoner_rescued_linger` or
  nothing (a listen decides).
- Gossip and crier lines (`c_gossip_*`, `c_crier_*`) exist per town but name missions and places,
  and many are exchanges with `hero` lines (`c_crier_vendor_hint_01-02~hero`). Not for the roles.
- `ped_male`, `ped_female`, `ped_male_02..05`, `ped_female_02..04` have **only mission and scene
  lines** (`m_*`, a few `o_roadblock_*`): no greetings. `innkeep` 14 (`m_gp_ishikawa` only), `mteller01` 59 (the Legends
  storyteller). The voice fallback table (FEMALE-SAMURAI 3.1) maps `gv_female0N` to `yuna`, `yuriko`,
  `masako` for efforts only.

### 3.2 Merchants: `vend_*`

| Line | swordsmith | armorer | merchant | bowyer | trapper | ferryman | dyes (black / red / white) | NameHash |
|---|---|---|---|---|---|---|---|---|
| `c_vending_greeting_general-01` | 5 | 5 | 5 | 5 | 5 | 5 | 3 / 3 / 3 | `0x1705B94BE924AE80` |
| `c_vending_greeting_new_items-01` | 3 | 3 | 3 | 3 | 3 | 5 | 1 / 1 / 1 | `0x8D5E24022180B4C9` |
| `c_vending_attract-01` (calls the passer-by) | 5 | 5 | 5 | 5 | 5 | 5 | 3 / 3 / 3 | `0xA80B8C0AB06BE019` |
| `c_vending_goodbye-01` | 5 | 5 | 5 | 5 | 5 | 5 | 3 / 1 / 3 | `0x025A8A214C0AF1EB` |
| `c_vending_purchase_response` | 5 | 5 | 10 | 5 | 5 | 5 | 3 / - / 3 | (no `-01`) |
| `c_vending_sale_response` | | | 5 | | | | | |
| `c_vending_not_enough_gold-01` | 1 | 1 | 1 | 1 | 1 | 5 | 1 / 1 / 1 | `0x0D1C8E4AD3DD926D` |
| `c_vending_not_enough_room-01` | 1 | 1 | 1 | 1 | | | | |
| `c_vending_owned_upgrade-01` | 1 | 1 | 1 | 1 | | | | `0x50D82CE8B5FAB656` |
| `c_vending_intro-01`, `_intro_sword-01/03/04`, `_intro_armor-*`, `_merchant_armor-*` | the first meeting: a conversation with **`~hero` lines in between** (`c_vending_intro_sword-02~hero`) | | | | | | avoid |
| `*_iki` variants | 3 each | | | | | | Iki only |

Speaker hashes: `vend_swordsmith` `0xF63BC30D5B8CF650`, `vend_armorer` `0x60F3AF830F23B4D8`,
`vend_merchant` `0x4028C453108FC996`, `vend_bowyer` `0xA83F3E942650FB38`, `vend_trapper`
`0x60F3C1DAB3DE4BE2`, `gv_male01` `0x0FA7CCF99F6C8F58`, `gv_female01` `0xD574202E7B92B173`.
Per speaker: swordsmith 42 files, armorer 48, merchant 53, bowyer 44, trapper 44, ferryman 33,
dyes 19-22.

**Mapping to the roles** [guess on which vendor voice each location kind uses; the probe reads it]:

| Role (MACRO-LOOP 6.1) | Location | Voice | Greeting | On an action | Farewell |
|---|---|---|---|---|---|
| Headman | Town / MajorHub point | the nearest villager's `gv_*` | `_daytime` / `_evening`, else `c_chatter_greeting_hero` | Collect: `c_prisoner_rescued_thankyou` | `c_prisoner_rescued_linger` or none |
| Recruiter | the same | a villager's `gv_*` (a different person from the headman) | as the headman | Hire: `c_prisoner_rescued_give_gift` [guess] | none |
| Smith | Swordsmith (15), else Tailor (16) | `vend_swordsmith` / `vend_armorer` | `c_vending_greeting_general-01` | Upgrade / Reroll: `c_vending_purchase_response`; too few materials: `c_vending_not_enough_gold-01` | `c_vending_goodbye-01` |
| Trader | GeneralStore (18) | `vend_merchant` | `c_vending_greeting_general-01` | Buy: `c_vending_purchase_response`; swap: `c_vending_sale_response` | `c_vending_goodbye-01` |

## 4. Where the smiths and traders stand: the 14 villages [data]

From `occupation_dump_319.csv` (682 locations): 11 Towns and 3 MajorHubs (the Territory book's 14).
Region by `KiLevel.h`'s borders (y -2470 m, +2150 m) [guess: the borders are the dump's thirds].
Names only where a mission ties them (Azamo: `_cleared` `0xD7EA0B30325FDD34`; Komatsu:
`0x7D4567ED65DC69C0`, FORTRESS-REACT 2.2); the rest by their map label. Places in metres
(x, y, z); "-" = none within 120 m.

| # | Village (kind, label / key) | Place | Region | Swordsmith (15) | Tailor (16) | GeneralStore (18) | Others within 120 m |
|---|---|---|---|---|---|---|---|
| 1 | **Azamo** (Town, occupied 1; `loc:0x9988E08C5C2AC3FC`) | (-212, -6936) | Izuhara | - | 31 m (-206, -6966, 5) | 46 m (-191, -6977, 5) | Bowyer 67, Trapper 79 |
| 2 | **Komatsu** (Town, occupied 0; `loc:0x5B56FAB0C49A342C`) | (-1025, -5127) | Izuhara | 93 m (-964, -5197, 25) | 93 m (-1071, -5209, 22) | 43 m (-1018, -5170, 22) | Trapper 62 |
| 3 | MajorHub `0xB236ADC3B2E4AE69` | (-185, -4644) | Izuhara | 18 m (-203, -4642, 140) | 31 m (-180, -4675, 141) | - | Bowyer 52 |
| 4 | Town `0x51AD6CC99E3B0179` | (434, -3767) | Izuhara | - | - | 64 m (428, -3830, 47) | Trapper 85, Bowyer 106 |
| 5 | Town `0x77EFF9809BD01267` | (-1187, -3288) | Izuhara | - | - | - | (WhiteDye 389 m) |
| 6 | Town `0x28D812B28ABDBA63` | (-838, -945) | Toyotama | 34 m (-837, -911, 2) | - | 30 m (-866, -956, 3) | Trapper 15 |
| 7 | MajorHub `0x72624C027CD9868F` | (878, -793) | Toyotama | 77 m (806, -821, -1) | 62 m (816, -785, 3) | 8 m (886, -794, 1) | Bowyer 38, Trapper 47 |
| 8 | Town `0xB9EC3D65774BB465` | (-585, 373) | Toyotama | 40 m (-563, 340, 3) | 43 m (-570, 333, 3) | - (288 m at (-632, 89)) | Bowyer 40 |
| 9 | Town `0x726B66C29DB493E9` | (467, 650) | Toyotama | 6 m (467, 644, 34) | 43 m (424, 645, 34) | 16 m (458, 663, 34) | Trapper 14 |
| 10 | Town `0x7F1CF4D594B3858D` | (-839, 2016) | Toyotama | - | - | - (533 m) | - |
| 11 | Town `0x7F1CEC02A42C9997` | (522, 3959) | Kamiagata | - | - | - | - |
| 12 | Town `0x26691D0AC6151C5F` | (-981, 4271) | Kamiagata | - | - | - | - |
| 13 | Town, occupied 1 (`loc:0x5EA30085F5197EE7`) | (1033, 5252) | Kamiagata (or Iki: not told apart) | - | - | - | - |
| 14 | MajorHub `0x80BAF1C711271CD1` | (144, 5478) | Kamiagata (or Iki) | 22 m (158, 5494, 61) | 56 m (105, 5518, 65) | 35 m (159, 5510, 63) | Bowyer 32, Trapper 33 |

- **Counts**: Swordsmith 7 in the world, all 7 at villages 2, 3, 6, 7, 8, 9, 14; Tailor 9 (7 at
  villages); GeneralStore 26 (7 at villages, 9 within 30 m of one of the 10 refugee camps, the rest
  alone or by a camp further off); Bowyer 7, Trapper 20, one each of the dyes and the Ferryman.
- **Smith**: 7 villages have a Swordsmith; village 1 has only a Tailor (the armorer) and GeneralStore.
- **Trader**: 7 villages have a GeneralStore; 3 and 8 have none nearby.
- **No vendor location at all**: villages 5, 10, 11, 12, 13. There the smith and trader can only be at
  the centre with a villager's voice, or be left out.
- A location point is the vendor's map marker, not the person: the vendor's pawn stands near it when
  the town's `_shops` mission is Available [guess, strong: FORTRESS-REACT 2.2; the probe measures it].

## 5. The game's prompts at the roles [static + log]

### 5.1 What a Talk or Trade prompt is

- A **`CInteract`** (class 0xCE, 0x620 bytes, vtable `+0x11405C8`; subclasses 0xCF `CSharedInteract`,
  0xD0 `CExamineTarget`; neighbour 0xCD `CPromptSite`). Its `SInteractData` is inside it at `+0x2D0`:
  `ACTION_ICON` `+0x2DC`, `IS_NAVIGATION` `+0x2E4`, **`DEFAULT_TEXT` `+0x2E8` (the text id)**,
  `HOLD_TIME_REQUIRED` `+0x350`; then `UI_PROMPT` `+0x5C0` (a `CUiPrompt`), **the state `+0x5E0`**
  (set only by `SetState` `+0x6B02F0`, which calls the notifier `+0x6AE4A0`, events 0x6F..0x75),
  `IS_HIDDEN` `+0x5F7` (setter `+0x6B07E0`), its owner `+0x38`, place `+0x150`/`+0x120`
  (HAND-INTERACT-RESEARCH 1-2; `AutoTraverse.h`).
- **Talk prompts come from data**: the talk step's fields `TALKERS`, `FORCE_TALK`, `ATTRACT_RANGE`,
  `ATTRACT_CONVERSATION`, `TALK_INTERRUPTS_ATTRACT`, `AUTO_TALK_DISTANCE`, `USE_AUTO_TALK_LOCUS`,
  `MAIN_TALKER_OVERRIDE` (descriptors `+0x18B63A8` ..), and `ON_TALKED`, `CURRENT_TALKER`,
  `TALK_TO_HERO_JOB`, `TALKER_JOBS`, **`PROMPT_TEXT`** (`+0x18B8498`), `USE_TALK_JOB`, `CRIER_KIND`;
  the interact modifiers `CInteractMod` / `TalkInteractMod` / `RescueInteractMod` (`INTERACT_MOD`).
  None has a function: they are authored step data. Vendors: the location kinds `Vendor`,
  `VendorSwordsmith` .. `VendorFerryman`, `SHOPK`, `SHOPK_FOR_UPGRADES`, and the shop missions
  (`m_am_<town>_shops`) [static].
- **The mod sees them all already**: the notifier hook (`hand interact: the interact notifier found
  (+0x6AE4A0) ... the hook installed`, live today) and the walk-up probe (`walkup: prompt seen:
  interact X text <id> ...`). **No talk or vendor text id is logged yet**: today's logs hold only
  `988D64CD572740B8` (Collect, 3) and `97011CB9214CD185` (unnamed, 1); WALKUP-INTERACTIONS 11 lists
  seven more unnamed ids [log]. `Walkup.h` has the rows `talk` and `vendor` (`Act::Talk`, no id), and
  `Interaction.h` keeps talk walk-up off (`kAutoTalk = false`).

### 5.2 Ways to give a role a prompt

| Way | How | Verdict |
|---|---|---|
| **a. The vendor's own prompt** (smith, trader) | When `_shops` is Available the game's merchant stands with its own Trade/Talk CInteract. The mod knows it by its text id (one walk-past) and its place (within a few metres of the Swordsmith / GeneralStore point). While it is CURRENT (state 1), the mod's walk-up gesture opens **our Talk page**; the right trigger / Y still takes the game's own shop (game gear, screen 33 / 59-62). The Talk page's "Trade" answer can do the same by `SetState(interact, 2)` (the path the walk-up already uses) | **Recommended** for the smith and trader: the game's prompt on the game's person, nothing created |
| **b. The mod's own prompt** (headman, recruiter; villages without vendors) | No CInteract exists at the centre. The mod draws its own one-word prompt ("Talk") at the role's place in the VR view (MACRO-LOOP 6.2: within 3 m, facing it) and the gesture opens the page | **Recommended** for the headman and recruiter, and v1's fallback everywhere |
| c. Re-text a game prompt | Write another text id into a nearby CInteract's `DEFAULT_TEXT` (`+0x2E8`) | No: it changes a real prompt's meaning; the prompt UI may cache the text [unknown]; a write into a game object |
| d. Move a game prompt | Change a CInteract's place or owner (`+0x120`, `+0x38`) | No: owner links and its `CPromptSite` are not understood |
| e. Make a new CInteract | The class record (`+0x17CC3C0 + 0xCE*0xA0`) has a factory, but a prompt needs its data, an owner, the interact system's registration and a `CUiPrompt` | Not reachable with what is known; research after the beta if ever |
| f. Hide the vendor's own prompt | `IS_HIDDEN` by its setter `+0x6B07E0` (`auto_traverse.txt hide` does this for traversals) | Only if the owner wants one prompt (ours) at the vendor |

## 6. Version 1 (silent), unchanged

Nothing in this research blocks v1: the Talk page is ours, the prompt is ours (way b) or the vendor's
(way a), and no sound is played but the panel's.

## 7. Risks

1. **The words.** Greetings to "the hero" may say a name or a title ("Lord Sakai", "my lord",
   "Ghost") [guess]. Player-facing words must stay gender-neutral (AGENT-RULES-BETA), and the
   creator's woman option is planned: **every chosen line needs a listen** by the owner. Prefer
   `_daytime` / `_evening`; skip `_post_act*` (story-tied) and the `_iki` lines outside Iki.
2. **A live person is needed.** Paths A and B both resolve the speaker from a pawn (A calls the
   pawn's `vtable+0x1A0` when no speaker is given; B refuses a null pawn). The mod must find the
   role's real person (vendor pawn, a villager with the civilian flag `0x20000`) near the spot. No
   person: no voice (v1 behaviour). Path A with an explicit speaker and no pawn may play without a
   place [guess]; not to be tried first.
3. **The game thread.** All paths run on it; a call from another thread races the dialogue manager.
4. **The handle.** Ref-counted; a leak keeps a voice object alive, an early release may cut the line
   [static, medium].
5. **Double greetings.** The game's own shop may play `c_vending_greeting_general` itself when its
   menu opens, and the attract call when walking past. The mod speaks only when **our** page opens,
   not when the game's shop does.
6. **The line must be loaded.** `+0xAC7FC0(line)` false means nothing plays (the systemic lines are
   very likely resident in the open world [guess]); log it, do not retry in a loop.
7. **The one-speaker fallback** (HeroVoice.h): a line only one speaker has plays in that voice
   whatever speaker is asked. Every line in the 3.1/3.2 tables is spoken by all the voices of its
   group, so this does not bite there; it would for story lines.
8. **Subtitles.** Whether path A shows the game's subtitle for the line is [unknown]; if it does, the
   words are the game's, not the Talk page's text.
9. **The resolver hook.** It sees every call; it acts on `hero` only, so a villager's line passes. The
   planned `hush` filter (OWN-STORY 5) sits after the line player's resolve and does not see path A.
10. **Another game build.** Pattern-check `+0x9979A0` and `+0x5B4DB0`'s first bytes, as the resolver
    hook does; off with one log line when they differ; never in safe mode.

## 8. Recommendation for version 2

1. **One read-only probe bout first** (section 9: P1 + P2), at one freed village with shops: the
   talk and vendor text ids, the vendor pawn and its voice, and which path the game itself uses for
   its vendor greetings.
2. **Speak by path A**: `+0x9979A0(lib, &handle, line, pawn)` on the game thread, the pawn being the
   role's real person, the line from the role table (3.2 "Mapping"), checked first with
   `+0xAC7FE0(line, speaker)` where the speaker is read the game's way (2.2). One log line per line
   said: `dialogue: the smith says c_vending_greeting_general-01 -> PLAYS ...~vend_swordsmith+03 (person
   X, 2.1 m)` (the resolver hook's line gives the file). Release the handle when the line ends or the
   page closes.
3. **Greeting when the Talk page opens, a farewell on Leave, one answer per action** (Upgrade,
   Reroll, Hire, Collect), at most one line per 4 s per role [guess on the pace], never in a fight.
4. **Prompts**: way a (the vendor's own prompt, by its text id) for the smith and trader; way b (the
   mod's own) for the headman, the recruiter, and the five villages without vendor locations.
5. **Behind its own switch** (the dialogue package's `dialogue.txt` word `voices`), shipped on only
   after a headset pass; v1 stays the default meanwhile.
6. **Later**: path B once the greeting's bark id is known (the game's own variety and cooldowns);
   path D (an exact line through the resolver) only if path A cannot reach a line.

Pure parts for selftests (WP5 owns them): the role -> line table, the time-of-day choice
(`_daytime` / `_evening`), the pacing and the "no person, no voice" rule.

## 9. Probes for v2 (not built; read only; off by default)

- **P1. The prompt ids (no code).** `walkup.txt` `probe` (shipped) at a merchant and at a villager
  with a Talk prompt: `walkup: prompt seen: interact X text <id> ...`, said aloud on the recording.
  Fills the `talk` and `vendor` rows of `Walkup.h`.
- **P2. The voice paths (code, small, behind a dev word, e.g. `dialogue.txt probe`).** Record-only
  hooks at `+0x5B4DB0` (out, line, a4, pawn, speaker), `+0x699F30` (pawn, bark id, flags, priority)
  and `+0xB627A0` (conv, group id, role), each logged once per id with the caller, the pawn's kind and
  its speaker by 2.2; the resolver hook logs the found file for non-hero speakers on the same thread
  under the same word. One line each:
  `dialogue probe: bark 0x... on person X (gv_male03, kind 14) from +0x... -> c_chatter_greeting_hero~gv_male03+05`.
  It answers: the greeting's bark id (path B), whether the merchants' lines come by path A, B or C,
  and the vendor pawn's voice.
- **P3. One line on demand (the build's first step, behind the same word).** `dialogue.txt say <line>`
  asks path A on the nearest person within 3 m once; logs `said: <file> on <person>, handle X` or
  why not.

## 10. What is a guess

- Path A's argument meanings beyond `out`, `line`, `pawn` (the audio world, the category, the float
  and the last int); that it plays with no extra setup; whether its load passes `+0x5B60D0`; the
  handle's release.
- The bark entry's flags bit meanings (bit 0 "force" past the pawn's bark slot, bit 1 stored in the
  result) and the float arguments.
- The meanings of the line names (`_bow`, `_linger`, `_give_gift`) and what they say: no audio was
  read; a listen decides.
- Which `vend_*` voice each vendor location kind uses, and that the vendor pawn stands within a few
  metres of its map point once `_shops` is Available.
- The region of villages 13 and 14 (Kamiagata or Iki); the names of villages 3 to 14.
- That a Talk prompt's text id is the same in every village (ids are localisation keys).

## Address table (v1053.9.1110.1020)

| What | Address |
|---|---|
| Resolver (line, speaker -> file) | `+0xAC8290` |
| The line table; lookup; "line exists"; "line has speaker"; speaker search | `+0x181CA80`; `+0xAC8160`; `+0xAC7FC0`; `+0xAC7FE0`; `+0xAC8210` |
| Legends class voices (name hashes) | `+0x1208500` |
| **Direct line on a pawn**; its wrappers; their natives | **`+0x5B4DB0`**; `+0x9979A0`, `+0x997BC0`; `+0xD09660`, `+0xD09830` (table `+0x1996428`, `+0x1996450`) |
| Voice play object | `+0x5B48C0` (-> `+0x5B4600`, `+0x5B5880`) |
| Bark on a pawn; bark start; bark line pick; bark registry | `+0x699F30`; `+0xB6B2E0`; `+0xB66600`; `+0x1ED1FD0` |
| Dialogue manager singleton | `+0x35045A0` |
| Barking-enabled byte; its setter | `[pawn+0x6B3]`; `+0x69F9B0` |
| Conversation line pick; line player; deferred line message; group lookup | `+0xB627A0`; `+0xB63450`; `+0xB66F40`; `+0xB6B210` |
| Voice-file loader; its return in the line player | `+0x5B60D0`; `+0xB636CB` |
| `REQUEST_WARNING_BARK` (shift by one corrected) | `+0xCEDA30` -> `+0xCCEDB0` -> `+0xAF1C30` -> `+0x699F30` |
| Pawn voice getters (vtable `+0x1A0`) | persons `+0x697090` (`[[pawn+0x3E90]+0x40]`); hero `+0x8EF8D0` |
| Member's voice override | `[[pawn+0x3E90]+0x58]` |
| Event `Bark` (0xA); the dispatcher | names `+0x17BAC00`; `+0x1CF2A30` |
| CInteract: vtable; SetState; notifier; set hidden | `+0x11405C8`; `+0x6B02F0`; `+0x6AE4A0`; `+0x6B07E0` |
| `speaker` / `listener` role hashes | `0x701B4D16058B` / `0x298993DFFE648A` |

## Method

- **Static**: the resolver's callers and the line player read from the scratch disassembly
  (`all.asm` of the pinned exe); the natives' descriptors from the exe's `.data` (name `+0`,
  function `+0x28`; the registrar's shift by one checked on `REQUEST_WARNING_BARK`: the function in
  its own slot, `+0xCF3880`, returns a step's float and belongs to `PULL_TIME_FOR_STEP`); name hashes
  computed with `NameHash` and searched for in the exe (none of the line or speaker names is in it:
  they live in the game's data). Scratch scripts only, not committed.
- **Data**: the voice archive's file list (names only) counted by speaker and line; the occupation
  dump's locations paired by distance (a scratch script).
- **Logs**: `tsushimavr.log` (today, the resolver hook and the notifier lines), `tsushimavr*.log`
  (the prompt ids), `story_probe_2..5.log` (the loader's callers).
- **Clean room**: no other game's or mod's code or assets; no game audio read; nothing of the game's
  data in the repo (names, hashes, places and counts only).
- Nothing was run in the game, and nothing was written to the game folder or saves.
