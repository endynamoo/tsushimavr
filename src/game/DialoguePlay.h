// DialoguePlay: how the running game uses the talk (Dialogue.h), still without any game or Windows code, so
// dialogue_selftest can play it: dialogue.txt, where the people of a village stand, who is in reach and
// looked at, the facts from the book and the purse, and the talk that is going on (Session: its request
// handed over once, what ends it, its memory over a load). DialogueGame.cpp wires it (docs/DIALOGUE.md).
#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "game/Campaign.h"
#include "game/Dialogue.h"
#include "game/EconomyPlay.h"
#include "game/FortressReact.h"
#include "game/InGameMenu.h"
#include "game/KiLevel.h"
#include "game/Raids.h"
#include "game/Territory.h"
#include "game/Villages.h"

namespace tsv::dialogue {

// --- dialogue.txt --------------------------------------------------------------------------------------

// The file there: on, unless it says `off`. `#` starts a comment. Numbers follow their word.
//   reach <m>     how near someone with a place of their own is spoken to (1 to 10; 3)
//   centre <m>    ... and someone who stands at the village's centre, which is no exact place (3 to 30; 8)
//   facing <deg>  how far off them the player may look (10 to 180; 40)
//   stop <x>      the game's time while a talk is up (0.001 to 0.25; 0.01): a near stop, never 0, or the
//                 game's thread stands still too and nothing could be paid while the page is up
//   no_news       no banner that says where the headman is
struct Switch {
    bool on = false;
    bool news = true;
    float reachM = 3.0f;
    float centreM = 8.0f;
    float facingDeg = 40.0f;
    float stop = 0.01f;
    int bad = 0;  // words not understood
};
inline Switch ParseSwitch(const std::string& text, bool present) {
    Switch s;
    s.on = present;
    struct Number {
        const char* word;
        float* value;
        float least, most;
    } numbers[] = {{"reach", &s.reachM, 1.0f, 10.0f},
                   {"centre", &s.centreM, 3.0f, 30.0f},
                   {"facing", &s.facingDeg, 10.0f, 180.0f},
                   {"stop", &s.stop, 0.001f, 0.25f}};
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        std::istringstream words(line);
        std::string w;
        Number* want = nullptr;
        while (words >> w) {
            w = villages::Lower(w);
            if (want) {
                float v = 0.0f;
                if (villages::NumberFrom(w, &v)) {
                    *want->value = v < want->least ? want->least : v > want->most ? want->most : v;
                    want = nullptr;
                    continue;
                }
                ++s.bad;  // no number after it: the default stays, and this word is read as a word
                want = nullptr;
            }
            for (Number& n : numbers) {
                if (w == n.word) want = &n;
            }
            if (want) continue;
            if (w == "on") s.on = present;
            else if (w == "off") s.on = false;
            else if (w == "news") s.news = true;
            else if (w == "no_news") s.news = false;
            else ++s.bad;
        }
        if (want) ++s.bad;
    }
    return s;
}
inline std::string Describe(const Switch& s) {
    if (!s.on) return "off (nobody in a freed village can be spoken to)";
    char b[260];
    std::snprintf(b, sizeof(b),
                  "ON: walk up to the people of a freed village, look at them and press the right trigger (within %.1f m; "
                  "%.1f m at the village's centre; %.0f deg); the game's time x%.3f while a talk is up; %s",
                  s.reachM, s.centreM, s.facingDeg, s.stop,
                  s.news ? "a banner says where the headman is" : "no banner for the headman");
    return b;
}

// --- Where they stand (MACRO-LOOP.md 6.1; VILLAGES.md) ---------------------------------------------------

// A place of the game's own where a smith (15), a tailor (16) or a merchant (18) works (HERODESTK kinds,
// VillagesCapture.h VendorKind).
struct GameVendor {
    int kind = 0;
    float at[3] = {};
};
inline constexpr int kSwordsmith = 15, kTailor = 16, kGeneralStore = 18;
inline constexpr float kVendorNearM = 100.0f;  // of the village's centre: this village's

enum class From : uint8_t { File, Game, Centre };
inline const char* FromText(From f) {
    switch (f) {
        case From::File: return "villages.txt's spot";
        case From::Game: return "the game's own vendor's place";
        case From::Centre: return "the village's centre";
    }
    return "?";
}

struct Stand {
    uint64_t village = 0;
    Role role = Role::Headman;
    std::string tag;     // which of the role: villages.txt's tag=, "2" and on for one without
    float at[3] = {};    // the world, cm
    From from = From::Centre;
    uint64_t Key() const { return SpeakerKey(village, role, tag); }
};

