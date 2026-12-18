#pragma once

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

// RETIRED 2026-12-18 (the owner: "Ghost host needs to be reworked it doesn't make sense and is too
// powerful"): the spell `ghost_host` is Bunshin, the shadow double, now (game/jutsu/ShadowDouble.h);
// ghost_host.txt is its file. Nothing casts what is below any more: RealHit.cpp's run of it (the
// ghosts, the echo of every swing, the per-hit and hit-taken drains, the smoke) is gone. Kept only
// for the visible clones' code (GhostClones.cpp: TurnToJin for the Spirit Dog, IsClone, the attack
// keys; RoomMove's LeadStep) and tests/ghost_host_selftest.cpp; remove with them.
//
// "Ghost Host" (the mod's own name), the first hand-sign spell (game/HandSigns.h, research
// build/housekeeping/captures/HAND-SIGN-SPELLS-RESEARCH.md section 5, option A: echo strikes).
//
// On cast: every enemy in the fight near Jin (in the census or fought lately, within `range`,
// at most `most`) gets an invisible ghost, an anchor `anchor` cm in front of him toward Jin.
// Each swing of the player's that is a cut or a thrust and fast enough (`speed` at its peak)
// gives every ghosted enemy one hit at its end (the enemy Jin's own blade hit in that swing is
// skipped, so nobody is hit twice), from a line-of-sight ray from his ghost's anchor, at `echo`
// times the weapon's damage. An enemy who guards (reacting to Jin) takes it as a blocked hit,
// unless the swing was heavy (through his guard). Each echo hit costs `per hit` Resolve, each
// hit Jin takes `per taken`; the spell costs `cost` to cast (refused below it, when Resolve is
// known) and ends when Resolve is spent, after `time` s, or when Jin is down, rides, or a
// cutscene or a menu comes. infinite_resolve.txt makes it free.
//
// A toggle (the owner, 2026-12-11: "Make the spell last forever until you turn it off"): with
// `time` 0 (the default) it has no time limit; casting it again while it is up turns it off
// (the ghosts go in a puff of smoke, a pulse and the banner "Ghost Host: off"). It still ends
// when Jin is down, rides, in a cutscene or a menu, or when Ki runs out from the drains (a hit
// of a swing's echo dealt, a hit taken). With no enemy near it stays up, waiting for the next.
//
// ghost_host.txt (the game folder; on with no file, the spell itself needs hand_signs.txt):
//   off              the spell does nothing
//   dry              P2: each swing logs the enemies it would echo (distance, guard, amount,
//                    the ray's answer); no hit, no Resolve
//   resolve probe    P3: on cast, Resolve before and after a direct write of -0.5 (the HUD's
//                    bar: does it move?)
//   echo <0..2>  time <s>  range <m>  most <n>  cost <r>  per hit <r>  per taken <r>
//   speed <cm/s>  anchor <cm>
//   strike <s>       the ghosts also strike on their own every <s> (0: only on Jin's swings; 4 by
//                    default): with the sword sheathed or not, each ghosted enemy takes an echo
//                    hit from his ghost (free: the cast paid for them; a swing's echo costs
//                    `per hit` as before)
//   smoke <s>        the spirit smoke: the game's smoke bomb set off where a ghost appears (the
//                    cast) and where it strikes, at most once in <s> at one ghost (0: none; 4 by
//                    default); each strike also plays the Legends spawn-in's sound at him and
//                    bleeds him (the game's own hit)
//
// Why it "did nothing" (the owner, 2026-12-11, log 12:28:41): the echo only struck on Jin's
// swings (his sword stayed sheathed, so none came), its sparks show only with sparks.txt, and
// the visible clones were given up at 6 s while the spawn system needs 6.5 to 9 s for a member
// (its encounter whole for kStableMs 3 s, at its looks; its own kAppearMs is 12 s): all five
// were retired before their persons were asked. Now the ghosts strike on their own, each strike
// is seen and heard, and a clone is waited for until the spawn system itself gives up.
//   visible          the clones are real people of the game's (GhostClones.cpp, research
//                    build/housekeeping/captures/GHOST-HOST-VISIBLE-RESEARCH-2026-12-08.md):
//                    one per ghosted enemy, made as a roster member (MoreEnemies.cpp), turned
//                    to Jin's side (faction Japanese, hero relationship Buddy, the game's own
//                    setter), led to its anchor in front of the enemy (RoomMove.cpp's move
//                    commit), and asked one of its own attacks at him on each echoed swing (the
//                    game's ability ask). Its own AI fights on between. The echo hit stays the
//                    damage and the Resolve drain is unchanged; a ghost whose clone cannot be
//                    made is the invisible echo, as without the word.
//   visible probe    read only: on the cast, each enemy's faction, hero relationship, team and
//                    roster, the rosters a clone could be copied from and whether the game may
//                    spawn their kinds, and the attack keys learned so far; no clone is made
//   attack <hex>     the ability key each clone is asked (else the keys learned from the
//                    attacks of enemies of the clone's archetype on Jin)
//
// Pure: tested in tests/ghost_host_selftest.cpp; RealHit.cpp runs it in the camera update.
namespace tsv::ghosthost {

inline constexpr const char* kName = "Ghost Host";
inline constexpr int kMostGhosts = 8;

struct Config {
    bool on = true;
    bool dry = false;
    bool resolveProbe = false;
    float echo = 0.6f;       // of the weapon's damage
    float time = 0.0f;       // s (0: until it is turned off)
    float range = 15.0f;     // m
    int most = 6;
    float cost = 1.0f;       // Resolve to cast
    float perHit = 0.10f;    // Resolve per echo hit dealt
    float perTaken = 0.25f;  // Resolve per hit Jin takes
    float speed = 700.0f;    // cm/s: the swing's peak tip speed at least
    float anchor = 130.0f;   // cm in front of him
    float strike = 4.0f;     // s between the ghosts' own strikes (0: none)
    float smoke = 4.0f;      // s: the spirit smoke at one ghost at most once in this (0: none)
    bool visible = false;     // real clones (GhostClones.cpp)
    bool visibleProbe = false;  // read only: what a clone would be made from
    uint64_t attackKey = 0;   // 0: learned (AttackKeys)
    int badLines = 0;
};

// A whole hex number of up to 16 digits (an optional 0x), not 0.
inline bool HexKey(const std::string& word, uint64_t* out) {
    size_t i = word.size() > 2 && word[0] == '0' && (word[1] == 'x' || word[1] == 'X') ? 2 : 0;
    if (i >= word.size() || word.size() - i > 16) return false;
    uint64_t v = 0;
    for (; i < word.size(); ++i) {
        const char ch = word[i];
        int d = -1;
        if (ch >= '0' && ch <= '9') d = ch - '0';
        else if (ch >= 'a' && ch <= 'f') d = ch - 'a' + 10;
        else if (ch >= 'A' && ch <= 'F') d = ch - 'A' + 10;
        if (d < 0) return false;
        v = (v << 4) | static_cast<uint64_t>(d);
    }
    if (v == 0) return false;
    *out = v;
    return true;
}

inline std::vector<std::string> Words(const std::string& line) {
    std::vector<std::string> words;
    size_t i = 0;
    while (i < line.size()) {
        while (i < line.size() && (line[i] == ' ' || line[i] == '\t' || line[i] == '\r')) ++i;
        const size_t start = i;
        while (i < line.size() && line[i] != ' ' && line[i] != '\t' && line[i] != '\r') ++i;
        if (i > start) words.push_back(line.substr(start, i - start));
    }
    return words;
}

inline bool Number(const std::string& word, float lo, float hi, float* out) {
    char* end = nullptr;
    const float v = std::strtof(word.c_str(), &end);
    if (end == word.c_str() || *end != '\0' || !(v >= lo) || !(v <= hi)) return false;
    *out = v;
    return true;
}

inline Config Parse(bool exists, const std::string& text) {
    Config c;
    (void)exists;  // on with no file
    size_t at = 0;
    while (at <= text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        const std::vector<std::string> w = Words(line);
        if (w.empty()) continue;
        bool ok = false;
        float v = 0.0f;
        if (w.size() == 1 && w[0] == "off") {
            c.on = false;
            ok = true;
        } else if (w.size() == 1 && w[0] == "dry") {
            c.dry = true;
            ok = true;
        } else if (w.size() == 2 && w[0] == "resolve" && w[1] == "probe") {
            c.resolveProbe = true;
            ok = true;
        } else if (w.size() == 1 && w[0] == "visible") {
            c.visible = true;
            ok = true;
        } else if (w.size() == 2 && w[0] == "visible" && w[1] == "probe") {
            c.visibleProbe = true;
            ok = true;
        } else if (w.size() == 2 && w[0] == "attack") {
            ok = HexKey(w[1], &c.attackKey);
        } else if (w.size() == 2) {
            if (w[0] == "echo") ok = Number(w[1], 0.0f, 2.0f, &c.echo);
            else if (w[0] == "time") ok = Number(w[1], 0.0f, 3600.0f, &c.time);
            else if (w[0] == "range") ok = Number(w[1], 1.0f, 60.0f, &c.range);
            else if (w[0] == "most" && Number(w[1], 1.0f, static_cast<float>(kMostGhosts), &v) &&
                     v == std::floor(v)) {
                c.most = static_cast<int>(v);
                ok = true;
            } else if (w[0] == "cost") ok = Number(w[1], 0.0f, 10.0f, &c.cost);
            else if (w[0] == "speed") ok = Number(w[1], 0.0f, 6000.0f, &c.speed);
            else if (w[0] == "anchor") ok = Number(w[1], 30.0f, 400.0f, &c.anchor);
            else if (w[0] == "strike") ok = Number(w[1], 0.0f, 60.0f, &c.strike);
            else if (w[0] == "smoke") ok = Number(w[1], 0.0f, 60.0f, &c.smoke);
        } else if (w.size() == 3 && w[0] == "per") {
            if (w[1] == "hit") ok = Number(w[2], 0.0f, 5.0f, &c.perHit);
            else if (w[1] == "taken") ok = Number(w[2], 0.0f, 5.0f, &c.perTaken);
        }
        if (!ok) ++c.badLines;
    }
    return c;
}

// The ghost's anchor on the flat: from the enemy `foe` toward Jin `jin` (x, y in cm, the game's
// Z up), `anchor` cm, but never past half way when Jin is nearer than that (at least 40 cm).
inline bool Anchor(const float jin[2], const float foe[2], float anchor, float out[2]) {
    const float dx = jin[0] - foe[0], dy = jin[1] - foe[1];
    const float apart = std::sqrt(dx * dx + dy * dy);
    if (!(apart > 1.0f) || !std::isfinite(apart)) return false;
    float reach = anchor;
    if (reach > 0.5f * apart) reach = std::fmax(40.0f, 0.5f * apart);
    if (reach > apart) reach = apart;
    out[0] = foe[0] + dx / apart * reach;
    out[1] = foe[1] + dy / apart * reach;
    return true;
}

// An echo hit's damage: the weapon's times `echo`.
inline float EchoAmount(float weapon, float echo) {
    if (!(weapon > 0.0f) || !std::isfinite(weapon)) weapon = 25.0f;  // a katana's
    if (!(echo >= 0.0f)) echo = 0.0f;
    return weapon * echo;
}

// When a swing echoes: once per swing number, at its end (the swing stops, the next one
// starts, or kEchoWaitMs after it qualified), if it ever qualified (a cut or a thrust, its
// peak fast enough). At the end, so the enemy Jin's own blade hit in it is known.
inline constexpr uint64_t kEchoWaitMs = 350;

class EchoTimer {
public:
    // `number` the swing's (0: none yet), `active` whether it is being swung, `qualified` it
    // is a cut or thrust fast enough now. Returns the swing number to echo now, else 0.
    uint32_t Update(uint32_t number, bool active, bool qualified, uint64_t nowMs) {
        uint32_t fire = 0;
        if (number != current_) {
            if (pending_ && current_ != fired_) fire = current_;  // the swing before ended
            current_ = number;
            pending_ = false;
        }
        if (active && qualified && !pending_ && current_ != fired_ && current_ != 0) {
            pending_ = true;
            qualifiedAt_ = nowMs;
        }
        if (fire == 0 && pending_ && current_ != fired_ &&
            (!active || nowMs - qualifiedAt_ >= kEchoWaitMs)) {
            fire = current_;
        }
        if (fire != 0) {
            fired_ = fire;
            if (fire == current_) pending_ = false;
        }
        return fire;
    }
    // The swing now is not echoed (the spell began during it).
    void Skip(uint32_t number) {
        current_ = number;
        fired_ = number;
        pending_ = false;
    }

private:
    uint32_t current_ = 0;
    uint32_t fired_ = 0;
    bool pending_ = false;
    uint64_t qualifiedAt_ = 0;
};

// The ghosts' own strike (`strike`): due when `strike` s passed since the last strike or echo
// (`lastMs`, the cast's time at first), the spell up and a ghost to strike.
inline bool StrikeDue(const Config& c, uint64_t lastMs, uint64_t nowMs, int ghosts) {
    if (!(c.strike > 0.0f) || c.dry || ghosts <= 0 || nowMs < lastMs) return false;
    return static_cast<double>(nowMs - lastMs) >= static_cast<double>(c.strike) * 1000.0;
}

// The spirit smoke's gate: at one ghost at most once in `smoke` s, and never two smokes closer
// than kSmokeGapMs (the cast's ghosts appear one after another, not in one frame's burst).
inline constexpr uint64_t kSmokeGapMs = 150;

class SmokeGate {
public:
    void Reset() { *this = SmokeGate{}; }
    // Whether ghost `slot` may smoke now; when true, it is counted as smoked.
    bool Allow(int slot, uint64_t nowMs, float smokeS) {
        if (!(smokeS > 0.0f) || slot < 0 || slot >= kMostGhosts) return false;
        if (any_ && nowMs < last_ + kSmokeGapMs) return false;
        const uint64_t every = static_cast<uint64_t>(static_cast<double>(smokeS) * 1000.0 + 0.5);
        if (at_[slot] != 0 && nowMs < at_[slot] + every) return false;
        at_[slot] = nowMs ? nowMs : 1;
        last_ = nowMs;
        any_ = true;
        return true;
    }
    // Ghost `slot` stands for someone else now: its smoke may come again at once.
    void Forget(int slot) {
        if (slot >= 0 && slot < kMostGhosts) at_[slot] = 0;
    }

private:
    uint64_t at_[kMostGhosts] = {};
    uint64_t last_ = 0;
    bool any_ = false;
};

// Why it ends, or None.
enum class End { None, Time, Resolve, Down, Riding, Cutscene, Menu, NoFoes, Off, Toggled };

inline const char* EndName(End why) {
    switch (why) {
        case End::Time: return "its time is over";
        case End::Resolve: return "Resolve is spent";
        case End::Down: return "Jin is down";
        case End::Riding: return "Jin rides";
        case End::Cutscene: return "a cutscene";
        case End::Menu: return "a menu";
        case End::NoFoes: return "no enemy left in the fight";
        case End::Off: return "ghost_host.txt \"off\"";
        case End::Toggled: return "turned off by its sign";
        default: return "";
    }
}

struct World {
    bool down = false;
    bool riding = false;
    bool cutscene = false;
    bool menu = false;
    bool resolveKnown = false;
    float resolve = 0.0f;
    bool free = false;  // infinite_resolve.txt
    int foes = 0;       // living ghosted enemies
};

// Its end now, `sinceMs` after it began.
inline End EndNow(const Config& c, const World& w, uint64_t sinceMs) {
    if (!c.on) return End::Off;
    if (w.down) return End::Down;
    if (w.riding) return End::Riding;
    if (w.cutscene) return End::Cutscene;
    if (w.menu) return End::Menu;
    if (c.time > 0.0f && static_cast<double>(sinceMs) >= static_cast<double>(c.time) * 1000.0) {
        return End::Time;
    }
    if (!c.dry && !w.free && w.resolveKnown && !(w.resolve > 0.001f)) return End::Resolve;
    // No enemy near is no end (a toggle): the ghosts wait for the next (End::NoFoes unused).
    return End::None;
}

// The cast: refused when Resolve is known, not free, and under the cost.
inline bool MayCast(const Config& c, bool resolveKnown, float resolve, bool free) {
    if (!c.on) return false;
    if (c.dry || free || !resolveKnown) return true;
    return resolve + 0.001f >= c.cost;
}

// Resolve to take for `hits` echo hits dealt and `taken` hits on Jin.
inline float Drain(const Config& c, int hits, int taken) {
    return c.perHit * static_cast<float>(hits > 0 ? hits : 0) +
           c.perTaken * static_cast<float>(taken > 0 ? taken : 0);
}


// --- Visible clones ("visible"; GhostClones.cpp runs them) ----------------------------------
//
// The game's sides, from the exe (static, v1053.9.1110.1020; the research note):
//   person +0x3670 int  DEFAULT_FACTION (the script property's field): 0 Japanese, 1 Mongol,
//                       2 BanditDefault, 3 BanditMongolAlly, 4 Predator, 5 Prey (the enum's
//                       names at +0x17CC028). CURRENT_FACTION (+0x693260) is the roster's
//                       override ([[+0x3E90]+0x28]+0xF0+0x70) when not -1, else this.
//   person +0x3674 int  DEFAULT_HERO_RELATIONSHIP, set by +0x69F4B0(person, value), which
//                       recomputes +0x367C (CURRENT_HERO_RELATIONSHIP, +0x69C520: the
//                       override +0x68, else 0 while +0x3E8C is 2, else +0x3674) and tells the
//                       hero (+0x8EFC70). 0 Buddy, 1 BuddyIndependent, 2 Enemy (+0x17CC0C8);
//                       IS_HERO_BUDDY (+0x691540) is "+0x367C <= 1".
//   The relationship table (+0x180C5D0, rebuilt by +0x94C280) copies each person's faction
//   (+0x1C), hero relationship (+0x20) and buddy flag (+0x29) into its rows; two people of one
//   team id (vtable +0x248: [[+0x3E90]+0x28]+0x24C) are judged by +0x9553A0 first, others by
//   their factions (+0x955440).
inline constexpr int32_t kJapanese = 0;
inline constexpr int32_t kMongol = 1;
inline constexpr int32_t kBuddy = 0;
inline constexpr int32_t kEnemyRelationship = 2;

// Where a clone could be copied from: a member of a roster whose person was seen.
struct Donor {
    bool alive = false;
    bool fighter = false;   // not a villager or an animal
    bool ally = false;      // of Jin's side now (the game's side test, horde::SideOf; or
                            // faction Japanese and hero relationship Buddy)
    bool japanese = false;  // faction 0: looks like Jin's people (a samurai, a ronin)
    bool sameAsFoe = false; // the roster of the enemy the ghost stands for
    bool maySpawn = false;  // the game's spawn manager takes its kind now
    float meters = 0.0f;    // from Jin
};

// How good a donor is, or below 0 if it is none. An ally first (Jin's side: no team shared
// with the enemies), then Japanese, then near; a Mongol of the enemy's own roster last (he
// would share his team: the clone may stay friends with them).
inline float DonorScore(const Donor& d) {
    if (!d.fighter || !d.maySpawn) return -1.0f;
    float score = 0.0f;
    if (d.ally) score += 400.0f;
    if (d.japanese) score += 200.0f;
    if (d.sameAsFoe) score -= 100.0f;
    if (d.alive) score += 20.0f;
    const float m = std::isfinite(d.meters) && d.meters > 0.0f ? d.meters : 0.0f;
    score += 100.0f - (m > 100.0f ? 100.0f : m);  // nearer is better (streamed in)
    return score;
}

// The team probe (docs/JUTSU.md 3.3): whether a clone and its enemy are of one team by the
// game's side test (+0x847D80: 0 no team, 1 or 2 by the team, 3 or 4 a hero). Same-team pairs
// are decided by the game's own table (+0x9553A0), which may keep their hits off each other.
enum class Teams : uint8_t { Unknown, Same, Apart, Hero };

inline Teams TeamsOf(int cloneSide, int foeSide) {
    if (cloneSide == 3 || cloneSide == 4) return Teams::Hero;
    if ((cloneSide != 1 && cloneSide != 2) || (foeSide != 1 && foeSide != 2)) return Teams::Unknown;
    return cloneSide == foeSide ? Teams::Same : Teams::Apart;
}

inline const char* TeamsName(Teams t) {
    switch (t) {
        case Teams::Same: return "the SAME team as its enemy (the game's same-team table decides: "
                                 "their hits may not land on each other)";
        case Teams::Apart: return "a different team from its enemy (hits should land both ways)";
        case Teams::Hero: return "a hero's side";
        default: return "a team not known (no team component, or its enemy's not known)";
    }
}

// The best of `n` donors, or -1.
inline int BestDonor(const Donor* donors, int n) {
    int best = -1;
    for (int i = 0; i < n; ++i) {
        const float s = DonorScore(donors[i]);
        if (s < 0.0f) continue;
        if (best < 0 || s > DonorScore(donors[best])) best = i;
    }
    return best;
}

// The attacks enemies made on Jin, by archetype: the key of the move their weapon played
// ([weapon+0x5E8], BlockHit's hit request). A clone of that archetype is asked one of them.
class AttackKeys {
public:
    static constexpr int kSize = 32;
    static constexpr int kPerArchetype = 4;

