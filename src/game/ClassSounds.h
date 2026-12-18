#pragma once

// The Legends class's own attack efforts for the onryō (docs/SAMURAI-CREATOR-RESEARCH.md 9.3 and 11).
// Pure: no game or Windows code, tested by samurai_creator_selftest. The game's side: the pack request
// in LegendsBridgeGame.cpp (legendsbridge::SetClassSounds), the switches and the post in
// HeroVoiceGame.cpp (herogrunts::SetClassSounds, herogrunts::PostPending).
//
// creator.txt `classsounds pack` (round 1; `on` is now ClassBank.h). Development, shipped off. With a class on the Samurai
// page's Sounds row:
// 1. The Legends sound package `legends_mode_sound.sprig` is asked for beside the story's own
//    `single_player_sound.sprig`, through a pack request of the mod's own (the Legends bridge's
//    NewPackReq / RegisterReq / AddPackToReq, ENSURE_DEFAULT_CHARACTERS' calls), category 0x23 (the
//    category the audio manager gives the mode's sound package). Its banks then load through the
//    game's own bank handler (+0x5B3A60 -> AK::SoundEngine::LoadBankMemoryView).
// 2. Each time the game hero's effort (0x8000A271, dropped by `grunts off|breaths`) is posted, the
//    class effort 0x0F446139 is posted on the same sound object instead, with the switches
//    `hero_player` = local and `hero_legends_archetype` = the class set on that object first.
//
// [static, build v1053.9.1110.1020, read 2026-12-18]
// - The pack resolver +0x91CE00 counts the packages every request wants, per category, in the
//   requests' order, against a per-category limit (u16[36] at +0x1CF3E82, filled at runtime: zero in
//   the image). A request that would pass a limit gets NONE of its packages (all-or-nothing: the
//   request's byte +0x5E is 0 from NewPackReq), and the requests are kept sorted by priority, lowest
//   first (RegisterReq +0x91C5D0). The audio manager's request (+0x20B6AD0 + 0x160) has priority 3
//   (NewPackReq at +0x5B94D3); ENSURE's and bridge_load's 1.
//   So a request of ours at priority 1 holding a second category-0x23 package, with a limit of 1,
//   would come FIRST and starve the audio manager's request: init_sound, common_sound and
//   single_player_sound all unwanted at once. Hence: priority 8 (after the audio manager's), and the
//   request is made only when the runtime limit leaves a free category-0x23 slot (SlotFree): with
//   no slot, nothing is sent and the log says the limit.
// - The pack loader's state step (+0x9A09BC) checks the same limit (the pool config +0x1CF3E80, 0x4A
//   bytes, the limits at +2) before a package of the category moves on: consistent with the resolver.
// - Only the audio manager's three variants (+0x5B7480, +0x5B77A0, +0x5B7910) add category-0x23
//   packages; no code found waits on the category's bit (35) by a constant.
// - [guess] Wwise keeps the copy already loaded when a second bank holds the same object ids (720
//   objects and 26 media are in both banks): not confirmed from Audiokinetic's public documentation.
// - [guess] the package is 53 MB resident; which heap it comes from is not read.

#include <cstdint>
#include <cstdio>
#include <string>