inline float FlatM(const float a[3], const float b[3]) { return std::hypot(a[0] - b[0], a[1] - b[1]) / 100.0f; }

// Where a role stands that no line places: the smith and the trader where the game's own work, the rest at
// the village's centre, a few steps apart, so looking at one tells them apart (nobody is seen there yet).
inline Stand DefaultStand(const territory::Place& v, Role role, const std::vector<GameVendor>& game) {
    Stand s;
    s.village = v.id;
    s.role = role;
    s.at[0] = v.x;
    s.at[1] = v.y;
    s.at[2] = v.z;
    const float centre[3] = {v.x, v.y, v.z};
    const auto at = [&](int kind) {
        const GameVendor* best = nullptr;
        for (const GameVendor& g : game) {
            if (g.kind != kind || !(FlatM(g.at, centre) <= kVendorNearM)) continue;
            if (!best || FlatM(g.at, centre) < FlatM(best->at, centre)) best = &g;
        }
        if (!best) return false;
        for (int i = 0; i < 3; ++i) s.at[i] = best->at[i];
        s.from = From::Game;
        return true;
    };
    constexpr float kApart = 600.0f;
    switch (role) {
        case Role::Recruiter: s.at[0] += kApart; break;
        case Role::Smith:
            if (!at(kSwordsmith) && !at(kTailor)) s.at[0] -= kApart;
            break;
        case Role::Trader:
            if (!at(kGeneralStore)) s.at[1] += kApart;
            break;
        default: break;
    }
    return s;
}

// Everyone a village can have, whatever its phase (There, below, says who is there now). villages.txt first:
// each of its vendor lines is one, at its spot or, with none given, at the role's default place; a line that
// says `off` is nobody. A role with no vendor line stands at its default place unless the village's own line
// names its roles and leaves it out. The shipped file has neither, so everyone is there without any editing.
inline std::vector<Stand> StandsOf(const territory::Place& v, const villages::Table& table,
                                   const std::vector<GameVendor>& game) {
    std::vector<Stand> out;
    const villages::Village* line = villages::Find(table, v.id);
    const std::vector<villages::Vendor> vendors = villages::VendorsOf(table, v.id);
    for (int i = 0; i < villages::kRoleCount; ++i) {
        const Role role = static_cast<Role>(i);
        bool said = false, atDefault = false;
        int untagged = 0;
        for (const villages::Vendor& n : vendors) {
            if (n.role != role) continue;
            said = true;
            // (Counted when off too: turning one off does not make the next one a stranger.)
            std::string tag = n.tag;
            if (tag.empty() && ++untagged > 1) tag = std::to_string(untagged);
            if (n.hasOn && !n.on) continue;
            Stand s = DefaultStand(v, role, game);
            if (n.hasSpot) {
                s.at[0] = n.x;
                s.at[1] = n.y;
                s.at[2] = n.z;
                s.from = From::File;
            } else if (atDefault) {
                continue;  // two at one default place would be one voice from one spot
            } else {
                atDefault = true;
            }
            s.tag = tag;
            out.push_back(s);
        }
        if (said || (line && line->hasRoles && !(line->roles & villages::RoleBit(role)))) continue;
        out.push_back(DefaultStand(v, role, game));
    }
    return out;
}

// The phase a raided village had before the raid: who lives there does not change with it.
inline Phase PhaseBehind(const territory::Place& p) {
    return p.state == territory::State::Raided ? territory::PhaseOf(territory::State::Freed, p.fort, p.restore)
                                               : territory::PhaseOf(p);
}
// This role can be spoken to there now (in a raid too: they answer in a line).
inline bool There(Role r, const territory::Place& p) { return RoleOpens(r, PhaseBehind(p)); }

// The village the player is in: the nearest by its centre or by any spot villages.txt gives it.
inline constexpr float kVillageM = 250.0f;
inline const territory::Place* VillageHere(const std::vector<territory::Place>& places, const villages::Table& table,
                                           const float at[3], float withinM = kVillageM) {
    const territory::Place* best = nullptr;
    float bestM = withinM;
    for (const territory::Place& p : places) {
        if (p.kind != territory::Kind::Village || !p.placed) continue;
        const float centre[3] = {p.x, p.y, p.z};
        float m = FlatM(at, centre);
        for (const villages::Vendor& v : table.vendors) {
            if (v.village != p.id || !v.hasSpot || (v.hasOn && !v.on)) continue;
            const float spot[3] = {v.x, v.y, v.z};
            m = std::fmin(m, FlatM(at, spot));
        }
        if (m <= bestM) {
            best = &p;
            bestM = m;
        }
    }
    return best;
}