    void Note(int32_t archetype, uint64_t key, uint64_t now) {
        if (archetype < 0 || key == 0) return;
        Entry* slot = nullptr;
        for (Entry& e : entries_) {
            if (e.archetype == archetype && e.key == key) {
                e.at = now;
                ++e.seen;
                return;
            }
        }
        int mine = 0;
        Entry* oldestMine = nullptr;
        for (Entry& e : entries_) {
            if (e.archetype != archetype || e.key == 0) continue;
            ++mine;
            if (!oldestMine || e.at < oldestMine->at) oldestMine = &e;
        }
        if (mine >= kPerArchetype) {
            slot = oldestMine;
        } else {
            for (Entry& e : entries_) {
                if (e.key == 0) {
                    slot = &e;
                    break;
                }
                if (!slot || e.at < slot->at) slot = &e;
            }
        }
        *slot = Entry{archetype, key, now, 1};
    }

    // The `turn`th key of this archetype (round the ones known, most seen first); 0 if none.
    uint64_t Pick(int32_t archetype, uint32_t turn) const {
        const Entry* mine[kPerArchetype] = {};
        int n = 0;
        for (const Entry& e : entries_) {
            if (e.key != 0 && e.archetype == archetype && n < kPerArchetype) mine[n++] = &e;
        }
        if (n == 0) return 0;
        for (int i = 1; i < n; ++i) {  // most seen first, then the oldest key first
            for (int k = i; k > 0; --k) {
                const Entry* a = mine[k - 1];
                const Entry* b = mine[k];
                if (b->seen > a->seen || (b->seen == a->seen && b->key < a->key)) {
                    mine[k - 1] = b;
                    mine[k] = a;
                }
            }
        }
        return mine[turn % static_cast<uint32_t>(n)]->key;
    }

