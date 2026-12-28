#pragma once

// Followers: the people who go with the onryō (docs/FOLLOWERS.md, docs/MACRO-LOOP.md 7, WP6). The owner,
// 2026-12-18: "We should also start building out the follower system so we can recruit strong ninjas(Legends
// Models) and make generic strawmen we can recruit and have follow us on raids, which means if we bring
// followers so does the enemy, the more noise you make the more they notice." And 2026-12-22: "Hiring
// fighters should take food, its what the strawmen fought for".
//
//   Straw men   hired in a village for Food (Morale.h has the price, how many will come and how well they
//               hold). At most 4. One who falls is gone.
//   Legends     champions won by a trial: only their rules are here, nothing brings one into play yet. At
//               most 2, and one more for each Command perk (Gear.h, at most 2). One who falls is wounded
//               and back after 10 minutes of play.
//   Together never more than RoomMove.h kMostLed: each needs one of its slots to be led.
//
// The game side is FollowersGame.cpp. A follower is a copy of a friendly person of the game's own, or of an
// enemy fighter turned (FollowerProbe.h has why both are open), so three things may happen, and each has its
// answer here:
//   - the copy comes out allied: they join;
//   - it comes out hostile, or on no side: it is sent away before it is ever led to the player, the hire
//     costs nothing, and hiring closes until a copy came out allied again (Proof);
//   - nobody friendly who can fight is near: nobody comes, the game is asked for a friendly group (Seeker),
//     and the party waits.
//
// A follower's body also goes with its donor's group (the game unloads a group the player has left far
// behind, and every group at a load: bout407 18:31:30.478 "4 of our 4 person(s) of its group ended with
// it"). That is no death: the party keeps them, and they come back with the next friendly group.
//
// Pure: no game memory, no Windows, no I/O, no clock of its own. Tested by tests/followers_selftest.cpp.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <sstream>
#include <string>

#include "game/Heat.h"
#include "game/ProbeAsk.h"

namespace tsv::followers {

// --- followers.txt -----------------------------------------------------------------------------------

//   on                nothing happens until somebody is hired
//   off               nobody follows (the party stays in its file)
//   no_gestures       the four hand commands are not read
//   friends_only      only friendly people are copied, never an enemy fighter turned
//   villagers         villagers may be copied too (they follow; they have no weapon, so they never fight)
//   hire              a developer's word: one straw man at once, no village, no Food (ProbeAsk.h: each time
//                     the word comes in while the game runs)
//   dismiss           a developer's word: everyone is sent home
struct Config {
    bool on = false;
    bool gestures = true;
    bool villagers = false;
    bool friendsOnly = false;
    bool hire = false;
    bool dismiss = false;
};
inline Config Parse(bool present, const std::string& text) {
    Config c;
    c.on = present && !probeask::Has(text, "off");
    c.gestures = !probeask::Has(text, "no_gestures");
    c.villagers = probeask::Has(text, "villagers");
    c.friendsOnly = probeask::Has(text, "friends_only");
    c.hire = probeask::Has(text, "hire");
    c.dismiss = probeask::Has(text, "dismiss");
    return c;
}

// --- Who, and how many ---------------------------------------------------------------------------------

enum class Kind : uint8_t { Straw, Legend };
inline const char* KindName(Kind k) { return k == Kind::Legend ? "legend" : "straw"; }

inline constexpr int kMostStraw = 4;
inline constexpr int kMostLegends = 2;
inline constexpr int kMostCommand = 2;  // from gear (Gear.h kMostCommand)
inline constexpr int kMostParty = 8;    // RoomMove.h kMostLed (checked in FollowersGame.cpp)
static_assert(kMostStraw + kMostLegends + kMostCommand <= kMostParty, "one lead slot each");

inline int MostOf(Kind k, int command = 0) {
    if (k == Kind::Straw) return kMostStraw;
    return kMostLegends + (command < 0 ? 0 : command > kMostCommand ? kMostCommand : command);
}

inline constexpr uint64_t kWoundMs = 10ull * 60ull * 1000ull;  // of play

struct Member {
    uint32_t id = 0;       // the party's own number (0: a free place)
    Kind kind = Kind::Straw;
    uint64_t village = 0;  // the territory book's id of where they were hired (0: a developer's hire)
    int veteran = 0;       // places taken with nobody lost (MACRO-LOOP.md 1.2 "Warband"): counted, no effect yet
    uint64_t woundMs = 0;  // a wounded Legend: play left until they are back

