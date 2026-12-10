#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "game/MainMenu.h"  // NameHash, kTitleWorldHash

// The REAL Legends menu scene behind the Ghost title menu (title_scene.txt, off with no file;
// docs/MAIN-MENU.md "The Legends scene behind the title"). The owner, after the red grade:
// "No, we need an actual wiring; take a look for the address from the research."
//
// What the game does [static, build v1053.9.1110.1020]:
// - Every warp goes through RequestWarp(game, request, params) at +0x918350. The request
//   (built by +0x9239B0, about 0x1B8 bytes, freed by +0x50ED20) holds the package (+0x100),
//   the world (+0x108) and the mission paths (+0x118: an array of 0x38-byte paths, up to five
//   name hashes and a count). The params (0x38 bytes on the caller's stack) hold the flags
//   (+0x20), copied to the warp object's +0x218.
// - The Ghost title: WarpForTitleWorld (+0x50FB20) sends world "ghost_title" (the literal at
//   +0x112D2A8, refcount 0), no missions, flags 0x200303. Its call returns to +0x50FC9B.
// - Legends' menu: +0x864B30 sends world "tsu" (the literal at +0x112ED28) with one mission
//   path {m_lm_menu, t_menu} added by +0x923B70(request, path, 1), flags 0x6622011.
// - The world's name hash is stored at the game object's +0x1E9C8 by +0x59C270 (when a warp
//   loads its world), and is read only by IsTitleWorld (+0x50FD50): the game's 17 title
//   checks (no saving, the title's settings, a script native) all ask that one field.
//
// What the mod does, by the file's word:
// - probe: logs every warp request (who asked, the world, the package, the mission paths,
//   the flags), each world the game loads, and each warp's states; changes nothing.
// - legends (approach a): the title's warp is sent to "tsu" with Legends' menu mission path,
//   and while that island is up as the title, its hash is stored as ghost_title's, so the
//   game's title checks (and the mod's own) still say "the title". The first warp that is
//   not the title's (Continue, Load, New Game) gives the island its own hash back when it
//   reaches LoadWorld, as the game's own title does.
// - mission (approach b): the title's warp keeps ghost_title and gets Legends' menu mission
//   path added (its camera placer and its look, if a mission of the island loads there).
//
// Every write is behind byte checks; any surprise in a request leaves it as the game made it
// (ghost_title). This header is the pure part, tested offline by title_scene_selftest.
namespace tsv::titlescene {

enum class Mode { Off, Probe, Legends, Mission };

inline const char* ModeName(Mode mode) {
    switch (mode) {
        case Mode::Probe: return "probe";
        case Mode::Legends: return "legends";
        case Mode::Mission: return "mission";
        default: return "off";
    }
}

// Which flags the swapped title warp is sent with (legends only).
enum class FlagsFrom { Title, Legends, Custom };

inline const char* FlagsName(FlagsFrom from) {
    switch (from) {
        case FlagsFrom::Legends: return "legends";
        case FlagsFrom::Custom: return "custom";
        default: return "title";
    }
}

// title_scene.txt. No file: off.
struct Settings {
    Mode mode = Mode::Off;
    FlagsFrom flags = FlagsFrom::Title;
    uint32_t customFlags = 0;
    int tries = 3;       // swaps a launch at most (the boot's title and quits to the title)
    int bounceS = 20;    // a title warp this soon after the swapped island loaded: it bounced
};

inline constexpr int kMinTries = 1, kMaxTries = 10;
inline constexpr int kMinBounceS = 0, kMaxBounceS = 600;  // 0: no bounce rule

// --- What the game has (title_scene_selftest checks the hashes against the names) ---------

inline constexpr uint64_t kTitleWorldHash = mainmenu::kTitleWorldHash;  // "ghost_title"
inline constexpr uint64_t kIslandHash = 0x0000000000123C28ull;           // "tsu"
inline constexpr uint64_t kMenuMissionHash = 0x1085E9F04A374F5Dull;      // "m_lm_menu"
inline constexpr uint64_t kMenuTaskHash = 0x0000011E30490D44ull;         // "t_menu"
inline constexpr uint64_t kTrainingHash = 0x3654F4D5FBD66BC4ull;         // "m_lm_training"

// The flags of the two warps, and the one bit that matters to RequestWarp itself: with 0x100
// the warp is queued (game +0x98) for the game's next update, without it it starts at once
// (+0x50FDB0). The title's warp is queued, so the swapped one keeps 0x100 whatever is asked.
inline constexpr uint32_t kTitleFlags = 0x200303;
inline constexpr uint32_t kLegendsFlags = 0x6622011;
inline constexpr uint32_t kQueued = 0x100;
inline constexpr uint32_t kLoadsWorld = 0x1;  // LoadWorld looks the world up and loads it

// The request (+0x9239B0) and the params, as the two warps fill them.
inline constexpr uintptr_t kReqPackage = 0x100;   // refcounted string (count +0, text +4)
inline constexpr uintptr_t kReqWorld = 0x108;     // refcounted string
inline constexpr uintptr_t kReqPaths = 0x118;     // the mission paths: pointer
inline constexpr uintptr_t kReqPathCount = 0x120; // int
inline constexpr uintptr_t kReqSpawns = 0x140;    // a second list (+0x923B10), pointer
inline constexpr uintptr_t kReqSpawnCount = 0x148;
inline constexpr uintptr_t kReqCheckpoint = 0x158;  // int, -1 none
inline constexpr size_t kPathSize = 0x38;         // hashes[5], count (+0x28), value (+0x30)
inline constexpr int kPathHashes = 5;
inline constexpr uintptr_t kPathCount = 0x28;
inline constexpr uintptr_t kPathValue = 0x30;
inline constexpr uintptr_t kParamByte = 0x18;     // WarpForTitleWorld's second argument
inline constexpr uintptr_t kParamFlags = 0x20;
inline constexpr uintptr_t kParamExtra = 0x24;
// The warp object (0x320, +0x913660): the request is copied to +0x30, so its world is at
// +0x138; the flags at +0x218; the state at +0x208.
inline constexpr uintptr_t kWarpWorld = 0x138;
inline constexpr uintptr_t kWarpFlags = 0x218;
inline constexpr uintptr_t kWarpState = 0x208;

// A mission path as +0x923B70 reads it (+0x864B30 builds one on its stack).
struct Path {
    uint64_t hashes[kPathHashes];
    int32_t count;
    int32_t pad;
    uint64_t value;
};
static_assert(sizeof(Path) == kPathSize);
static_assert(offsetof(Path, count) == kPathCount);

inline Path MenuPath() {
    Path p{};
    p.hashes[0] = kMenuMissionHash;
    p.hashes[1] = kMenuTaskHash;
    p.count = 2;
    return p;
}

// The warp's states (their names at +0x180BD00, in order).
inline constexpr const char* kStateNames[] = {
    "Pending", "Start", "HideScreen", "UnloadStart", "UnloadHero", "UnloadRestWorld",
    "WaitForNetConnection", "LoadPackManifest", "WaitForTCSQuery", "LoadStory",
    "ResolveCheckpoint", "ResolveWorld", "FinishInstall", "LangCheck", "LangAbortPulse",
    "LangUnloadText", "LangLoadText", "LangCheckAudio", "LangUnloadAudio", "LangLoadAudio",
    "PlayMovieDuringWarp", "SyncPackManifest", "WaitForNetworkPacks", "LoadNetworkPacks",
    "LoadWorld", "SpawnHero", "LoadRequiredPacks", "SpawnMissionWorld", "SpawnMission",
    "WaitForNetPosition", "LoadRegion", "SetTransforms", "StartMission", "WaitForTerrainDraw",
    "WaitForPathManager", "WaitForCharacterPacks", "WaitForPipelines", "WaitForTextures",
    "WaitForClientsReady", "WaitForCoopChecks", "WaitForUserInput", "Settle", "Release",
    "Done"};
inline constexpr int kStateCount = static_cast<int>(sizeof(kStateNames) / sizeof(kStateNames[0]));
inline constexpr int kStateLoadWorld = 0x18;
inline constexpr int kStateDone = 0x2B;
static_assert(kStateCount == kStateDone + 1);

inline const char* StateName(int state) {
    return state >= 0 && state < kStateCount ? kStateNames[state] : "?";
}

// A hash the research named, or nullptr.
inline const char* KnownName(uint64_t hash) {
    if (hash == kTitleWorldHash) return "ghost_title";
    if (hash == kIslandHash) return "tsu";
    if (hash == kMenuMissionHash) return "m_lm_menu";
    if (hash == kMenuTaskHash) return "t_menu";
    if (hash == kTrainingHash) return "m_lm_training";
    return nullptr;
}

// --- The file -------------------------------------------------------------------------------

namespace detail {

inline bool Space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

inline std::string Lower(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}

// A whole number in [lo, hi]: decimal, or hex with 0x.
inline bool Number(const std::string& text, long long lo, long long hi, long long* out) {
    if (text.empty()) return false;
    const bool hex = text.size() > 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X');
    char* end = nullptr;
    const long long v = std::strtoll(text.c_str(), &end, hex ? 16 : 10);
    if (end != text.c_str() + text.size() || v < lo || v > hi) return false;
    *out = v;
    return true;
}

}  // namespace detail

// One line: a mode word (off, probe, legends, mission), "flags title|legends|0x...",
// "tries N", "bounce S", empty, or a "#" comment (also after the words). False if it is not
// understood: it then changes nothing.
inline bool ParseLine(std::string line, Settings* s) {
    const size_t hash = line.find('#');
    if (hash != std::string::npos) line.resize(hash);
    std::string words[3];
    int n = 0;
    size_t at = 0;
    while (at < line.size()) {
        while (at < line.size() && detail::Space(line[at])) ++at;
        if (at >= line.size()) break;
        size_t end = at;
        while (end < line.size() && !detail::Space(line[end])) ++end;
        if (n == 3) return false;
        words[n++] = line.substr(at, end - at);
        at = end;
    }
    if (n == 0) return true;
    const std::string key = detail::Lower(words[0]);
    if (n == 1) {
        if (key == "off") s->mode = Mode::Off;
        else if (key == "probe") s->mode = Mode::Probe;
        else if (key == "legends") s->mode = Mode::Legends;
        else if (key == "mission") s->mode = Mode::Mission;
        else return false;
        return true;
    }
    if (n != 2) return false;
    const std::string value = detail::Lower(words[1]);
    long long v = 0;
    if (key == "flags") {
        if (value == "title") {
            s->flags = FlagsFrom::Title;
        } else if (value == "legends") {
            s->flags = FlagsFrom::Legends;
        } else if (detail::Number(value, 1, 0xFFFFFFFFll, &v) && value.size() > 2 &&
                   value[1] == 'x') {
            s->flags = FlagsFrom::Custom;
            s->customFlags = static_cast<uint32_t>(v);
        } else {
            return false;
        }
        return true;
    }
    if (key == "tries" && detail::Number(value, kMinTries, kMaxTries, &v)) {
        s->tries = static_cast<int>(v);
        return true;
    }
    if (key == "bounce" && detail::Number(value, kMinBounceS, kMaxBounceS, &v)) {
        s->bounceS = static_cast<int>(v);
        return true;
    }
    return false;
}

// The whole file; `bad` counts the lines not understood. The last word of a kind wins.
inline Settings Parse(const std::string& text, int* bad) {
    Settings s;
    int notUnderstood = 0;
    size_t from = 0;
    while (from <= text.size()) {
        size_t to = text.find('\n', from);
        if (to == std::string::npos) to = text.size();
        if (!ParseLine(text.substr(from, to - from), &s)) ++notUnderstood;
        from = to + 1;
    }
    if (bad) *bad = notUnderstood;
    return s;
}

// The flags the swapped title warp is sent with. Always queued as the title's is, and always
// loading its world (without kLoadsWorld the island would never be loaded).
inline uint32_t SwapFlags(const Settings& s) {
    uint32_t f = kTitleFlags;
    if (s.flags == FlagsFrom::Legends) f = kLegendsFlags;
    if (s.flags == FlagsFrom::Custom) f = s.customFlags;
    return f | kQueued | kLoadsWorld;
}

// The mode changes what the title shows (and so the red grade of title_background.txt is
// not drawn over it).
inline bool ChangesScene(Mode mode) { return mode == Mode::Legends || mode == Mode::Mission; }

// --- What is done with a warp request ----------------------------------------------------------

// What the hook read of one request (all false/0 when it could not be read).
struct Request {
    bool fromTitle = false;      // returns to WarpForTitleWorld's call (+0x50FC9B)
    bool worldIsTitle = false;   // the world is the literal "ghost_title"
    bool worldStatic = false;    // ... with refcount 0 (never freed, so it can be swapped)
    int paths = -1;              // the mission paths already in it
    uint32_t flags = 0;
};

// What the launch has done so far.
struct History {
    int swaps = 0;               // title warps swapped this launch
    bool bounced = false;        // a swapped island sent the game back to the title at once
};

enum class Act { None, Legends, Mission };

struct Decision {
    Act act = Act::None;
    uint32_t flags = 0;          // the flags to write (Legends), else the request's own
    const char* why = "";
};

inline Decision Decide(const Settings& s, bool checked, const Request& r, const History& h) {
    Decision d;
    d.flags = r.flags;
    if (!ChangesScene(s.mode)) {
        d.why = "the mode changes nothing";
    } else if (!checked) {
        d.why = "the byte checks did not match";
    } else if (!r.fromTitle) {
        d.why = "not the title's warp";
    } else if (!r.worldIsTitle) {
        d.why = "the world is not ghost_title";
    } else if (r.paths != 0) {
        d.why = "the title's warp already has mission paths";
    } else if (r.flags != kTitleFlags) {
        d.why = "the title's flags are not 0x200303";
    } else if (h.bounced) {
        d.why = "the swapped title bounced back once this launch: ghost_title from now on";
    } else if (h.swaps >= s.tries) {
        d.why = "the swaps for this launch are used up: ghost_title";
    } else if (s.mode == Mode::Legends && !r.worldStatic) {
        d.why = "the world's string is not the game's literal";
    } else if (s.mode == Mode::Legends) {
        d.act = Act::Legends;
        d.flags = SwapFlags(s);
        d.why = "the title warp goes to the island with Legends' menu mission";
    } else {
        d.act = Act::Mission;
        d.why = "the title warp gets Legends' menu mission";
    }
    return d;
}

// A title warp `sinceLoadMs` after the swapped island loaded (negative: it has not loaded
// since the last swap) is a bounce when it comes within the window: the island's scripts
// sent the game straight back to the title (Legends' "boot to title in an attempt to
// recover"). Then the title stays ghost_title for the rest of the launch.
inline bool Bounced(const Settings& s, long long sinceLoadMs) {
    return s.bounceS > 0 && sinceLoadMs >= 0 && sinceLoadMs < s.bounceS * 1000ll;
}

// The world hash +0x59C270 is about to store: the swapped island is stored as the title.
inline uint64_t StoredHash(uint64_t computed, bool swapPending) {
    return swapPending && computed == kIslandHash ? kTitleWorldHash : computed;
}

// The island stored as the title should get its own hash back: a warp that is not the
// title's has reached LoadWorld (the moment the game's own title world is replaced).
inline bool GiveBack(bool islandIsTitle, bool leftTitle, int state, uint64_t stored) {
    return islandIsTitle && leftTitle && state >= kStateLoadWorld && state <= kStateDone &&
           stored == kTitleWorldHash;
}

// --- The lobby report (docs/INGAME-LOBBY.md, the probe) ---------------------------------------
//
// For the in-game lobby research: after each world the game loads (the title, the swapped
// island with Legends' menu mission, a save's island), every 2 s for 40 s, one read-only line
// says where the game's camera is and looks, whether the game poses its main view through the
// mod's camera hook (the VR stereo path) or not (the floating screen), whether a Jin exists
// and where, and three of the game's globals that tell offline from online Legends: the
// inventory bank byte (+0x1D865F8: 1 is Legends' bank, +0x59A960), the session state the warp's
// network states test (+0x3496740: 5 is a Legends session up, +0x91BD3A) and the state the
// Legends entry gate wants at 6 (+0x34CBB70, +0x54509F). Nothing is written.

inline constexpr uint64_t kLobbyEveryMs = 2000;    // a line every 2 s
inline constexpr uint64_t kLobbyWindowMs = 40000;  // for 40 s after a world loads
inline constexpr int kLobbyLinesPerWorld = 20;
inline constexpr int kLobbyLineBudget = 100;       // the report's lines a launch

// Is a lobby line due now? `worldAt` when the last world loaded (0: none yet), `lastAt` the
// last line for it (0: none yet), `lines` its lines so far, `total` the launch's.
inline bool LobbyDue(uint64_t now, uint64_t worldAt, uint64_t lastAt, int lines, int total) {
    if (!worldAt || now < worldAt) return false;
    if (total >= kLobbyLineBudget || lines >= kLobbyLinesPerWorld) return false;
    if (now - worldAt > kLobbyWindowMs) return false;
    return !lastAt || now - lastAt >= kLobbyEveryMs;
}

struct LobbyReading {
    double sinceWorldS = 0.0;     // since the world loaded
    std::string world;            // its name, as the game object holds it
    bool title = false;           // the game's title check says title (ghost_title's hash)
    bool islandAsTitle = false;   // the swapped island is up, stored as the title
    bool jinRead = false;         // the local hero's slot was read
    uint64_t jin = 0;             // the local hero (0: none)
    bool jinPosOk = false;
    float jinPos[3] = {};         // his +0x120
    bool camOk = false;           // the camera palette's latest pose
    float camPos[3] = {};
    float camFwd[3] = {};
    uint64_t camAgeMs = 0;
    long long poses = -1;         // main-view poses through the mod's hook since the last line
    int bank = -1;                // +0x1D865F8, -1 not read
    int session = -1;             // +0x3496740
    int gate = -1;                // +0x34CBB70
};

namespace detail {
inline std::string Fmt3(const float v[3]) {
    char buf[96];
    std::snprintf(buf, sizeof(buf), "(%.1f %.1f %.1f)", v[0], v[1], v[2]);
    return buf;
}
inline std::string IntOr(int v) { return v < 0 ? std::string("?") : std::to_string(v); }
}  // namespace detail

// "title scene: lobby 4.0 s after \"ghost_title\" loaded (title): camera (x y z) looking
//  (x y z), 12 ms old; main view posed 0 times in 2 s (the game's own camera: the floating
//  screen); Jin 0x... at (x y z), 3.2 m from the camera; bank 0, session 0, Legends gate 3"
inline std::string LobbyLine(const LobbyReading& r) {
    std::string out;
    char head[160];
    std::snprintf(head, sizeof(head), "title scene: lobby %.1f s after \"%s\" loaded%s: ", r.sinceWorldS,
                  r.world.c_str(), r.islandAsTitle ? " (the island as the title)" : r.title ? " (title)" : "");
    out += head;
    if (r.camOk) {
        char age[48];
        std::snprintf(age, sizeof(age), ", %llu ms old", static_cast<unsigned long long>(r.camAgeMs));
        out += "camera " + detail::Fmt3(r.camPos) + " looking " + detail::Fmt3(r.camFwd) + age;
    } else {
        out += "camera not read";
    }
    if (r.poses < 0) {
        out += "; main view poses not read";
    } else if (r.poses == 0) {
        out += "; main view posed 0 times since the last line (the game's own camera: the floating screen)";
    } else {
        out += "; main view posed " + std::to_string(r.poses) +
               " times since the last line (the mod's camera hook: the VR view)";
    }
    if (!r.jinRead) {
        out += "; Jin not read";
    } else if (!r.jin) {
        out += "; no Jin";
    } else {
        char jin[40];
        std::snprintf(jin, sizeof(jin), "; Jin 0x%llX", static_cast<unsigned long long>(r.jin));
        out += jin;
        if (r.jinPosOk) {
            out += " at " + detail::Fmt3(r.jinPos);
            if (r.camOk) {
                const float dx = r.jinPos[0] - r.camPos[0], dy = r.jinPos[1] - r.camPos[1],
                            dz = r.jinPos[2] - r.camPos[2];
                char d[64];
                std::snprintf(d, sizeof(d), ", %.1f units from the camera",
                              std::sqrt(dx * dx + dy * dy + dz * dz));
                out += d;
            }
        } else {
            out += " (his place not read)";
        }
    }
    out += "; bank " + detail::IntOr(r.bank) + ", session " + detail::IntOr(r.session) +
           ", Legends gate " + detail::IntOr(r.gate);
    return out;
}

}  // namespace tsv::titlescene
