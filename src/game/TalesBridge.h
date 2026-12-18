#pragma once

// The bridge between the game's own tales and our quest book (quests.txt `tales`, `tales_follow`;
// the research in docs/TALES-BRIDGE.md).
//
// The game's tales are mission nodes in its task graph (+0x33C9CF0): the nodes by slot at
// [graph+0x38] (a mission's type byte +0x8 is 0), each with its kind (+0x40, MSNK), title text id
// (+0x48), display flags (+0x60) and state slot (+0xA); the states by slot at [graph+0x40] (0x90
// a slot: the state +0x54, the journal's flags +0x58 and byte +0x5D, the runtime mission +0x48,
// whose +0x188 points back at the node). The followed (tracked) tale is the node at graph+0x108,
// set only by the game's SetFollowedMission(graph, node, 1, 1) +0x6D68D0 (the journal's "track",
// the map's, the missions' scripts), which also points the guiding wind at its steps and puts its
// objective line up; (graph, 0, 1, 1) lets go.
//
// Here, pure: the kinds' groups, the journal's own test (+0x6C3CC0, re-done), the census and its
// line, the moves between two passes, the follow plan and the adopt rule.
//
// Pure: no game or Windows code; selftested by tests/tales_bridge_selftest.cpp.

#include <cstdint>
#include <cstdio>
#include <string>
#include <unordered_map>
#include <vector>

#include "game/Fortress.h"
#include "game/QuestBook.h"
#include "game/StoryHide.h"