    bool Fit() const { return id != 0 && woundMs == 0; }
};

enum class Fate : uint8_t { None, Lost, Wounded };

class Party {
public:
    const Member* begin() const { return at_; }
    const Member* end() const { return at_ + kMostParty; }

    int Count(Kind k) const {
        int n = 0;
        for (const Member& m : at_) n += m.id && m.kind == k;
        return n;
    }
    int Total() const { return Count(Kind::Straw) + Count(Kind::Legend); }
    int Fit() const {
        int n = 0;
        for (const Member& m : at_) n += m.Fit();
        return n;
    }
    int OfVillage(uint64_t village) const {
        int n = 0;
        for (const Member& m : at_) n += m.id && m.village == village;
        return n;
    }
    int Room(Kind k, int command = 0) const {
        const int left = MostOf(k, command) - Count(k);
        const int free = kMostParty - Total();
        const int n = left < free ? left : free;
        return n < 0 ? 0 : n;
    }
    const Member* Find(uint32_t id) const {
        for (const Member& m : at_) {
            if (id && m.id == id) return &m;
        }
        return nullptr;
    }
    int fallen() const { return fallen_; }

    // Their number, or 0: no room.
    uint32_t Join(Kind k, uint64_t village, int command = 0) {
        if (Room(k, command) <= 0) return 0;
        for (Member& m : at_) {
            if (m.id) continue;
            m = Member{};
            m.id = NextId();
            m.kind = k;
            m.village = village;
            return m.id;
        }
        return 0;
    }
    // Sent home, or lost: out of the party.
    bool Leave(uint32_t id) {
        for (Member& m : at_) {
            if (!id || m.id != id) continue;
            m = Member{};
            return true;
        }
        return false;
    }
    // They fell in a fight. A straw man is gone, a Legend is wounded.
    Fate Fell(uint32_t id) {
        for (Member& m : at_) {
            if (!id || m.id != id) continue;
            if (m.kind == Kind::Legend) {
                m.woundMs = kWoundMs;
                return Fate::Wounded;
            }
            m = Member{};
            ++fallen_;
            return Fate::Lost;
        }
        return Fate::None;
    }
    // `playMs` of play. How many Legends are back.
    int Heal(uint64_t playMs) {
        int back = 0;
        for (Member& m : at_) {
            if (!m.id || m.woundMs == 0) continue;
            m.woundMs = m.woundMs > playMs ? m.woundMs - playMs : 0;
            back += m.woundMs == 0;
        }
        return back;
    }
    // A place taken with followers there and none lost.
    void Warband() {
        for (Member& m : at_) {
            if (m.Fit() && m.veteran < 99) ++m.veteran;
        }
    }