// --- Who is in reach and looked at --------------------------------------------------------------------------

struct Look {
    float at[3] = {};    // the player (the world, cm)
    bool known = false;  // the view's heading read; without it everyone in reach counts as looked at
    float yaw = 0.0f;    // radians: x = cos, y = sin
};
struct Pick {
    int index = -1;      // into the stands; -1 nobody
    float m = 0.0f, offDeg = 0.0f;
    int unseen = -1;     // somebody in reach, but not looked at (for the log)
};

inline float ReachM(const Stand& s, const Switch& w) { return s.from == From::Centre ? w.centreM : w.reachM; }
// The talk goes on until the player is this far away.
inline float LeaveM(const Stand& s, const Switch& w) { return ReachM(s, w) + 4.0f; }

inline float OffDeg(const Look& l, const float to[3]) {
    if (!l.known) return 0.0f;
    float d = std::atan2(to[1] - l.at[1], to[0] - l.at[0]) - l.yaw;
    d = std::fmod(std::fabs(d), 6.2831853f);
    return (d > 3.1415927f ? 6.2831853f - d : d) * 57.29578f;
}

// Closer than this a direction says nothing (and nobody stands there yet): in reach is enough.
inline constexpr float kOnItM = 1.5f;
// Heights: a spot is on the player's floor; the centre is a map marker's height, which may be a roof's.
inline constexpr float kFloorM = 3.0f, kCentreFloorM = 25.0f;

// `held`: the one offered last time (Stand::Key), let go only a little further out, so standing at the edge
// does not make the prompt flicker.
inline Pick PickStand(const std::vector<Stand>& stands, const territory::Place& village, const Look& l, const Switch& w,
                      uint64_t held = 0) {
    Pick best;
    float bestScore = 0.0f;
    for (size_t i = 0; i < stands.size(); ++i) {
        const Stand& s = stands[i];
        if (!There(s.role, village)) continue;
        const bool had = held && s.Key() == held;
        const float reach = ReachM(s, w) + (had ? 0.7f : 0.0f), cone = w.facingDeg + (had ? 15.0f : 0.0f);
        const float m = FlatM(l.at, s.at), up = std::fabs(l.at[2] - s.at[2]) / 100.0f;
        if (!(m <= reach) || !(up <= (s.from == From::Centre ? kCentreFloorM : kFloorM))) continue;
        const float off = OffDeg(l, s.at);
        if (off > cone && m > kOnItM) {
            best.unseen = static_cast<int>(i);
            continue;
        }
        // The one looked at most; how near only decides between two in one direction.
        const float score = (m > kOnItM ? off : 0.0f) + 10.0f * m / reach - (had ? 5.0f : 0.0f);
        if (best.index >= 0 && score >= bestScore) continue;
        best.index = static_cast<int>(i);
        best.m = m;
        best.offDeg = off;
        bestScore = score;
    }
    return best;
}

// "Headman: right trigger to talk" (the banners make a title of what stands before the colon).
inline std::string PromptText(Role role, bool sheathe) {
    std::string name = villages::RoleWord(role);
    if (!name.empty()) name[0] = static_cast<char>(name[0] - 'a' + 'A');
    return name + (sheathe ? ": put your blade away to talk" : ": right trigger to talk");
}

// Nobody is seen at the headman's place yet, so a banner says where it is, on coming near: once a village,
// and again only after kWayAgainMs of play.
inline constexpr float kWayM = 80.0f;
inline constexpr uint64_t kWayAgainMs = 15ull * 60000ull;
class Way {
public:
    bool Due(uint64_t village, float m, float reachM, uint64_t clockMs) {
        const auto it = said_.find(village);
        if (it != said_.end() && clockMs >= it->second && clockMs - it->second < kWayAgainMs) return false;
        if (!(m <= kWayM)) return false;
        said_[village] = clockMs;
        return m > reachM;  // already before them: the prompt says it
    }
    void Forget() { said_.clear(); }

private:
    std::map<uint64_t, uint64_t> said_;
};
// "Azamo: the headman is 40 m north. Walk up to talk"
inline std::string WayText(const std::string& village, float m, const char* dir) {
    const int metres = static_cast<int>(m / 5.0f + 0.5f) * 5;
    return ShortName(village) + ": the headman is " + std::to_string(metres < 5 ? 5 : metres) + " m " + dir + ". Walk up to talk";
}