    int Count(int32_t archetype) const {
        int n = 0;
        for (const Entry& e : entries_) n += e.key != 0 && e.archetype == archetype;
        return n;
    }

    int Total() const {
        int n = 0;
        for (const Entry& e : entries_) n += e.key != 0;
        return n;
    }

private:
    struct Entry {
        int32_t archetype = -1;
        uint64_t key = 0;
        uint64_t at = 0;
        uint32_t seen = 0;
    };
    Entry entries_[kSize];
};

// A clone's life, one per ghost.
enum class Clone { None, Asked, Turned, Gone, Failed };

inline const char* CloneName(Clone c) {
    switch (c) {
        case Clone::Asked: return "asked of its roster";
        case Clone::Turned: return "up, on Jin's side";
        case Clone::Gone: return "gone";
        case Clone::Failed: return "not made (the echo stands in)";
        default: return "none";
    }
}

// A clone not there by then fails. Longer than the spawn system's own kAppearMs (12 s, checked in
// GhostClones.cpp): its members wait for their encounter to be whole for 3 s, at its looks, and
// appeared 3.5 to 8.5 s after they were made in the owner's log (2026-12-11); 6 s gave them up.
inline constexpr uint64_t kAppearMs = 13000;
inline constexpr float kLeashCm = 60.0f;      // within this of the anchor, the clone is left be
inline constexpr float kWalkCmS = 450.0f;     // led back to it at this speed
inline constexpr float kJumpCm = 2500.0f;     // farther (appeared at its roster's place): moved
                                              // there in one step

// What the clone's ghost needs this frame.
enum class CloneDo { Nothing, Turn, Lead, GiveUp, Echo };

// `state` the clone's, `sinceMs` since it was asked, `person` it has appeared, `alive` its
// person lives, `fromAnchor` cm from its anchor.
inline CloneDo CloneNext(Clone state, uint64_t sinceMs, bool person, bool alive, float fromAnchor) {
    switch (state) {
        case Clone::Asked:
            if (person) return CloneDo::Turn;
            return sinceMs >= kAppearMs ? CloneDo::GiveUp : CloneDo::Nothing;
        case Clone::Turned:
            if (!person || !alive) return CloneDo::Echo;  // died or went: the echo stands in
            return std::isfinite(fromAnchor) && fromAnchor > kLeashCm ? CloneDo::Lead
                                                                       : CloneDo::Nothing;
        case Clone::Gone:
        case Clone::Failed:
        case Clone::None:
        default:
            return CloneDo::Echo;
    }
}

// The step (X, Y, cm) that leads a clone from `at` toward `to` this update of `dt` s: at most
// kWalkCmS a second, the whole way at once from farther than kJumpCm, nothing within kLeashCm.
inline void LeadStep(const float at[2], const float to[2], float dt, float out[2]) {
    out[0] = out[1] = 0.0f;
    const float dx = to[0] - at[0], dy = to[1] - at[1];
    const float d = std::sqrt(dx * dx + dy * dy);
    if (!std::isfinite(d) || d <= kLeashCm * 0.5f) return;
    if (d > kJumpCm) {
        out[0] = dx;
        out[1] = dy;
        return;
    }
    if (!(dt > 0.0f)) return;
    const float step = std::fmin(d - kLeashCm * 0.5f, kWalkCmS * std::fmin(dt, 0.1f));
    out[0] = dx / d * step;
    out[1] = dy / d * step;
}

}  // namespace tsv::ghosthost