namespace tsv::classsounds {

// creator.txt `classsounds`: off; on (the class efforts' own small bank, ClassBank.h: no package
// request); pack (round 1's path, kept for comparison: legends_mode_sound asked for through a pack
// request, only with a free category-0x23 slot).
enum class Mode : uint8_t { Off, Bank, Pack };

inline const char* ModeName(Mode m) {
    switch (m) {
        case Mode::Bank: return "on (the class efforts' own bank, built from the install, handed to Wwise)";
        case Mode::Pack: return "pack (legends_mode_sound asked for through a pack request; comparison only)";
        default: return "off (silence in place of the hero's efforts)";
    }
}

// The packages (the game's name hash, h = h*101 + c, of "<name>.sprig").
inline constexpr uint64_t kPackHash = 0x394B4DE1C683CEA9ull;       // legends_mode_sound.sprig
inline constexpr uint64_t kStoryPackHash = 0x6415E8FB8A544829ull;  // single_player_sound.sprig
inline constexpr int kSoundCategory = 0x23;  // the mode's sound package (+0x5B7538)
inline constexpr int kCategories = 36;       // AddPackToReq refuses 0x24 and up (+0x91CCB7)
inline constexpr int kPriority = 8;          // after the audio manager's own request (priority 3)
inline constexpr int kAudioPriority = 3;     // its NewPackReq (+0x5B94C9: lea edx, [rdi+3], rdi 0)

// The Wwise ids (FNV-1 of the lower-case names; the Legends bank's HIRC, LEGENDS-CLASS-SOUNDS 4).
inline constexpr uint32_t kClassEffort = 0x0F446139;  // the class effort event
inline constexpr uint32_t kHeroPlayer = 0xED107B4B;   // switch group hero_player
inline constexpr uint32_t kLocal = 0xF44F784A;        // ... = local
inline constexpr uint32_t kArchetype = 0xC06D339E;    // switch group hero_legends_archetype
inline constexpr int kClassCount = 5;                 // the Sounds row: none, then the four classes
// The Sounds row's options (none, Samurai, Hunter, Ronin, Assassin; HeroVoice.h kClassSpeakers) ->
// the bank's values (warrior, hunter, strategist, assassin).
inline constexpr uint32_t kArchetypeValues[kClassCount] = {0, 0x24BAA909, 0x2809035F, 0xCFCB35A7, 0x58936136};
inline constexpr const char* kArchetypeNames[kClassCount] = {"none", "warrior (the Samurai)", "hunter (the Hunter)",
                                                             "strategist (the Ronin)", "assassin (the Assassin)"};

inline uint32_t ArchetypeValue(int option) {
    return option > 0 && option < kClassCount ? kArchetypeValues[option] : 0;
}
inline const char* ArchetypeName(int option) {
    return option >= 0 && option < kClassCount ? kArchetypeNames[option] : "none";
}

// --- The pieces of the game's code, found by their bytes (LegendsBridgeGame.cpp) ---------------

// In the resolver (+0x91D3E2): movsx rcx, byte [rsi+8] (the entry's category); ...; lea rdx, [the
// limits]; cmp r10w, [rdx+rcx*2].
inline constexpr uint32_t kLimitAt = 0x91D3E2;
inline constexpr char kLimitPattern[] =
    "48 0F BE 4E 08 4C 8D 5D 70 45 0F B7 14 4B 4D 8D 1C 4B 48 8D 15 ?? ?? ?? ?? 66 44 3B 14 4A";
inline constexpr size_t kLimitSize = 30;
inline constexpr uint8_t kLimitField = 21, kLimitEnd = 25;
// In the pack loader's step (+0x9A0B30): lea r8, [the pool config]; lea rdx, [...]; mov eax,
// [rbx+0xD0]; cmp eax, ebp. The limits are the config's +2: a second, independent read of the place.
inline constexpr uint32_t kPoolAt = 0x9A0B30;
inline constexpr char kPoolPattern[] = "4C 8D 05 ?? ?? ?? ?? 48 8D 15 ?? ?? ?? ?? 8B 83 D0 00 00 00 3B C5";
inline constexpr size_t kPoolSize = 22;
inline constexpr uint8_t kPoolField = 3, kPoolEnd = 7;
inline constexpr uint32_t kPoolLimits = 2;
// The warp's sound step (+0x91AC1B): mov edx, 6; ...; lea rcx, [the audio manager]; call the mode's
// sound package chooser (+0x5B7480).
inline constexpr uint32_t kWarpAt = 0x91AC1B;
inline constexpr char kWarpPattern[] = "BA 06 00 00 00 4C 89 A6 F8 01 00 00 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ??";
inline constexpr size_t kWarpSize = 24;
inline constexpr uint8_t kWarpMgrField = 15, kWarpMgrEnd = 19, kWarpCallField = 20, kWarpCallEnd = 24;
// The chooser's first bytes: ...; lea rcx, [game]; call IsLegends; mov rdx, [rsi+0x160] (its request).
inline constexpr char kChooserPattern[] =
    "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 48 83 EC 20 48 8B F1 8B EA 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? "
    "48 8B 96 60 01 00 00";
inline constexpr uint32_t kAudioRequest = 0x160;  // the audio manager's own pack request
// The resolver's list of the packages it keeps (requests +0x18, its head): each node +0 the next,
// +0x10 the pack hash, +0x18 its category, +0x20 the pack, +0x28 its loader (+0x64 its state); the
// pack's byte +0xB9 (read for the log only: its meaning is not known).
inline constexpr uintptr_t kKeptHead = 0x18, kNodeNext = 0x00, kNodeHash = 0x10, kNodeCategory = 0x18,
                           kNodePack = 0x20, kNodeLoader = 0x28, kLoaderState = 0x64, kPackByte = 0xB9;

// The limit table is the pool config's +2 (both found by their bytes).
inline bool LimitsAgree(uint32_t limits, uint32_t pool) { return limits && pool && pool + kPoolLimits == limits; }

// --- The free slot ---------------------------------------------------------------------------

// `limit`: the runtime limit of category 0x23; `others`: the distinct category-0x23 packages the
// other requests want now (ours not counted). A slot is free when ours fits beside them.
inline bool SlotFree(int limit, int others, const char** why) {
    const char* w = nullptr;
    if (limit <= 0 || limit > 64) w = "the category limit is not readable (0, or not a count)";
    else if (others < 1) w = "no other request wants a category-0x23 package (the audio manager's should): not now";
    else if (others + 1 > limit) w = "the game allows no second category-0x23 package (its limit is taken)";
    if (why) *why = w ? w : "a category-0x23 slot is free beside the story's sound package";
    return w == nullptr;
}

// --- The request's state, one decision per tick (the game's thread) ------------------------------

enum class State : uint8_t { Off, Held, Refused };
enum class Do : uint8_t { Nothing, Wait, Request, Drop, Refuse, Forget };

inline const char* StateName(State s) {
    switch (s) {
        case State::Off: return "off";
        case State::Held: return "held";
        default: return "refused";
    }
}

struct Input {
    bool wanted = false;      // creator.txt `classsounds pack` and a class on the Sounds row
    bool playing = false;     // the samurai is played
    bool guardOk = false;     // the Legends bridge's guard (every piece of the pack request found)
    bool found = false;       // the limits, the audio manager and its request found by their bytes
    bool listed = false;      // the pack table lists legends_mode_sound.sprig
    bool modeStory = false;   // the mode byte reads 0 (never written)
    bool audioFirst = false;  // the audio manager's request is registered, with a lower priority than ours
    bool slotFree = false;    // SlotFree
    bool flowOk = false;      // ENSURE's own flow test and its world name
};

struct Decision {
    State next = State::Off;
    Do act = Do::Nothing;
    const char* why = "";
};

// Refused stays until the word or the class goes (one try per wish: nothing retries by itself).
inline Decision Decide(State s, const Input& in) {
    Decision d;
    d.next = s;
    if (!in.wanted) {
        if (s == State::Held) {
            d.next = State::Off;
            d.act = Do::Drop;
            d.why = "no class chosen, or `classsounds` is not on";
        } else if (s == State::Refused) {
            d.next = State::Off;
            d.act = Do::Forget;
            d.why = "no class chosen, or `classsounds` is not on";
        }
        return d;
    }
    switch (s) {
        case State::Off:
            if (!in.playing) return d;
            d.next = State::Refused;
            d.act = Do::Refuse;
            if (!in.guardOk) d.why = "the Legends bridge's guard FAILED (the pack request's pieces)";
            else if (!in.found) d.why = "the category limits or the audio manager's request NOT found by their bytes";
            else if (!in.listed) d.why = "the pack table does not list legends_mode_sound.sprig";
            else if (!in.modeStory) d.why = "the mode byte is not 0 (single player)";
            else if (!in.flowOk) {
                d.next = State::Off;
                d.act = Do::Wait;
                d.why = "waiting for the game's flow (ENSURE's own test)";
            } else if (!in.audioFirst) d.why = "the audio manager's request is not registered ahead of ours";
            else if (!in.slotFree) d.why = "no free category-0x23 slot";
            else {
                d.next = State::Held;
                d.act = Do::Request;
                d.why = "every check passed";
            }
            return d;
        case State::Held:
            if (!in.modeStory) {
                d.next = State::Refused;
                d.act = Do::Drop;
                d.why = "the mode byte is no longer 0";
            }
            return d;
        case State::Refused:
            return d;
    }
    return d;
}

// --- The post -----------------------------------------------------------------------------------

// The game's own post of the class effort (an animation's sound track may name it) this close to the
// hero's effort: ours is skipped, so one effort plays, not two.
inline constexpr uint64_t kGameOwnWindowMs = 250;
// A pending effort older than this is dropped (the game's thread was away: a load).
inline constexpr uint64_t kStaleMs = 500;

inline bool GameOwnRecent(uint64_t nowMs, uint64_t gameOwnAtMs) {
    return gameOwnAtMs && nowMs >= gameOwnAtMs && nowMs - gameOwnAtMs <= kGameOwnWindowMs;
}

// The minute's tally of the class efforts.
struct Tally {
    uint32_t asked = 0;      // the hero's effort dropped with the class sounds held
    uint32_t played = 0;     // posted, Wwise gave a playing id
    uint32_t notPlayed = 0;  // posted, Wwise gave none (the event not loaded, or the object unknown)
    uint32_t gameOwn = 0;    // the game posted the class effort itself
    uint32_t skipped = 0;    // ours skipped: the game's own was just posted
    uint32_t stale = 0;      // ours dropped: too old when the game's thread came
    uint32_t switchFails = 0;
    bool Any() const { return asked || played || notPlayed || gameOwn || skipped || stale || switchFails; }
};

inline std::string TallyLine(const Tally& t, unsigned seconds) {
    char buf[320];
    std::snprintf(buf, sizeof(buf),
                  "in %u s the class efforts: %u asked (the hero's effort dropped), %u PLAYED, %u not played (Wwise "
                  "gave no playing id: the bank not in?), %u skipped (the game's own just played), %u too old, %u "
                  "posted by the game itself, %u switch calls refused",
                  seconds, t.asked, t.played, t.notPlayed, t.skipped, t.stale, t.gameOwn, t.switchFails);
    return buf;
}

}  // namespace tsv::classsounds