// --- The facts ------------------------------------------------------------------------------------------------

// A Mongol-held place that can be picked on the War page (its open tale, QuestsGame.h Track).
struct Mark {
    uint64_t place = 0;
    uint64_t tale = 0;
    bool picked = false;
};

// What the game side reads, all of it at one moment.
struct World {
    uint64_t clockMs = 0;                    // Session::clockMs
    std::vector<territory::Place> places;    // the book
    const villages::Table* table = nullptr;  // villages.txt
    kilevel::Config ki;
    campaign::Progress progress;
    std::string gameName;       // the game's own name for the village, "" not read
    bool economyOn = false;
    bool purseKnown = false;    // the gear is on and read: there is something to pay from
    Purse purse;
    float plunder = 0.0f;
    bool folkKnown = false;     // morale is on, and the village's people have been looked at
    morale::Folk folk;
    int food = 0;               // carried
    float threatM = -1.0f;      // raids::ThreatM: -1 nobody is raided
    bool smith = false;         // the page the smith's work is done on is there, and perks.txt on
    bool marksKnown = false;    // the tales have been looked at
    std::vector<Mark> marks;
    int party = -1, partyMost = 4;  // the followers; -1: this build has none (Hire stays greyed)
};

// (What is not known stays not known: the raids beaten at one village, the days since it was freed and the
// night have no reader yet, and no region's trial can be fought yet, so nobody speaks of one.)
inline Facts FactsOf(const Stand& s, const World& w) {
    static const villages::Table kNoTable;
    const villages::Table& table = w.table ? *w.table : kNoTable;
    Facts f;
    f.nowMs = w.clockMs;
    f.village = s.village;
    f.role = s.role;
    f.tag = s.tag;
    f.can = AskBit(Ask::News) | AskBit(Ask::Hire);
    if (w.economyOn) f.can |= AskBit(Ask::Feed);
    if (w.economyOn && w.purseKnown) f.can |= AskBit(Ask::Collect);
    if (w.purseKnown) f.can |= AskBit(Ask::Trade);
    if (w.smith) f.can |= AskBit(Ask::OpenSmith);
    if (w.marksKnown) f.can |= AskBit(Ask::MarkCamp);
    const territory::Place* p = nullptr;
    for (const territory::Place& q : w.places) {
        if (q.id == s.village) p = &q;
    }
    if (!p) {
        f.phase = Phase::Held;  // not in the book: nobody to speak to (GateOf: Lost)
        return f;
    }
    f.phase = territory::PhaseOf(*p);
    f.timesLost = p->timesLost;
    const Region at = kilevel::RegionOf(w.ki, p->y);
    const villages::Design d = villages::DesignOf(table, p->id, at);
    f.region = d.region;
    f.name = !d.name.empty() ? d.name : !w.gameName.empty() ? w.gameName : economy::VillageName(*p, table);
    f.chapter = campaign::Chapter(w.progress);
    f.regionFree = campaign::Unread(w.places) == 0 && campaign::Liberated(campaign::TallyRegion(w.places, w.ki, at));

    economy::Lot lot;  // the village as the economy sees it, but as it is this moment
    lot.id = p->id;
    lot.phase = f.phase;
    lot.plan = villages::PlanOf(table, p->id, at);
    lot.plan.on = lot.plan.on && w.economyOn;
    if (w.folkKnown) lot.plan.workPermille = morale::BandOf(w.folk.Level()).workPermille;
    lot.forts = economy::FortressesFreed(w.places, w.ki).Of(d.region);
    lot.stockMs = p->stockMs;
    lot.restore = p->restore;
    FillEconomy(&f, lot.stockMs, lot.plan, lot.forts, w.plunder);
    f.food = w.food > 0 ? w.food : 0;
    if (w.folkKnown) FillFolk(&f, w.folk, lot.Seen(), f.food);
    if (w.purseKnown) f.purse = w.purse;

    if (w.threatM >= 0.0f) {
        f.heldNear = 0;
        const float from[3] = {p->x, p->y, p->z};
        for (const territory::Place& q : w.places) {
            if (q.id == p->id || !q.placed || !raids::MongolHeld(q.state)) continue;
            const float to[3] = {q.x, q.y, q.z};
            const float m = FlatM(from, to);
            if (m > w.threatM) continue;
            ++f.heldNear;
            if (f.nearM >= 0 && m >= static_cast<float>(f.nearM)) continue;
            f.nearId = q.id;
            f.nearName = fortressreact::ShortName(q.name);
            f.nearDir = raids::Bearing(from, to);
            f.nearM = static_cast<int>(m);
            f.nearFort = q.fort;
        }
        f.nearMarkable = false;
        for (const Mark& k : w.marks) {
            if (!f.nearId || k.place != f.nearId) continue;
            f.nearMarkable = true;
            f.nearMarked = k.picked;
        }
    }
    f.trialMarkable = false;
    f.party = w.party;
    f.partyMost = w.partyMost;
    return f;
}