namespace tsv::quests::tales {

// --- The game's layout (static, build v1053.9.1110.1020) -----------------------------------------

inline constexpr uintptr_t kGraphNodes = 0x38, kGraphStates = 0x40, kGraphSlotCount = 0x52, kGraphReady = 0x100,
                           kGraphFollowed = 0x108;
inline constexpr uintptr_t kNodeId = 0x0, kNodeType = 0x8, kNodeSlot = 0xA, kNodeKind = 0x40, kNodeTitle = 0x48,
                           kNodeFlags = 0x60;
inline constexpr size_t kNodeBytes = 0x68;  // what one read of a node takes
inline constexpr uintptr_t kStateStride = 0x90, kStateValue = 0x54, kStateJournalFlags = 0x58, kStateKnown = 0x5D,
                           kStateMission = 0x48;
inline constexpr uintptr_t kMissionNode = 0x188;  // the runtime mission's node (+0x756FD4, +0x8A70EB)
inline constexpr int32_t kMostKind = 0x21;        // SetFollowedMission refuses a kind above (+0x6D696B)
inline constexpr int kMostSlots = 0xFFFF;  // the slot count is a u16
inline constexpr int kSlotsPerImage = 1024;       // one pass spread over images (no frame hitch)

// The task states (0 Unavailable, 1 Locked, 2 Available, 3 Active, 4 Complete).
inline const char* StateName(int32_t s) {
    switch (s) {
        case 0: return "Unavailable";
        case 1: return "Locked";
        case 2: return "Available";
        case 3: return "Active";
        case 4: return "Complete";
        default: return "?";
    }
}

// --- The kinds as the player sees them ---------------------------------------------------------

enum class Group : uint8_t { Main, Side, Mythic, Legends, Camp, Other, Count };
inline constexpr int kGroups = static_cast<int>(Group::Count);

inline Group GroupOf(int32_t kind) {
    if (kind >= 0 && kind <= 7) return Group::Main;    // Gold, GoldIntro, ... GoldYuna
    if (kind >= 8 && kind <= 15) return Group::Side;   // Silver, SilverIshikawa, ... SilverYuriko
    if (kind == 18) return Group::Legends;
    if (kind == 19) return Group::Mythic;              // LegendaryItem
    if (kind >= 20 && kind <= 22) return Group::Camp;  // Warcamp, Farmstead, Roadblock
    if (kind == 33) return Group::Main;                // Memory (the story's flashbacks)
    return Group::Other;                               // HutBuilder, Bronze, Ambient, collectibles, ...
}

inline const char* GroupName(Group g) {
    switch (g) {
        case Group::Main: return "main";
        case Group::Side: return "side";
        case Group::Mythic: return "mythic";
        case Group::Legends: return "legends";
        case Group::Camp: return "camp";
        case Group::Other: return "other";
        case Group::Count: break;
    }
    return "?";
}

// A tale the player would call one (its moves are logged): main, side, mythic and camp.
inline bool IsTale(int32_t kind) {
    const Group g = GroupOf(kind);
    return g == Group::Main || g == Group::Side || g == Group::Mythic || g == Group::Camp;
}

// The journal's own test, CanShowInJournal(graph, node) +0x6C3CC0, re-done on what was read:
// HideJournalEntry (display flag 8) hides it; a LegendaryItem always shows; an Unavailable one
// never; else its known byte (+0x5D) or the flags 0x18 (+0x58).
inline bool InJournal(uint8_t displayFlags, int32_t kind, int32_t state, int8_t known, uint32_t journalFlags) {
    if (displayFlags & 8) return false;
    if (kind == 19) return true;
    if (state <= 0) return false;
    if (known > 0) return true;
    return (journalFlags & 0x18) != 0;
}

// One mission as a pass read it.
struct Tale {
    uint64_t id = 0;        // the node's id (+0): a camp's is its place's id in the territory book
    uintptr_t node = 0;
    int16_t slot = -1;
    int32_t kind = -1;
    uint64_t title = 0;     // its title text id
    uint8_t flags = 0;      // its display flags
    int32_t state = -1;
    bool journal = false;   // InJournal
};

// --- The census ----------------------------------------------------------------------------------

struct Census {
    int n[kGroups][5] = {};   // by group and state
    int journal[kGroups] = {};
    int missions = 0;
    bool operator==(const Census& o) const {
        for (int g = 0; g < kGroups; ++g) {
            if (journal[g] != o.journal[g]) return false;
            for (int s = 0; s < 5; ++s) {
                if (n[g][s] != o.n[g][s]) return false;
            }
        }
        return missions == o.missions;
    }
    bool operator!=(const Census& o) const { return !(*this == o); }
};

inline Census CensusOf(const std::vector<Tale>& all) {
    Census c;
    for (const Tale& t : all) {
        ++c.missions;
        const int g = static_cast<int>(GroupOf(t.kind));
        if (t.state >= 0 && t.state <= 4) ++c.n[g][t.state];
        c.journal[g] += t.journal;
    }
    return c;
}

// "main 0 open (0 available, 0 active, 3 done), 0 in the journal; side ...".
inline std::string CensusText(const Census& c) {
    std::string out;
    char b[160];
    for (int g = 0; g < kGroups; ++g) {
        const Group gg = static_cast<Group>(g);
        if (gg == Group::Legends || gg == Group::Other) continue;
        std::snprintf(b, sizeof(b), "%s%s %d available, %d active, %d done, %d in the journal", out.empty() ? "" : "; ",
                      GroupName(gg), c.n[g][2], c.n[g][3], c.n[g][4], c.journal[g]);
        out += b;
    }
    std::snprintf(b, sizeof(b), " (%d missions read)", c.missions);
    return out + b;
}

// --- The moves between two passes -----------------------------------------------------------------

struct Move {
    Tale tale;
    int32_t from = -1;
};

// The tales (IsTale) whose state changed since `before` (id -> state), at most `most`; `before`
// becomes the states now. The first pass (an empty `before`) moves nothing.
inline std::vector<Move> MovesOf(std::unordered_map<uint64_t, int32_t>* before, const std::vector<Tale>& now,
                                 size_t most, size_t* total = nullptr) {
    std::vector<Move> out;
    size_t n = 0;
    const bool first = before->empty();
    for (const Tale& t : now) {
        if (!t.id) continue;
        auto it = before->find(t.id);
        if (it == before->end()) {
            (*before)[t.id] = t.state;
            continue;
        }
        if (it->second != t.state) {
            if (!first && IsTale(t.kind)) {
                ++n;
                if (out.size() < most) out.push_back(Move{t, it->second});
            }
            it->second = t.state;
        }
    }
    if (total) *total = n;
    return out;
}

// --- tales_follow: our picked fortress tale as the game's followed tale --------------------------

// The camp tale to follow: the war table's pick while it is an open fortress quest (the place's
// id is its camp mission's node id); 0 none. Raids are never followed this way (a raided
// village's own mission is Complete, which the game refuses: the pin points their wind).
inline uint64_t FollowTarget(const Settings& s, const Book& book, uint64_t picked) {
    if (!s.on || !s.tales || !s.talesFollow || !picked) return 0;
    for (const Quest& q : book.All()) {
        if (Open(q.state) && q.kind == Kind::Fortress && Book::Id(q) == picked) return q.key;
    }
    return 0;
}

// --- A place to its tale (the fortress code's link, FortressGame.cpp ReadPlaces) ------------------
//
// A place's liberation mission is its location's Occupied-kind slot (CHeroDestination +0x1C8, the
// node the fortress code re-occupies): for a camp its node is the camp's tale (and its id is the
// place's id). A town or castle may have none (its id is then its label: live 2026-12-18, Town
// 0x26691D0AC6151C5F, "occupied=none"), or a story mission (m_gp_*, hidden and refused by the
// story hide), or another kind the journal does not follow as ours.
enum class PlaceTale : uint8_t { Camp, NoPlace, NoMission, Unread, Story, NotCamp };

struct PlaceRead {
    bool found = false;      // the place's location is in this world
    int32_t placeKind = -1;  // HERODESTK
    bool hasOcc = false;     // its Occupied-kind slot is set
    bool occRead = false;    // ... and its node read
    uint64_t occId = 0;
    int32_t occKind = -1;    // the node's MSNK
    int32_t occState = -1;
};

inline PlaceTale MapPlace(const PlaceRead& r) {
    if (!r.found) return PlaceTale::NoPlace;
    if (!r.hasOcc) return PlaceTale::NoMission;
    if (!r.occRead || !r.occId) return PlaceTale::Unread;
    if (storyhide::IsStory(r.occId)) return PlaceTale::Story;
    if (GroupOf(r.occKind) != Group::Camp) return PlaceTale::NotCamp;
    return PlaceTale::Camp;
}

inline const char* PlaceTaleText(PlaceTale t) {
    switch (t) {
        case PlaceTale::Camp: return "its camp's tale: followable";
        case PlaceTale::NoPlace: return "not in this world (yet)";
        case PlaceTale::NoMission: return "no liberation mission in the game (no tale to follow: the pin points the wind there)";
        case PlaceTale::Unread: return "its liberation mission did not read";
        case PlaceTale::Story: return "a story mission (the story hide keeps it off; not followed)";
        case PlaceTale::NotCamp: return "not a camp's tale (not followed as ours)";
    }
    return "?";
}

// The node id to follow for a mapped place (0: none).
inline uint64_t TaleNodeOf(const PlaceRead& r) { return MapPlace(r) == PlaceTale::Camp ? r.occId : 0; }

// The guard before SetFollowedMission: the node is the graph's own (at its slot), a mission
// (type 0), its runtime mission points back at it, a camp's kind, Available or Active, and the
// game's own CanFollow (+0x6C3D00) agrees.
enum class FollowGuard : uint8_t { Ok, NotFound, NotNode, NotMission, NotBack, NotCamp, NotOpen, GameSaysNo };

inline FollowGuard GuardFollow(bool found, bool atOwnSlot, uint8_t type, bool pointsBack, int32_t kind, int32_t state,
                               bool canFollow) {
    if (!found) return FollowGuard::NotFound;
    if (!atOwnSlot) return FollowGuard::NotNode;
    if (type != 0) return FollowGuard::NotMission;
    if (!pointsBack) return FollowGuard::NotBack;
    if (GroupOf(kind) != Group::Camp || kind > kMostKind) return FollowGuard::NotCamp;
    if (state != 2 && state != 3) return FollowGuard::NotOpen;
    if (!canFollow) return FollowGuard::GameSaysNo;
    return FollowGuard::Ok;
}

inline const char* FollowGuardName(FollowGuard g) {
    switch (g) {
        case FollowGuard::Ok: return "ok";
        case FollowGuard::NotFound: return "not in the graph";
        case FollowGuard::NotNode: return "not the node at its own slot";
        case FollowGuard::NotMission: return "not a mission node";
        case FollowGuard::NotBack: return "its runtime mission does not point back at it";
        case FollowGuard::NotCamp: return "not a camp's tale";
        case FollowGuard::NotOpen: return "not Available or Active";
        case FollowGuard::GameSaysNo: return "the game's CanFollow says no";
    }
    return "?";
}

struct FollowIn {
    uint64_t want = 0;      // FollowTarget (a node id), 0 none
    uint64_t followed = 0;  // the game's followed tale's node id now, 0 none
    uint64_t ours = 0;      // the node id we made followed and still hold, 0 none
    bool newPick = false;   // the war table's pick moved since the last step
    bool refused = false;   // the last try on `want` was refused (tried again on a new pick)
};

enum class FollowStep : uint8_t { Nothing, Follow, Release, Lost, Adopt };

inline const char* FollowStepName(FollowStep s) {
    switch (s) {
        case FollowStep::Nothing: return "nothing";
        case FollowStep::Follow: return "follow";
        case FollowStep::Release: return "let go";
        case FollowStep::Lost: return "lost";
        case FollowStep::Adopt: return "adopt";
    }
    return "?";
}

// The game thread's next step. Ours is never forced back: when the game or the player follows
// another tale (or ours ends), ours is forgotten (Lost), and a tale the player follows is taken
// over only on a new pick on the war table. The picked camp found followed already (a load of a
// save that kept it, or the player's own track of it, which `tales` makes the pick) is ours from
// then on (Adopt): let go when the pick moves on, like one we followed.
inline FollowStep PlanFollow(const FollowIn& in) {
    if (in.ours && in.followed != in.ours) return FollowStep::Lost;
    if (!in.want) return in.ours ? FollowStep::Release : FollowStep::Nothing;
    if (in.followed == in.want) return in.ours == in.want ? FollowStep::Nothing : FollowStep::Adopt;
    if (in.refused && !in.newPick) return FollowStep::Nothing;
    if (!in.followed || in.followed == in.ours || in.newPick) return FollowStep::Follow;
    return FollowStep::Nothing;
}

// --- hide_game_tales: the game's own tales kept off its journal ------------------------------------

// The journal's answer for a tale the game would list: "no" for its main (story, character and
// memory), side and mythic tales while the word is on; the camps (our fortress tales), Legends
// and the activities as the game has them. Display only: CanShowInJournal +0x6C3CC0 answered,
// nothing in the graph or its nodes written, so turning it off brings them back at once.
inline bool HideFromJournal(bool on, int32_t kind) {
    if (!on) return false;
    const Group g = GroupOf(kind);
    return g == Group::Main || g == Group::Side || g == Group::Mythic;
}

// --- tales: the game's track of a camp adopted as our pick ---------------------------------------

// The game's followed tale moved to `followed` (not by us): when it is an open fortress quest's
// camp, that quest's id (Book::Id) to pick; 0 nothing. `baseline`: the first reading after a load
// (the save's own followed tale), never a pick.
inline uint64_t AdoptPick(uint64_t followed, uint64_t previous, uint64_t ours, bool baseline, const Book& book,
                          uint64_t picked) {
    if (baseline || !followed || followed == previous || followed == ours) return 0;
    for (const Quest& q : book.All()) {
        if (Open(q.state) && q.kind == Kind::Fortress && q.key == followed) {
            const uint64_t id = Book::Id(q);
            return id == picked ? 0 : id;
        }
    }
    return 0;
}

// A tale for the log: "Silver 'The Heart's Retreat' (0x...)" or with its kind only.
inline std::string TaleName(const Tale& t, const std::string& title) {
    char b[64];
    std::snprintf(b, sizeof(b), " (0x%016llX)", static_cast<unsigned long long>(t.id));
    return std::string(fortress::MissionKindName(t.kind)) + (title.empty() ? std::string() : " \"" + title + "\"") + b;
}

}  // namespace tsv::quests::tales