    // --- The slot's file, beside the territory book's (TerritoryGame.h BookWatcher) ---
    //   followers 1
    //   fallen <n>
    //   member <id> <straw|legend> <village> <veteran> <woundMs>
    // An empty party is written too: an older file beside the slot would bring back people who are gone.
    std::string Save() const {
        std::ostringstream o;
        o << "followers 1\nfallen " << fallen_ << '\n';
        for (const Member& m : at_) {
            if (!m.id) continue;
            o << "member " << m.id << ' ' << KindName(m.kind) << ' ' << m.village << ' ' << m.veteran << ' ' << m.woundMs
              << '\n';
        }
        return o.str();
    }
    // False: not this file (an empty party then). Lines and words of a newer version are passed over, and
    // members past the limits are dropped (`dropped`).
    static bool Load(const std::string& text, Party* out, int* dropped = nullptr) {
        *out = Party{};
        if (dropped) *dropped = 0;
        std::istringstream in(text);
        std::string row, word;
        int version = 0;
        if (!std::getline(in, row)) return false;
        std::istringstream head(row);
        if (!(head >> word >> version) || word != "followers" || version < 1) return false;
        while (std::getline(in, row)) {
            std::istringstream r(row);
            if (!(r >> word)) continue;
            if (word == "fallen") {
                long long n = 0;
                if (r >> n) out->fallen_ = n < 0 ? 0 : n > 9999 ? 9999 : static_cast<int>(n);
                continue;
            }
            if (word != "member") continue;
            unsigned long long id = 0, village = 0, wound = 0;
            long long veteran = 0;
            std::string kind;
            if (!(r >> id >> kind >> village >> veteran >> wound)) continue;
            if (id == 0 || id > 0xFFFFFFFFull || (kind != "straw" && kind != "legend")) continue;
            Member m;
            m.id = static_cast<uint32_t>(id);
            m.kind = kind == "legend" ? Kind::Legend : Kind::Straw;
            m.village = village;
            m.veteran = veteran < 0 ? 0 : veteran > 99 ? 99 : static_cast<int>(veteran);
            m.woundMs = m.kind == Kind::Legend ? (wound > kWoundMs ? kWoundMs : wound) : 0;
            // The gear's Command is not read here: the most any gear allows.
            if (out->Find(m.id) || out->Room(m.kind, kMostCommand) <= 0) {
                if (dropped) ++*dropped;
                continue;
            }
            for (Member& place : out->at_) {
                if (place.id) continue;
                place = m;
                break;
            }
            if (m.id >= out->next_) out->next_ = m.id + 1;
        }
        return true;
    }

private:
    uint32_t NextId() {
        if (next_ == 0) next_ = 1;
        return next_++;
    }
    Member at_[kMostParty];
    uint32_t next_ = 1;
    int fallen_ = 0;
};

inline bool operator==(const Member& a, const Member& b) {
    return a.id == b.id && a.kind == b.kind && a.village == b.village && a.veteran == b.veteran && a.woundMs == b.woundMs;
}

// --- A body that is gone: a death, or only the game's unload ---------------------------------------------

// The spawn system's "died" also stands for a person who is no longer there (SpawnSystem.h Step: no person
// or not alive), which is what a load, a warp or an unloaded group looks like. Only a person who is still
// there and down has fallen.
enum class Loss : uint8_t { Fell, Away };
inline Loss JudgeLoss(bool stillAPerson, bool down, bool inPlay) {
    return stillAPerson && down && inPlay ? Loss::Fell : Loss::Away;
}

// --- Whether a copied person is on the player's side: remembered -------------------------------------------

// Never seen in the game before 2026-12-28. Hiring opens only after a copy of a friendly person came out
// allied, in this session or in one before (tsushimavr_followers.ini in the game folder, one line a build of
// the game). The last answer counts: a hostile copy closes it again.
// Once the headset has shown it for good, kProven = true opens hiring for players, who never run the probe.
inline constexpr bool kProven = false;

enum class Side : uint8_t { Unknown, Allied, Hostile };
inline const char* SideName(Side s) {
    return s == Side::Allied ? "allied" : s == Side::Hostile ? "hostile" : "unknown";
}
// The relationship the game gives (RELATIONSHIP_TOWARDS: 1 allied, 2 hostile, 0 none, -1 not read).
inline Side SideOf(int towards) { return towards == 1 ? Side::Allied : towards == 2 ? Side::Hostile : Side::Unknown; }

// Where the copied person came from: each is a question of its own.
enum class Source : uint8_t { Friendly, Turned };
inline const char* SourceName(Source s) { return s == Source::Turned ? "an enemy fighter turned" : "a friendly person"; }
struct Proof {
    Side friendly = Side::Unknown, turned = Side::Unknown;
    Side& Of(Source s) { return s == Source::Turned ? turned : friendly; }
    // Hiring needs one of them allied; shut for a hostile answer only when neither is.
    Side Best() const {
        if (friendly == Side::Allied || turned == Side::Allied) return Side::Allied;
        return friendly == Side::Hostile || turned == Side::Hostile ? Side::Hostile : Side::Unknown;
    }
};
inline bool operator==(const Proof& a, const Proof& b) { return a.friendly == b.friendly && a.turned == b.turned; }

inline std::string ProofText(const Proof& p, uint32_t build, const std::string& from) {
    char b[64];
    std::snprintf(b, sizeof(b), "followers_proof 1\nbuild %08X\n", build);
    return std::string(b) + "friendly " + SideName(p.friendly) + "\nturned " + SideName(p.turned) + "\nfrom " + from + "\n";
}
// Another build's answer is none: the side comes from the game's own code and data.
inline Proof ParseProof(const std::string& text, uint32_t build) {
    std::istringstream in(text);
    std::string word;
    int version = 0;
    if (!(in >> word >> version) || word != "followers_proof" || version < 1) return Proof{};
    const auto side = [](const std::string& v) { return v == "allied" ? Side::Allied : v == "hostile" ? Side::Hostile : Side::Unknown; };
    Proof p;
    bool same = false;
    std::string row;
    while (std::getline(in, row)) {
        std::istringstream r(row);
        std::string value;
        if (!(r >> word >> value)) continue;
        if (word == "build") {
            char b[16];
            std::snprintf(b, sizeof(b), "%08X", build);
            same = value == b;
        }
        if (word == "friendly") p.friendly = side(value);
        if (word == "turned") p.turned = side(value);
    }
    return same ? p : Proof{};
}

// --- Hiring ---------------------------------------------------------------------------------------------

struct HireFacts {
    bool on = false;
    bool ready = false;     // the game's code is as expected
    bool proven = kProven;
    Side proof = Side::Unknown;
    bool busy = false;      // a hire is still on its way
    int room = 0;           // Party::Room
    int donors = -1;        // friendly people who can fight near (-1: not looked yet)
    bool sent = false;      // a friendly group was asked of the game
};
// Why nobody can be hired now (nullptr: go on). Player-facing.
inline const char* HireRefusal(const HireFacts& f) {
    if (!f.on) return "fighters are turned off";
    if (!f.ready) return "not in this version of the game";
    // Proven for good: one hostile donor only closes its own group (FollowersGame.cpp), never hiring.
    if (!f.proven && f.proof == Side::Hostile) return "they would not stand with you";
    if (!f.proven && f.proof != Side::Allied) return "nobody follows anyone yet";
    if (f.busy) return "someone is on the way already";
    if (f.room <= 0) return "no one more will follow";
    if (f.donors < 0) return "asking around";
    if (f.donors == 0) return f.sent ? "no fighter is near yet: word is out" : "no fighter is near yet";
    return nullptr;
}

// How many of `count` are sent for: what the party holds, who is willing, what the Food pays for.
inline int HireLot(int count, int room, int willing, int food, int price) {
    int n = count < room ? count : room;
    n = n < willing ? n : willing;
    if (price > 0) n = n < food / price ? n : food / price;
    return n < 0 ? 0 : n;
}

// One hire, as the Talk page asked it and as it ended (FollowersGame.h Hire, LastHire).
struct Hired {
    uint32_t ask = 0;      // its number (0: refused, `why`)
    std::string why;       // player-facing, "" when sent for
    uint64_t village = 0;  // 0: a developer's
    int asked = 0;         // sent for
    int price = 0;         // Food each
    int came = 0;          // here, allied, and paid for
    int hostile = 0;       // came out hostile: sent away
    int failed = 0;        // never came
    bool over = false;     // everyone has come or not
    int food() const { return came * price; }
};
// Everyone who was sent for has an answer.
inline bool AllAnswered(const Hired& h) { return h.came + h.hostile + h.failed >= h.asked; }
// The banner at the end.
inline std::string HiredText(const Hired& h) {
    if (h.came <= 0) return h.hostile > 0 ? "Nobody you could trust came" : "Nobody came";
    const std::string who = h.came == 1 ? "One fighter is with you" : std::to_string(h.came) + " fighters are with you";
    return h.came < h.asked ? who + ", of " + std::to_string(h.asked) : who;
}

// --- The party's heading and where each one walks -------------------------------------------------------

struct Flat {
    float x = 0.0f, y = 0.0f;
};
inline float Apart(const Flat& a, const Flat& b) { return std::hypot(a.x - b.x, a.y - b.y); }

// Their places turn with the way the player walks, not with the head: a look round must not send everyone
// running round behind it.
inline constexpr float kHeadingStepCm = 100.0f;
class Heading {
public:
    // `gaze`: radians, 0 is +X (OverrunGame.h LastView).
    float Update(const Flat& at, float gaze) {
        if (!known_) {
            known_ = true;
            from_ = at;
            yaw_ = gaze;
            return yaw_;
        }
        const float moved = Apart(at, from_);
        if (moved >= kHeadingStepCm) {
            // A jump (a warp) says nothing about a way walked.
            yaw_ = moved > 20.0f * kHeadingStepCm ? gaze : std::atan2(at.y - from_.y, at.x - from_.x);
            from_ = at;
        }
        return yaw_;
    }
    float yaw() const { return yaw_; }
    void Reset() { *this = Heading(); }

private:
    bool known_ = false;
    Flat from_;
    float yaw_ = 0.0f;
};

// Where each stands: cm behind the player and to the left (+). 2 to 4 m away, well behind the shoulders,
// no two within 1.3 m (followers_selftest).
struct Place {
    float behind, left;
};
inline constexpr Place kPlaces[kMostParty] = {
    {160.0f, -190.0f}, {160.0f, 190.0f}, {290.0f, -90.0f}, {290.0f, 90.0f},
    {300.0f, -230.0f}, {300.0f, 230.0f}, {395.0f, 0.0f},   {130.0f, 330.0f},
};
inline Flat FollowSpot(int index, const Flat& player, float yaw) {
    const Place& p = kPlaces[index < 0 ? 0 : index % kMostParty];
    const float c = std::cos(yaw), s = std::sin(yaw);
    return {player.x - c * p.behind - s * p.left, player.y - s * p.behind + c * p.left};
}

// A person put near the player at once (after a load, or too far behind) goes out of the gaze: behind it,
// fanned by index.
inline Flat ArriveSpot(int index, const Flat& player, float gaze) {
    static constexpr float kFan[kMostParty] = {0.0f, 25.0f, -25.0f, 50.0f, -50.0f, 12.0f, -12.0f, 38.0f};
    const int i = index < 0 ? 0 : index % kMostParty;
    const float a = gaze + 3.14159265f + kFan[i] * 0.0174532925f;
    const float r = i < 5 ? 300.0f : 420.0f;
    return {player.x + std::cos(a) * r, player.y + std::sin(a) * r};
}

// The way round the player: a straight way that passes within kClearCm of them bends out to a point beside
// them, on the side it already runs (never the side the gaze is on when it runs right through them).
inline constexpr float kClearCm = 150.0f;
inline constexpr float kRoundCm = 300.0f;
inline Flat WayRound(const Flat& player, float gaze, const Flat& from, const Flat& to) {
    const float dx = to.x - from.x, dy = to.y - from.y;
    const float len2 = dx * dx + dy * dy;
    if (!(len2 > 1.0f) || Apart(from, player) < kClearCm || Apart(to, player) < kClearCm) return to;
    const float t = ((player.x - from.x) * dx + (player.y - from.y) * dy) / len2;
    if (t <= 0.0f || t >= 1.0f) return to;  // they are not between
    const Flat pass{from.x + dx * t, from.y + dy * t};
    if (Apart(pass, player) >= kClearCm) return to;
    const float len = std::sqrt(len2);
    float nx = -dy / len, ny = dx / len;  // across the way
    const float side = (pass.x - player.x) * nx + (pass.y - player.y) * ny;
    const bool through = std::fabs(side) < 10.0f;
    const bool flip = through ? nx * std::cos(gaze) + ny * std::sin(gaze) > 0.0f : side < 0.0f;
    if (flip) {
        nx = -nx;
        ny = -ny;
    }
    return {player.x + nx * kRoundCm, player.y + ny * kRoundCm};
}

// At most `most` cm of the way from `from` to `to` (RoomMove's lead jumps in one step from farther than
// GhostHost.h kJumpCm, at the height they stand at: never asked of it).
inline constexpr float kLeadMostCm = 2000.0f;
inline Flat Toward(const Flat& from, const Flat& to, float most = kLeadMostCm) {
    const float d = Apart(from, to);
    if (!(d > most)) return to;
    return {from.x + (to.x - from.x) / d * most, from.y + (to.y - from.y) / d * most};
}

// --- What they were told, and what one of them does now ----------------------------------------------------

enum class Order : uint8_t { Follow, Hold, Attack, Go, Hide };
inline const char* OrderName(Order o) {
    switch (o) {
        case Order::Follow: return "FOLLOW";
        case Order::Hold: return "HOLD";
        case Order::Attack: return "ATTACK";
        case Order::Go: return "GO";
        case Order::Hide: return "HIDE";
    }
    return "?";
}

// All [guess], to be judged in the headset.
struct Tuning {
    float startCm = 250.0f;     // off their place by more: they set out
    float stopCm = 60.0f;       // and stop this near it (GhostHost.h kLeashCm)
    float holdStartCm = 150.0f; // the same when told to hold a spot
    float leashCm = 2500.0f;    // in a fight they are left to it, this far from the player at most
    float placeCm = 4000.0f;    // farther from the player than this they are put near at once
    uint64_t stuckMs = 6000;    // led this long and no nearer
    float stuckFarCm = 800.0f;  // counts only this far from the player
    float strikeCm = 320.0f;    // an attack is asked this near the enemy
    uint64_t strikeEveryMs = 2500;
    uint64_t ownEveryMs = 4000; // out of an attack order: only when they made none of their own for this long
    float fightCm = 1200.0f;    // an enemy this near one of them: a fight
    float fallBack = 0.35f;     // of their health: a steady fighter falls back under it
};

// How well one from a village holds (Morale.h Band::holdPercent: 70 to 120): the share of health under which
// they fall back to the player. Worn 50%, Wary 41%, Steady 35%, Loyal 29%.
inline float FallBackAt(int holdPercent, const Tuning& t = Tuning{}) {
    const float hold = holdPercent < 10 ? 10.0f : static_cast<float>(holdPercent);
    const float at = t.fallBack * 100.0f / hold;
    return at > 0.9f ? 0.9f : at;
}

enum class Act : uint8_t { Stay, Lead, Place, Strike };

struct Look {
    Order order = Order::Follow;
    float offCm = 0.0f;      // from the spot their order gives them
    float playerCm = 0.0f;   // from the player
    float foeCm = -1.0f;     // the nearest enemy to them (-1: none near)
    float targetCm = -1.0f;  // the enemy they were sent at (-1: none, dead or gone)
    float health = 1.0f;     // of their most
    int hold = 100;          // Morale.h holdPercent
    bool leading = false;    // they were led last time
    uint64_t noNearerMs = 0; // led this long and no nearer
    uint64_t sinceAskMs = ~0ull;  // since an attack was asked of them
    uint64_t sinceOwnMs = ~0ull;  // since an attack of their own was seen
};

inline bool Spent(const Look& l, const Tuning& t = Tuning{}) { return l.health < FallBackAt(l.hold, t); }

inline Act Decide(const Look& l, const Tuning& t = Tuning{}) {
    const auto lead = [&](float start) {
        if (l.offCm <= t.stopCm) return Act::Stay;
        return l.leading || l.offCm > start ? Act::Lead : Act::Stay;
    };
    const bool spent = Spent(l, t);
    // Left behind, or stuck on something on the way back: only with the player as their place.
    const bool withPlayer = l.order == Order::Follow || spent;
    if (withPlayer && l.playerCm > t.placeCm) return Act::Place;
    if (withPlayer && l.leading && l.noNearerMs >= t.stuckMs && l.playerCm > t.stuckFarCm) return Act::Place;
    if (spent) return lead(t.startCm);
    // A blow at an enemy already on them, when they do nothing about it themselves. Never from hiding.
    const bool idle = l.sinceOwnMs >= t.ownEveryMs && l.sinceAskMs >= t.ownEveryMs;
    const bool onThem = l.foeCm >= 0.0f && l.foeCm <= t.strikeCm;
    switch (l.order) {
        case Order::Attack:
            if (l.targetCm < 0.0f) return Act::Stay;  // the order is over (the game side gives the next)
            if (l.targetCm <= t.strikeCm) return l.sinceAskMs >= t.strikeEveryMs ? Act::Strike : Act::Stay;
            return Act::Lead;
        case Order::Hide:
            return lead(t.holdStartCm);
        case Order::Hold:
        case Order::Go:
            if (onThem) return idle ? Act::Strike : Act::Stay;
            return lead(t.holdStartCm);
        case Order::Follow:
        default:
            // In a fight they are left to themselves, as the probe left its person (FollowerProbe.cpp
            // KeepBeside): led about, they would slide through their own blows.
            if (l.foeCm >= 0.0f && l.foeCm <= t.fightCm && l.playerCm <= t.leashCm) {
                return onThem && idle ? Act::Strike : Act::Stay;
            }
            return lead(t.startCm);
    }
}

// Out of the enemies' sight as far as geometry goes: behind the player as the enemies see them, in a row.
// The nearest real cover is not looked for, and nobody can be made to crouch (docs/FOLLOWERS.md).
inline Flat HideSpot(int index, const Flat& player, const Flat& foes) {
    float dx = player.x - foes.x, dy = player.y - foes.y;
    const float d = std::hypot(dx, dy);
    if (!(d > 1.0f)) {
        dx = -1.0f;
        dy = 0.0f;
    } else {
        dx /= d;
        dy /= d;
    }
    const int i = index < 0 ? 0 : index % kMostParty;
    const int row = i / 4, col = i % 4;
    static constexpr float kCols[4] = {-65.0f, 65.0f, -195.0f, 195.0f};
    const float back = 300.0f + 140.0f * static_cast<float>(row);
    return {player.x + dx * back - dy * kCols[col], player.y + dy * back + dx * kCols[col]};
}

// --- Pointing: at an enemy, or at a place -------------------------------------------------------------------

struct Aimed {
    uintptr_t who = 0;  // an enemy
    float at[3] = {};   // the place the ray meets the ground (no enemy)
    bool place = false;
};
struct AimFoe {
    uintptr_t who = 0;
    float chest[3] = {};
};
inline constexpr float kAimConeDeg = 8.0f;
inline constexpr float kAimReachCm = 6000.0f;
inline constexpr float kGoMostCm = 4000.0f;
// `dir` a unit vector, `ground` the height of the player's feet. The enemy nearest to the ray's middle;
// else where the ray meets the ground's plane, kGoMostCm at most.
inline Aimed PickAim(const float from[3], const float dir[3], const AimFoe* foes, int n, float ground) {
    Aimed a;
    float best = std::cos(kAimConeDeg * 0.0174532925f);
    for (int i = 0; i < n; ++i) {
        const float d[3] = {foes[i].chest[0] - from[0], foes[i].chest[1] - from[1], foes[i].chest[2] - from[2]};
        const float len = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (!foes[i].who || !(len > 1.0f) || len > kAimReachCm) continue;
        const float c = (d[0] * dir[0] + d[1] * dir[1] + d[2] * dir[2]) / len;
        if (c < best) continue;
        best = c;
        a.who = foes[i].who;
        std::copy_n(foes[i].chest, 3, a.at);
    }
    if (a.who) return a;
    const float flat = std::hypot(dir[0], dir[1]);
    if (!(flat > 0.1f)) return a;  // straight up or down: no place
    float t = dir[2] < -0.01f ? (ground - from[2]) / dir[2] : kGoMostCm / flat;
    if (!(t > 0.0f)) return a;
    if (t * flat > kGoMostCm) t = kGoMostCm / flat;
    a.place = true;
    a.at[0] = from[0] + dir[0] * t;
    a.at[1] = from[1] + dir[1] * t;
    a.at[2] = ground;
    return a;
}

// --- What the enemy makes of it (MACRO-LOOP.md 3.1, 3.2, 7.4) ----------------------------------------------------

// One body's share: here, and not hidden. On Hide they add nothing until they fight.
inline constexpr uint64_t kFoughtMs = 10000;
struct Seen {
    Kind kind = Kind::Straw;
    bool here = false;
    bool hiding = false;
    uint64_t sinceFoughtMs = ~0ull;
};
inline heat::Party HeatOf(const Seen* s, int n) {
    heat::Party p;
    for (int i = 0; i < n; ++i) {
        if (!s[i].here || (s[i].hiding && s[i].sinceFoughtMs > kFoughtMs)) continue;
        ++(s[i].kind == Kind::Legend ? p.legends : p.straw);
    }
    return p;
}

// --- Asking the game for a friendly group ------------------------------------------------------------------------

// Somebody is wanted and nobody friendly who can fight is near. The three kinds of FollowerProbe.h in order,
// one at a time, then a rest: each ask takes the place of a group the game was about to draw.
class Seeker {
public:
    enum class Do : uint8_t { None, Ask, Drop };
    struct In {
        uint64_t now = 0;
        bool wanted = false;
        bool donor = false;    // one is near
        bool placed = false;   // the group asked for stands
        bool stuck = false;    // the game has none of that kind free
        float groupM = -1.0f;  // the player from it
    };
    static constexpr int kKinds = 3;
    static constexpr uint64_t kFirstMs = 4000;      // nobody near for this long
    static constexpr uint64_t kDrawMs = 90000;      // for the game to draw one
    static constexpr uint64_t kMeetMs = 25000;      // near it, and still nobody friendly
    static constexpr uint64_t kWalkMs = 240000;     // to walk there at all
    static constexpr uint64_t kRestMs = 180000;     // after all three
    static constexpr float kMetM = 60.0f;