// --- The talk that is going on -------------------------------------------------------------------------------

enum class End : uint8_t { None, Left, NeverShown, Walked, Fight, Load, Cutscene, War, HandedOver, Off };
inline const char* EndText(End e) {
    switch (e) {
        case End::None: return "still on";
        case End::Left: return "left";
        case End::NeverShown: return "the page could not open";
        case End::Walked: return "the player is away from them";
        case End::Fight: return "a fight";
        case End::Load: return "a load";
        case End::Cutscene: return "a cutscene, or no play";
        case End::War: return "nobody can talk now (the raid, or the village lost)";
        case End::HandedOver: return "another page took over";
        case End::Off: return "dialogue.txt off";
    }
    return "?";
}

inline constexpr uint64_t kPageGoneMs = 700;      // the page not shown this long: it was left (one slow XR frame is not)
inline constexpr uint64_t kPageComeMs = ingamemenu::kPageAskMs + 1000;  // it never came up
inline constexpr uint64_t kWarMs = 8000;          // the line said in a raid stays this long: raids go on meanwhile

// One talk at a time, from the prompt to the farewell, and the memory of all of them. Three threads meet
// here (the caller locks): the menu's presses an answer, the game's carries the request out and looks at the
// world, the control thread loads and saves the memory. A request is in the queue until the game's thread
// takes it, and it is taken once: a second press, a second image or a load between the two finds nothing.
class Session {
public:
    Session() = default;
    Session(const Session&) = delete;  // the conversation points at the memory here
    Session& operator=(const Session&) = delete;

    bool on() const { return on_; }
    const View& view() const { return talk_.view(); }
    const Facts& facts() const { return talk_.facts(); }
    const Stand& stand() const { return stand_; }
    const std::string& label() const { return label_; }  // of the last request
    uint64_t openedAt() const { return openedAt_; }
    int answers() const { return answers_; }
    uint64_t clockMs() const { return memory_.clockMs; }
    const Memory& memory() const { return memory_; }

    // The play clock, each image: `playing` false in a pause, a menu or a cutscene.
    void Clock(uint64_t tick, bool playing) {
        if (!playing) {
            clock_.Pause();
            return;
        }
        clock_.Image(tick);
        memory_.clockMs += clock_.Take(1);
    }

    // The game's thread. False: a talk is on, or they are not there to talk to.
    bool Begin(const Facts& f, const Stand& s, uint32_t load, uint64_t tick) {
        if (on_ || !load || !talk_.Open(f, &memory_)) return false;
        on_ = true;
        ++talkNo_;
        stand_ = s;
        load_ = load;
        openedAt_ = tick;
        pageAt_ = warAt_ = 0;
        queued_ = false;
        answers_ = 0;
        NoteWar(tick);
        return true;
    }

    // The menu's thread: answer `id` pressed. False: it is greyed, gone, or a request is still out. `said`:
    // the log's line.
    bool Press(const std::string& id, uint64_t tick, std::string* said = nullptr) {
        if (!on_ || !talk_.open()) return false;
        std::string label = id;
        for (const Answer& a : talk_.view().answers) {
            if (a.id == id) label = a.label;
        }
        Request r;
        const Facts before = talk_.facts();
        if (!talk_.Choose(id, &r)) return false;
        ++answers_;
        if (said) *said = AskLine(before, label, r);
        if (r.ask != Ask::None) {
            queued_ = true;
            request_ = r;
            request_.talk = talkNo_;
            label_ = label;
            askedAt_ = tick;
        }
        return true;
    }

    // The game's thread: the request to carry out, once. `load`: the book's now (0: it is not ready).
    bool Take(uint32_t load, Request* out) {
        if (!queued_ || !on_) return false;
        queued_ = false;
        if (!load || load != load_) return false;  // asked in a game that is gone (Watch ends the talk)
        *out = request_;
        return true;
    }
    // What came of it. False: nobody waits for it on the page any more; what was paid is paid. (Its own talk
    // only: one marked on the control thread may come back when the next talk has asked its own first thing.)
    bool Settle(const Request& r, const Result& res) { return on_ && r.talk == talkNo_ && talk_.Resolve(r.seq, res); }

    // The menu's thread, as the page is drawn: the game's thread stands still and the request is still in the
    // queue. Taken back, so it cannot be paid later behind the player's back.
    bool GiveUp(uint64_t tick) {
        if (!on_ || !queued_ || tick < askedAt_ || tick - askedAt_ < kAnswerMs) return false;
        queued_ = false;
        Result r;
        r.why = "the game does not answer: nothing was paid";
        talk_.Resolve(request_.seq, r);
        return true;
    }

    // The game's thread, a few times a second. True: the page changed.
    bool Update(const Facts& f, uint64_t tick) {
        if (!on_) return false;
        const bool changed = talk_.Update(f);
        NoteWar(tick);
        return changed;
    }

    struct Now {
        uint64_t tick = 0;
        bool page = false;      // the Talk page is shown
        uint32_t load = 0;      // the book's, 0 while it is not ready
        bool play = true;       // false: a cutscene, the title
        bool fight = false;
        float distM = 0.0f;     // from the one spoken to
        float leaveM = 1.0e9f;
    };
    // Why it is over now (None: it is not). The caller calls Stop with it, and closes the page unless Left.
    End Watch(const Now& n) {
        if (!on_) return End::None;
        if (n.page) pageAt_ = n.tick ? n.tick : 1;
        if (!n.load || n.load != load_) return End::Load;
        if (!n.play) return End::Cutscene;
        if (!talk_.open()) return End::HandedOver;
        if (!n.page) {
            if (pageAt_ && n.tick >= pageAt_ && n.tick - pageAt_ >= kPageGoneMs) return End::Left;
            if (!pageAt_ && n.tick >= openedAt_ && n.tick - openedAt_ >= kPageComeMs) return End::NeverShown;
        }
        if (n.fight) return End::Fight;
        if (n.distM > n.leaveM) return End::Walked;
        if (warAt_ && n.tick >= warAt_ && n.tick - warAt_ >= kWarMs) return End::War;
        return End::None;
    }

    // It is over. The farewell, when the player left of their own will and there is peace; else "".
    std::string Stop(End e) {
        std::string bye;
        if (on_ && e == End::Left && !warAt_ && talk_.open()) {
            Request none;
            if (talk_.Choose("leave", &none)) bye = talk_.view().text;
        }
        Drop();
        return bye;
    }

    // --- The memory, beside each of the territory book's files (the control thread) ---

    std::string Save() const { return memory_.Save(); }
    // A load's (nullptr: its save has none). A talk that was on is over first, so nothing of the game that is
    // gone is written into the memory of the one that came. False: the text was no memory; nobody is known then.
    bool Load(const std::string* text) {
        Drop();
        clock_.Load();
        memory_ = Memory{};
        return !text || Memory::Load(*text, &memory_);
    }

private:
    void Drop() {
        on_ = queued_ = false;
        talk_ = Conversation{};
        warAt_ = pageAt_ = 0;
    }
    void NoteWar(uint64_t tick) {
        const Node n = talk_.view().node;
        const bool war = n == Node::Raid || n == Node::Lost || n == Node::Shut;
        if (!war) warAt_ = 0;
        else if (!warAt_) warAt_ = tick ? tick : 1;
    }

    Memory memory_;
    Conversation talk_;
    economy::PlayClock clock_;
    bool on_ = false;
    uint32_t talkNo_ = 0;  // this session's talks, for Request::talk
    Stand stand_;
    uint32_t load_ = 0;
    uint64_t openedAt_ = 0;
    uint64_t pageAt_ = 0;  // the page last seen up, 0 not yet
    uint64_t warAt_ = 0;   // since when only "Leave" is left, 0 not so
    bool queued_ = false;
    Request request_;
    std::string label_;
    uint64_t askedAt_ = 0;
    int answers_ = 0;
};

// Why the game's thread must not carry `r` out, with facts read this moment (Refusal, Dialogue.h) and how far
// the player is from them ("": it may).
inline std::string RefusedNow(const Request& r, const Facts& f, float distM, float leaveM) {
    if (distM > leaveM) return "you left them";
    return Refusal(r, f);
}

}  // namespace tsv::dialogue