    int kind() const { return kind_; }
    bool asking() const { return kind_ >= 0; }

    Do Step(const In& in) {
        if (!in.wanted || in.donor) {
            since_ = 0;
            if (kind_ < 0) return Do::None;
            kind_ = -1;
            return Do::Drop;
        }
        if (in.now < restUntil_) return Do::None;
        if (!since_) since_ = in.now ? in.now : 1;
        if (kind_ < 0) return in.now - since_ >= kFirstMs ? Next(in.now) : Do::None;
        if (!in.placed) return in.stuck || in.now - at_ >= kDrawMs ? Next(in.now) : Do::None;
        const bool met = in.groupM >= 0.0f && in.groupM <= kMetM;
        if (!met) met_ = 0;
        if (met && !met_) met_ = in.now;
        if ((met_ && in.now - met_ >= kMeetMs) || in.now - at_ >= kWalkMs) return Next(in.now);
        return Do::None;
    }
    void Reset() { *this = Seeker(); }

private:
    Do Next(uint64_t now) {
        at_ = now;
        met_ = 0;
        if (++kind_ < kKinds) return Do::Ask;
        kind_ = -1;
        since_ = 0;
        restUntil_ = now + kRestMs;
        return Do::Drop;
    }
    int kind_ = -1;
    uint64_t since_ = 0, at_ = 0, met_ = 0, restUntil_ = 0;
};

// --- One body on its way ---------------------------------------------------------------------------------------------

inline constexpr uint64_t kAfterLoadMs = 5000;     // of play, after a load
// The spawn system's own time for a member (kAppearMs 12 s, and up to SpawnView.h kMostWaitMs 45 s for a spot
// out of view) and a little more (checked in FollowersGame.cpp).
inline constexpr uint64_t kComeMostMs = 60000;
inline constexpr uint64_t kSideMs = 1000;          // the relationship is rebuilt a moment after the turn
inline constexpr uint64_t kSideAgainMs = 2000;     // looked at again, as long as they follow
inline constexpr int kSideTurned = 2;              // hostile this many looks in a row: sent away
inline constexpr uint64_t kAgainMs = 10000;        // after a try that made nobody
inline constexpr uint64_t kHostileAgainMs = 60000; // after a hostile one
inline constexpr int kMostHostile = 3;             // in a row: no more tries in this load

// How long until the next try.
inline uint64_t RetryMs(int triesInARow, bool hostile) {
    if (hostile) return kHostileAgainMs;
    const int n = triesInARow < 1 ? 1 : triesInARow > 6 ? 6 : triesInARow;
    return kAgainMs * static_cast<uint64_t>(n);
}

}  // namespace tsv::followers
