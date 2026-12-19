#pragma once

// The quest book: the mod's own mission framework, first step (quests.txt; the research and the
// design in docs/QUEST-ACTS-RESEARCH.md, sections 3 and 5).
//
// The game has no Act variable to set (an Act is a handful of ordinary story tasks), so the mod
// keeps its own: the war phase, worked out from the territory book (Territory.h) and kept in the
// mod's own save (tsushimavr_quests.ini beside the mod's save folder), never in the game's.
// The quests are fed only by the territory book's moves and levels:
//   - a raid warning (freed -> raided) opens a Raid quest, Active; held (raid beaten) is Done,
//     fizzled (or reset by a load) is Expired, lost is Failed;
//   - a place the Mongols dug in (fortress_react.txt's fortify level 1..3) opens a Fortress quest,
//     Offered; an attempt on it (clearing) makes it Active, freeing it Done, giving up Offered.
// The book is derived again from the territory book on every load (Rebuild), so a quest never
// outlives the war's own record. Nothing here asks anything of the game's task graph.
//
// Also here, pure: quests.txt's words, the phase ladder, the ini's text, the compass words for the
// journal, the text-id probe's lock-free set (TextIdSet) and the HUD texts' table (empty until the
// probe's run names the text ids).
//
// Pure: no game or Windows code; selftested by tests/quest_book_selftest.cpp.

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "game/FortressReact.h"
#include "game/Territory.h"

namespace tsv::quests {

namespace tt = tsv::territory;

// --- quests.txt --------------------------------------------------------------------------------

// The file's words, any order, one or more a line, '#' a comment:
//   on          the shipped parts: alert, journal, banner, pin, tales and hide_game_tales (the war
//               phase is always kept)
//   off         nothing (the war phase not kept either); `probe` still works with it
//   alert       the headset banner for quests and the war phase (one voice for raids and
//               fortress_react's banners too)        no_alert: without it
//   journal     the "Tales" view on the war table      no_journal: without it
//   banner      the game's own banner with our text (docs/QUESTS-GAME-UI-RESEARCH.md 1): quest
//               alerts go up through the game's PostMessage as kind 0x09 Alert, the text answered
//               by our own text ids; the headset banner is the fallback       no_banner: without it
//   banner_tale the dev word for the probe run: kind 0x44 MissionStart (the tale banner's look)
//               in place of Alert
//   pin         the guiding wind and the map's tracked mark point at the quest picked on the war
//               table (the game's SetFollowed on the place's destination, the map's own "track");
//               ours is cleared when the quest ends, another is picked, on a load and with
//               no_pin; kept in tsushimavr_quests.ini so a reload clears a saved one   no_pin
//   probe       the dev text-id probe: each text id the game looks up logged once, and the live
//               message, waypoint and map-icon objects counted every 10 s (read only)
//   hud         second step, after the probe: the tracked quest's words in the game's own texts
//               (no text ids known yet: nothing replaced)
//   map         second step, after the probe: raided places marked on the game's map (not built:
//               nothing drawn)
//   tales       the bridge to the game's own tales (TalesBridge.h, docs/TALES-BRIDGE.md), read
//               only: the game's tales counted by kind and state, each move of a main, side,
//               mythic or camp tale logged, the game's followed tale logged, and a camp the player
//               tracks in the game's journal or map picked as our fortress tale  no_tales
//   tales_follow the fortress tale picked on the war table is followed as the game's own tale
//               (SetFollowedMission, as the journal's "track" and the missions' scripts do): its
//               objective line, its journal tick and its guiding wind; let go when the pick moves
//               on (shipped, owner 2026-12-18)   no_tales_follow
//   hide_game_tales  the game's own main, side and mythic tales kept off its journal (display
//               only: the journal's CanShowInJournal answered "no" for them; nothing written, the
//               camps, our tales, stay); with `on` (owner 2026-12-18: "for now yes but we will
//               bring it back")   show_game_tales: the game's journal as the game has it
struct Settings {
    bool on = false;       // the quest book and the war phase
    bool alert = false;
    bool journal = false;
    bool probe = false;
    bool hud = false;
    bool map = false;
    bool banner = false;      // the game's own banner with our text
    bool bannerTale = false;  // kind 0x44 MissionStart in place of 0x09 Alert (dev)
    bool pin = false;         // the guiding wind at the picked quest's place
    bool tales = false;       // the game's tales watched, and the game's track of a camp adopted
    bool talesFollow = false; // our picked fortress tale followed as the game's own
    bool hideGameTales = false;  // the game's main, side and mythic tales kept off its journal
    int unknown = 0;       // words not understood
};

inline Settings Parse(const std::string& text, bool present) {
    Settings s;
    if (!present) return s;
    s.on = true;
    s.alert = true;
    s.journal = true;
    s.banner = true;
    s.pin = true;
    s.tales = true;
    s.hideGameTales = true;
    bool off = false;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        std::istringstream words(line);
        std::string w;
        while (words >> w) {
            for (char& c : w) {
                if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
            }
            if (w == "on") {
                off = false;
            } else if (w == "off") {
                off = true;
            } else if (w == "alert") {
                s.alert = true;
            } else if (w == "no_alert") {
                s.alert = false;
            } else if (w == "journal") {
                s.journal = true;
            } else if (w == "no_journal") {
                s.journal = false;
            } else if (w == "banner") {
                s.banner = true;
            } else if (w == "no_banner") {
                s.banner = false;
            } else if (w == "banner_tale") {
                s.banner = true;
                s.bannerTale = true;
            } else if (w == "pin") {
                s.pin = true;
            } else if (w == "no_pin") {
                s.pin = false;
            } else if (w == "tales") {
                s.tales = true;
            } else if (w == "no_tales") {
                s.tales = false;
            } else if (w == "tales_follow") {
                s.talesFollow = true;
            } else if (w == "no_tales_follow") {
                s.talesFollow = false;
            } else if (w == "hide_game_tales") {
                s.hideGameTales = true;
            } else if (w == "show_game_tales") {
                s.hideGameTales = false;
            } else if (w == "probe") {
                s.probe = true;
            } else if (w == "hud") {
                s.hud = true;
            } else if (w == "map") {
                s.map = true;
            } else {
                ++s.unknown;
            }
        }
    }
    if (off) {
        s.on = s.alert = s.journal = s.hud = s.map = s.banner = s.bannerTale = s.pin = s.tales = s.talesFollow = s.hideGameTales = false;
    }
    return s;
}

inline std::string Describe(const Settings& s) {
    if (!s.on) return s.probe ? "off (the probe only)" : "off";
    std::string out = "on:";
    out += s.alert ? " alert" : " no_alert";
    out += s.journal ? " journal" : " no_journal";
    out += s.banner ? (s.bannerTale ? " banner_tale" : " banner") : " no_banner";
    out += s.pin ? " pin" : " no_pin";
    if (!s.tales) out += " no_tales";
    if (s.talesFollow) out += " tales_follow";
    if (!s.hideGameTales) out += " show_game_tales";
    if (s.probe) out += " probe";
    if (s.hud) out += " hud";
    if (s.map) out += " map";
    return out;
}

// --- The quests --------------------------------------------------------------------------------

enum class Kind : uint8_t { Raid, Fortress };
enum class State : uint8_t { Offered, Active, Done, Failed, Expired };

inline const char* KindName(Kind k) { return k == Kind::Raid ? "raid" : "fortress"; }

inline const char* StateName(State s) {
    switch (s) {
        case State::Offered: return "offered";
        case State::Active:  return "active";
        case State::Done:    return "done";
        case State::Failed:  return "failed";
        case State::Expired: return "expired";
    }
    return "?";
}

inline bool Open(State s) { return s == State::Offered || s == State::Active; }

struct Quest {
    uint64_t key = 0;          // the place's id in the territory book
    Kind kind = Kind::Raid;
    std::string place;         // a short name ("Farmstead", "Komatsu")
    int level = 0;             // a fortress's fortify level (1..3)
    State state = State::Offered;
    uint64_t sinceMs = 0;      // when it took this state (the caller's clock)
    float x = 0, y = 0;        // world cm
    uint32_t serial = 0;       // the order quests were opened in
};

// What changed, for the log and the alert.
struct Event {
    enum class What : uint8_t { Opened, Changed, Ended } what = What::Opened;
    Quest quest;
    State from = State::Offered;
    int fromLevel = 0;
    std::string why;
    bool quiet = false;  // found on a load: logged, no banner
};

inline const char* WhatName(Event::What w) {
    switch (w) {
        case Event::What::Opened: return "opened";
        case Event::What::Changed: return "changed";
        case Event::What::Ended: return "ended";
    }
    return "?";
}

// A place's short name, for banners and the journal.
inline std::string ShortPlace(const tt::Place& p) {
    if (p.name.empty()) {
        char b[32];
        std::snprintf(b, sizeof(b), "place %llu", static_cast<unsigned long long>(p.id));
        return b;
    }
    std::string n = fortressreact::ShortName(p.name);
    return n.size() > 22 ? n.substr(0, 22) : n;
}

// The Mongols hold it (or are being driven out of it).
inline bool MongolHeld(tt::State s) {
    return s == tt::State::Occupied || s == tt::State::Clearing || s == tt::State::Lost;
}

// The log line of an event: "quests: raid Farmstead (0x...) opened: active (raid warned)".
inline std::string Line(const Event& e) {
    char id[24];
    std::snprintf(id, sizeof(id), "0x%016llX", static_cast<unsigned long long>(e.quest.key));
    std::string s = std::string("quests: ") + KindName(e.quest.kind) + " " + e.quest.place + " (" + id + ") " +
                    WhatName(e.what) + ": ";
    if (e.what == Event::What::Opened) {
        s += StateName(e.quest.state);
    } else {
        s += std::string(StateName(e.from)) + " -> " + StateName(e.quest.state);
    }
    if (e.quest.kind == Kind::Fortress) {
        s += ", level " + std::to_string(e.quest.level);
        if (e.what == Event::What::Changed && e.fromLevel != e.quest.level) {
            s += " (was " + std::to_string(e.fromLevel) + ")";
        }
    }
    if (!e.why.empty()) s += " (" + e.why + ")";
    if (e.quiet) s += " [found on a load]";
    return s;
}

// The headset banner of an event; empty: none. Raids and fortress_react already put up their own
// for a raid's warning, its arrival, held and lost, and for a level change, so those are left to
// them (they reach the headset through quests::ShowBanner / ShowAlert, the one voice); the book
// adds the ends nobody else announces.
inline std::string BannerOf(const Event& e) {
    if (e.quiet) return {};
    const Quest& q = e.quest;
    if (q.kind == Kind::Raid) {
        if (e.what == Event::What::Ended && q.state == State::Expired) return "Tale over: the raid on " + q.place + " came to nothing";
        return {};
    }
    if (e.what == Event::What::Ended && q.state == State::Done) return "Tale done: " + q.place + " is free";
    if (e.what == Event::What::Changed && q.state == State::Active && e.from == State::Offered) {
        return "Tale: drive the Mongols out of " + q.place;
    }
    return {};
}

class Book {
public:
    static constexpr size_t kMostEnded = 8;  // ended quests kept for the journal, newest first

    const std::vector<Quest>& All() const { return quests_; }

    // An open quest of `kind` at `key`; nullptr none.
    const Quest* FindOpen(uint64_t key, Kind kind) const {
        for (const Quest& q : quests_) {
            if (q.key == key && q.kind == kind && Open(q.state)) return &q;
        }
        return nullptr;
    }

    int CountOpen() const {
        int n = 0;
        for (const Quest& q : quests_) n += Open(q.state);
        return n;
    }

    // One move of the territory book (its listener's Change, with the place as the book has it
    // now: name and position). The moves with a known meaning first; Sync catches the rest.
    // `quiet`: just after a load (a raid reset by it): logged, no banner.
    std::vector<Event> OnMove(const tt::Change& c, const tt::Place& p, uint64_t nowMs, bool quiet = false) {
        std::vector<Event> out;
        using S = tt::State;
        if (c.from == S::Freed && c.to == S::Raided) {
            if (!FindOpen(c.id, Kind::Raid)) out.push_back(OpenQuest(p, Kind::Raid, State::Active, 0, nowMs, c.why, quiet));
        } else if (c.from == S::Raided && (c.to == S::Freed || c.to == S::Lost)) {
            const State end = c.to == S::Lost ? State::Failed
                                              : (c.why.find("beaten") != std::string::npos ? State::Done : State::Expired);
            if (Quest* q = FindOpenMut(c.id, Kind::Raid)) out.push_back(Move(q, end, q->level, nowMs, c.why, quiet));
        }
        if (Quest* f = FindOpenMut(c.id, Kind::Fortress)) {
            if (c.to == S::Clearing && f->state != State::Active) {
                out.push_back(Move(f, State::Active, f->level, nowMs, c.why, quiet));
            } else if ((c.to == S::Freed || c.to == S::Raided) && c.from != S::Raided) {
                out.push_back(Move(f, State::Done, f->level, nowMs, c.why, quiet));
            } else if (c.from == S::Clearing && c.to == S::Occupied && f->state != State::Offered) {
                out.push_back(Move(f, State::Offered, f->level, nowMs, c.why, quiet));
            }
        }
        Trim();
        return out;
    }

    // The territory book as it is now: opens, levels and ends anything the moves did not tell
    // (fortify levels have no move; a load brings a whole new record). Places' names and
    // positions refreshed. `quiet`: a load's findings (no banners).
    std::vector<Event> Sync(const std::vector<tt::Place>& places, uint64_t nowMs, bool quiet = false) {
        std::vector<Event> out;
        for (const tt::Place& p : places) {
            for (Quest& q : quests_) {
                if (q.key != p.id || !Open(q.state)) continue;
                q.place = ShortPlace(p);
                q.x = p.x;
                q.y = p.y;
            }
            // Raids.
            Quest* raid = FindOpenMut(p.id, Kind::Raid);
            if (p.state == tt::State::Raided) {
                if (!raid) out.push_back(OpenQuest(p, Kind::Raid, State::Active, 0, nowMs, "raided", quiet));
            } else if (raid) {
                const State end = p.state == tt::State::Lost ? State::Failed : State::Expired;
                out.push_back(Move(raid, end, 0, nowMs, std::string("the map has it ") + tt::StateName(p.state), quiet));
            }
            // Fortresses.
            Quest* fort = FindOpenMut(p.id, Kind::Fortress);
            if (MongolHeld(p.state) && p.fort >= 1) {
                const State want = p.state == tt::State::Clearing ? State::Active : State::Offered;
                if (!fort) {
                    out.push_back(OpenQuest(p, Kind::Fortress, want, p.fort, nowMs, "fortified", quiet));
                } else if (fort->level != p.fort || fort->state != want) {
                    out.push_back(Move(fort, want, p.fort, nowMs, fort->level != p.fort ? "its level changed" : "", quiet));
                }
            } else if (fort && !MongolHeld(p.state)) {
                out.push_back(Move(fort, State::Done, fort->level, nowMs, std::string("the map has it ") + tt::StateName(p.state), quiet));
            }
        }
        // Open quests whose place is no longer in the book at all (another slot loaded).
        for (Quest& q : quests_) {
            if (!Open(q.state)) continue;
            bool there = false;
            for (const tt::Place& p : places) there = there || p.id == q.key;
            if (!there) out.push_back(Move(&q, State::Expired, q.level, nowMs, "its place is not in this save", quiet));
        }
        Trim();
        return out;
    }

    // A load: every open quest dropped (silently) and found again from the book; ended ones kept
    // for the journal. Returns the quests found.
    std::vector<Event> Rebuild(const std::vector<tt::Place>& places, uint64_t nowMs) {
        std::vector<Quest> kept;
        for (const Quest& q : quests_) {
            if (!Open(q.state)) kept.push_back(q);
        }
        quests_.swap(kept);
        return Sync(places, nowMs, true);
    }

    // The quest the journal ticks and the HUD would name: the player's pick while it is open,
    // else the nearest active raid, else the nearest open quest; nullptr none. `x`, `y` the
    // player (`known` false: the oldest).
    const Quest* Tracked(uint64_t picked, bool known, float x, float y) const {
        if (picked) {
            for (const Quest& q : quests_) {
                if (Open(q.state) && Id(q) == picked) return &q;
            }
        }
        const Quest* best = nullptr;
        float bestD = 0;
        for (int pass = 0; pass < 2 && !best; ++pass) {
            for (const Quest& q : quests_) {
                if (!Open(q.state)) continue;
                if (pass == 0 && !(q.kind == Kind::Raid && q.state == State::Active)) continue;
                const float d = known ? std::hypot(q.x - x, q.y - y) : static_cast<float>(q.serial);
                if (!best || d < bestD) {
                    best = &q;
                    bestD = d;
                }
            }
        }
        return best;
    }

    // A quest's id for the journal's rows and the ini: its place and kind together.
    static uint64_t Id(const Quest& q) { return q.key ^ (q.kind == Kind::Fortress ? 0x8000000000000000ull : 0); }

private:
    Quest* FindOpenMut(uint64_t key, Kind kind) {
        for (Quest& q : quests_) {
            if (q.key == key && q.kind == kind && Open(q.state)) return &q;
        }
        return nullptr;
    }

    Event OpenQuest(const tt::Place& p, Kind kind, State state, int level, uint64_t nowMs, const std::string& why,
                    bool quiet) {
        Quest q;
        q.key = p.id;
        q.kind = kind;
        q.place = ShortPlace(p);
        q.level = level;
        q.state = state;
        q.sinceMs = nowMs;
        q.x = p.x;
        q.y = p.y;
        q.serial = ++serial_;
        quests_.push_back(q);
        Event e;
        e.what = Event::What::Opened;
        e.quest = q;
        e.from = state;
        e.fromLevel = level;
        e.why = why;
        e.quiet = quiet;
        return e;
    }

    Event Move(Quest* q, State to, int level, uint64_t nowMs, const std::string& why, bool quiet) {
        Event e;
        e.from = q->state;
        e.fromLevel = q->level;
        q->state = to;
        q->level = level;
        q->sinceMs = nowMs;
        e.what = Open(to) ? Event::What::Changed : Event::What::Ended;
        e.quest = *q;
        e.why = why;
        e.quiet = quiet;
        return e;
    }

    // Ended quests beyond kMostEnded dropped, the oldest first.
    void Trim() {
        size_t ended = 0;
        for (const Quest& q : quests_) ended += !Open(q.state);
        while (ended > kMostEnded) {
            size_t oldest = quests_.size();
            for (size_t i = 0; i < quests_.size(); ++i) {
                if (Open(quests_[i].state)) continue;
                if (oldest == quests_.size() || quests_[i].sinceMs < quests_[oldest].sinceMs ||
                    (quests_[i].sinceMs == quests_[oldest].sinceMs && quests_[i].serial < quests_[oldest].serial)) {
                    oldest = i;
                }
            }
            quests_.erase(quests_.begin() + static_cast<std::ptrdiff_t>(oldest));
            --ended;
        }
    }

    std::vector<Quest> quests_;
    uint32_t serial_ = 0;
};

// --- Our Act: the war phase --------------------------------------------------------------------

inline constexpr int kPhases = 4;
// Camps and castles held (freed, or freed and now raided) for the counter-offensive.
inline constexpr int kCounterPlaces = 5;

inline const char* PhaseName(int phase) {
    switch (phase) {
        case 0: return "Landfall";
        case 1: return "Resistance";
        case 2: return "Counter-offensive";
        case 3: return "Turning tide";
    }
    return "?";
}

// What each phase means, for the log and the journal.
inline const char* PhaseText(int phase) {
    switch (phase) {
        case 0: return "the island is overrun";
        case 1: return "a village is free: raids begin";
        case 2: return "the Mongols dig in";
        case 3: return "half the island is held";
    }
    return "?";
}

struct PhaseCount {
    int known = 0;
    int heldVillages = 0;
    int heldOthers = 0;  // camps and castles (and places of no kind)
};

inline PhaseCount CountHeld(const std::vector<tt::Place>& places) {
    PhaseCount c;
    for (const tt::Place& p : places) {
        ++c.known;
        if (p.state != tt::State::Freed && p.state != tt::State::Raided) continue;
        if (p.kind == tt::Kind::Village) {
            ++c.heldVillages;
        } else {
            ++c.heldOthers;
        }
    }
    return c;
}

// The war phase the book shows now (0 Landfall .. 3 Turning tide). A pure function of the
// territory book, so it is the same after any load.
inline int PhaseOf(const std::vector<tt::Place>& places) {
    const PhaseCount c = CountHeld(places);
    if (c.heldVillages < 1) return 0;
    if (c.heldOthers < kCounterPlaces) return 1;
    if ((c.heldVillages + c.heldOthers) * 2 < c.known) return 2;
    return 3;
}

// --- The mod's save: tsushimavr_quests.ini ---------------------------------------------------

inline constexpr const wchar_t* kSaveFile = L"tsushimavr_quests.ini";

struct Saved {
    int phase = 0;        // the phase last worked out
    int reached = 0;      // the highest phase reached (its banner is shown once)
    uint64_t tracked = 0; // the journal's pick (Book::Id), 0 none
    uint64_t pinned = 0;  // the place (territory id) whose destination the mod may have followed
                          // (quests.txt pin): written before the game is asked, cleared once
                          // the game thread let it go; a load clears a saved one. 0 none
};

inline std::string SaveText(const Saved& s) {
    char b[200];
    std::snprintf(b, sizeof(b), "[quests]\nversion=1\nphase=%d\nreached=%d\ntracked=%llu\npinned=%llu\n", s.phase,
                  s.reached, static_cast<unsigned long long>(s.tracked), static_cast<unsigned long long>(s.pinned));
    return b;
}

inline Saved LoadText(const std::string& text, int* bad) {
    Saved s;
    int skipped = 0;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '[' || line[0] == ';' || line[0] == '#') continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) {
            ++skipped;
            continue;
        }
        const std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        try {
            if (k == "version") {
                // read for the future; version 1 now
            } else if (k == "phase") {
                const int p = std::stoi(v);
                s.phase = p < 0 ? 0 : (p >= kPhases ? kPhases - 1 : p);
            } else if (k == "reached") {
                const int p = std::stoi(v);
                s.reached = p < 0 ? 0 : (p >= kPhases ? kPhases - 1 : p);
            } else if (k == "tracked") {
                s.tracked = std::stoull(v);
            } else if (k == "pinned") {
                s.pinned = std::stoull(v);
            } else {
                ++skipped;
            }
        } catch (...) {
            ++skipped;
        }
    }
    if (bad) *bad = skipped;
    return s;
}

// --- The journal: distance and direction -----------------------------------------------------

// "east", "north-east", ... from (x0, y0) to (x1, y1): +x east, +y north (WarTable.h).
inline const char* Compass(float x0, float y0, float x1, float y1) {
    static const char* const kNames[8] = {"E", "NE", "N", "NW", "W", "SW", "S", "SE"};
    const float a = std::atan2(y1 - y0, x1 - x0);
    int i = static_cast<int>(std::floor(a / (3.14159265f / 4.0f) + 0.5f));
    i = ((i % 8) + 8) % 8;
    return kNames[i];
}

// "340 m", "1.2 km" (world cm in).
inline std::string Distance(float cm) {
    const float m = cm / 100.0f;
    char b[32];
    if (m >= 1000.0f) {
        std::snprintf(b, sizeof(b), "%.1f km", m / 1000.0f);
    } else {
        std::snprintf(b, sizeof(b), "%.0f m", m);
    }
    return b;
}

// A journal row: "Raid: Farmstead 340 m NE, active" (at most `most` characters).
inline std::string JournalLabel(const Quest& q, bool known, float x, float y, size_t most = 44) {
    std::string s = q.kind == Kind::Raid ? "Raid: " : "Fort L" + std::to_string(q.level) + ": ";
    s += q.place;
    if (known && Open(q.state)) {
        s += " " + Distance(std::hypot(q.x - x, q.y - y)) + " " + Compass(x, y, q.x, q.y);
    }
    s += std::string(", ") + StateName(q.state);
    if (s.size() > most) s.resize(most);
    return s;
}

// The journal's order: open first (active raids, then active, then offered; nearest first when
// the player is known), then the ended ones, newest first.
inline std::vector<Quest> JournalOrder(const std::vector<Quest>& all, bool known, float x, float y) {
    std::vector<Quest> out = all;
    const auto rank = [](const Quest& q) {
        if (q.kind == Kind::Raid && q.state == State::Active) return 0;
        if (q.state == State::Active) return 1;
        if (q.state == State::Offered) return 2;
        return 3;
    };
    for (size_t i = 1; i < out.size(); ++i) {
        for (size_t j = i; j > 0; --j) {
            const Quest& a = out[j - 1];
            const Quest& b = out[j];
            bool swap = false;
            if (rank(b) != rank(a)) {
                swap = rank(b) < rank(a);
            } else if (rank(b) == 3) {
                swap = b.sinceMs > a.sinceMs;
            } else if (known) {
                swap = std::hypot(b.x - x, b.y - y) < std::hypot(a.x - x, a.y - y);
            } else {
                swap = b.serial < a.serial;
            }
            if (!swap) break;
            std::swap(out[j - 1], out[j]);
        }
    }
    return out;
}

// What the war table's "Tales" view shows (WarTable.h TalesPage; QuestsGame.h JournalNow): the
// journal on (quests.txt journal), the war phase, the quests in the journal's order and the one
// tracked.
struct Journal {
    bool on = false;
    int phase = 0;
    std::vector<Quest> quests;
    uint64_t tracked = 0;  // Book::Id, 0 none
};

// --- The text-id probe (quests.txt probe) ------------------------------------------------------

// Every text id the game looks up, once: a fixed open-addressing table, lock-free (the lookup's
// detour inserts from any thread, the control thread reads). An id goes in with the row the game
// found for it (its text at row + 8), the first time; later lookups only count. 0 and -1 are not
// ids. Full at kMost: the rest are counted, not kept.
class TextIdSet {
public:
    static constexpr size_t kSlots = 4096;  // a power of two
    static constexpr size_t kMost = 2000;   // kept (and logged) at most a session

    // True when `id` went in now (the first time it was seen).
    bool Insert(uint64_t id, uintptr_t row) {
        if (id == 0 || id == ~0ull) return false;
        size_t i = Hash(id) & (kSlots - 1);
        for (size_t n = 0; n < kSlots; ++n, i = (i + 1) & (kSlots - 1)) {
            uint64_t k = keys_[i].load(std::memory_order_acquire);
            if (k == id) return false;
            if (k != 0) continue;
            if (count_.load(std::memory_order_relaxed) >= kMost) {
                full_.fetch_add(1, std::memory_order_relaxed);
                return false;
            }
            uint64_t expected = 0;
            if (keys_[i].compare_exchange_strong(expected, id, std::memory_order_acq_rel)) {
                rows_[i].store(row, std::memory_order_release);
                ready_[i].store(1, std::memory_order_release);
                count_.fetch_add(1, std::memory_order_relaxed);
                return true;
            }
            if (expected == id) return false;  // another thread put the same id in first
        }
        full_.fetch_add(1, std::memory_order_relaxed);
        return false;
    }

    // The ids that went in since the last call (with their rows), for the log. One reader.
    std::vector<std::pair<uint64_t, uintptr_t>> TakeNew(size_t most = kMost) {
        std::vector<std::pair<uint64_t, uintptr_t>> out;
        for (size_t i = 0; i < kSlots && out.size() < most; ++i) {
            if (taken_[i] || ready_[i].load(std::memory_order_acquire) == 0) continue;
            taken_[i] = true;
            out.emplace_back(keys_[i].load(std::memory_order_acquire), rows_[i].load(std::memory_order_acquire));
        }
        return out;
    }

    size_t Count() const { return count_.load(std::memory_order_relaxed); }
    uint64_t Dropped() const { return full_.load(std::memory_order_relaxed); }

private:
    static uint64_t Hash(uint64_t x) {
        x ^= x >> 33;
        x *= 0xFF51AFD7ED558CCDull;
        x ^= x >> 33;
        return x;
    }

    std::atomic<uint64_t> keys_[kSlots] = {};
    std::atomic<uintptr_t> rows_[kSlots] = {};
    std::atomic<uint8_t> ready_[kSlots] = {};
    bool taken_[kSlots] = {};  // the reader's own
    std::atomic<size_t> count_{0};
    std::atomic<uint64_t> full_{0};
};

// The classes the probe counts through the game's class registry every 10 s (docs/QUEST-ACTS-
// RESEARCH.md "The UI pieces": ids from the class-name table).
struct ProbeClass {
    uint32_t id;
    const char* name;
};
inline constexpr ProbeClass kProbeClasses[] = {
    {0x3F, "messages (CUiMessage)"},
    {0x40, "message queues (CUiMessageQueue)"},
    {0x112, "waypoints (CWaypoint)"},
    {0xEE, "waypoint sites (CWaypointSite)"},
    {0x3B, "map icons (CMapIconMarker)"},
};
inline constexpr size_t kProbeClassCount = sizeof(kProbeClasses) / sizeof(kProbeClasses[0]);
inline constexpr size_t kWaypointClass = 2;  // kProbeClasses' CWaypoint

// The game's message kinds (docs/QUESTS-GAME-UI-RESEARCH.md 1: the enum read by the kind name
// parser +0x817360 from the name table +0x17BC2A0, 83 names; the HUD enqueue +0x6E5EF0 refuses a
// kind above 0x52). The probe names the kind of every message the game puts up.
inline constexpr const char* kMessageKinds[] = {
    "SimpleDialog", "GearReceived", "AmmoUnlocked", "CharmSlotUnlocked", "QuestItemReceived", "TalentAwarded",
    "Showstopper", "ExamineItem", "MissionFailWarn", "Alert", "InputPrompt", "InputHint", "InputHintNoHud",
    "InputHintNoHudNoLetterbox", "AlertNudge", "InputChoice", "ReadSignpost", "OmiTraining", "ScreenHighlight",
    "DebuffActivated", "DebuffDeactivated", "Log", "PlayerJoined", "LogError", "LogSuccess", "PlayerMessage", "Loot",
    "LootAmmo", "LootCommon", "LootUncommon", "LootRare", "MagatamaTicker", "MenuTutorial", "MenuTitle",
    "ObjectiveFail", "ObjectiveComplete", "ObjectiveNew", "ObjectiveHide", "TaggedWaypoint", "PolycutInfo",
    "PolycutTitle", "SecondaryGeneric", "GhostToolUnlockReminder", "UnfollowedMissionUpdate", "GearUpgradeAvailable",
    "GearCosmeticAcquired", "GiftNew", "GiftAvailable", "MapUpdated", "CollectibleSetCollected",
    "CollectibleSetAllCollected", "CollectibleSetThresholdReached", "IngredientCollected", "CollectionsChlgkUpdated",
    "Tutorial", "Reminder", "ContextualTip", "RestoreTsushimaProgress", "RestoreTsushimaReward",
    "RestoreTsushimaNewTitle", "WindicatorChanged", "LegendsTierUp", "LegendsGetReward", "LegendsObjectiveSummary",
    "LegendsRewards", "LegendsCurrencyRewards", "LegendsPlayerDisconnected", "LegendsClassUnlockAvailable",
    "MissionStart", "DuelStart", "ActTitle", "HerodestDiscover", "PrefectureDiscover", "StrongholdDiscover",
    "QuaternaryDiscover", "HerodestAdvertise", "HerodestReentry", "QuaternaryReentry", "Standoff",
    "MinigameInstruction", "LegendsTutorial", "TeamfightCurse", "LegendsSecretSkin",
};
inline constexpr int kMessageKindCount = static_cast<int>(sizeof(kMessageKinds) / sizeof(kMessageKinds[0]));

inline const char* MessageKindName(int kind) {
    return kind >= 0 && kind < kMessageKindCount ? kMessageKinds[kind] : "(not a kind)";
}

// A text for the log: control characters shown as spaces, quotes kept, at most `most` bytes.
inline std::string LogText(const std::string& t, size_t most = 120) {
    std::string out;
    for (char c : t) {
        if (out.size() >= most) {
            out += "...";
            break;
        }
        out += (static_cast<unsigned char>(c) < 0x20) ? ' ' : c;
    }
    return out;
}

// --- hud (second step): the tracked quest's words in the game's own texts -------------------------

// One of the game's texts the tracked quest would replace, once the probe's run names its id.
struct HudText {
    uint64_t tbid;
    const char* what;  // "a camp's start banner", ...
};

// Empty until the probe's run (docs/QUEST-ACTS-RESEARCH.md section 5): no text is replaced.
inline const std::vector<HudText>& HudTexts() {
    static const std::vector<HudText> kTexts;
    return kTexts;
}

// The rows {tbid, text} for the tracked quest (nullptr: none, nothing replaced). Each text id at
// most once.
inline std::vector<std::pair<uint64_t, std::string>> HudRows(const Quest* tracked) {
    std::vector<std::pair<uint64_t, std::string>> out;
    if (!tracked) return out;
    for (const HudText& t : HudTexts()) {
        bool seen = false;
        for (const auto& r : out) seen = seen || r.first == t.tbid;
        if (seen) continue;
        out.emplace_back(t.tbid, (tracked->kind == Kind::Raid ? "Defend " : "Free ") + tracked->place);
    }
    return out;
}

// --- banner: the game's own banner with our text (docs/QUESTS-GAME-UI-RESEARCH.md 1, rank 1) ------

// The message kinds the banner uses: 0x09 Alert (the shipped one), 0x44 MissionStart (banner_tale,
// the probe run's: the tale banner's look, which may want a mission in its dictionary).
inline constexpr int kAlertKind = 0x09;
inline constexpr int kMissionStartKind = 0x44;

// Our own text ids: "GENKO" and a slot (0..255), never in the game's packages. The text lookup's
// detour answers them from our slots; the slot of the n-th banner is n % kNativeSlots, so a text
// stays readable for 255 banners after it went up.
inline constexpr uint64_t kNativeTextBase = 0x47454E4B4F000000ull;
inline constexpr size_t kNativeSlots = 256;
inline constexpr size_t kNativeTextBytes = 160;  // a slot's text, NUL included

inline uint64_t NativeTextId(uint32_t serial) { return kNativeTextBase | (serial % kNativeSlots); }
inline bool IsNativeTextId(uint64_t tbid) { return (tbid & ~0xFFull) == kNativeTextBase; }
inline size_t NativeSlotOf(uint64_t tbid) { return static_cast<size_t>(tbid & 0xFF); }

// The game's Alert (kind 9) is one short line in a fixed box: "Town is stronghold (level 3)"
// (28) ran out of it (headset, 2026-12-15 14:44). Our lines stay within kNativeLineMost.
inline constexpr size_t kNativeLineMost = 24;

// How long our banner stays up. The game's Alert has no time of its own: the HUD's queue holds the
// item only weakly (Enqueue +0x6E6000 registers its slot in the item's weak list +0x10 through
// +0x8427A0), so the widget lives exactly as long as someone holds a reference. The game's own
// Alert caller (+0x905BE0) holds one while its condition lasts and drops it (refcount +0x8, the
// release +0x7E0560) when the condition clears. We hold ours for kNativeHoldMs, then drop it.
inline constexpr uint64_t kNativeHoldMs = 6000;
inline bool NativeHoldOver(uint64_t heldAtMs, uint64_t nowMs) { return nowMs - heldAtMs >= kNativeHoldMs; }

// A banner's text for the game's one line: at most `most` bytes (kNativeLineMost; never over the
// slot's kNativeTextBytes - 1), cut at a word, control characters as spaces.
inline std::string NativeClip(const std::string& text, size_t most = kNativeLineMost) {
    std::string out = LogText(text, 4096);
    if (most > kNativeTextBytes - 1) most = kNativeTextBytes - 1;
    if (most < 8) most = 8;
    if (out.size() <= most) return out;
    size_t cut = out.rfind(' ', most - 3);
    if (cut == std::string::npos || cut < most / 2) cut = most - 3;
    out.resize(cut);
    while (!out.empty() && (out.back() == ' ' || out.back() == ',' || out.back() == ':')) out.pop_back();
    return out + "...";
}

// "<label>: <place><suffix>" within kNativeLineMost: the place is shortened (with ".") when the
// whole would not fit, the label and the suffix kept.
inline std::string NativeLabelled(const std::string& label, const std::string& place, const std::string& suffix = "") {
    const std::string head = label + ": ";
    std::string p = LogText(place, 4096);
    const size_t room = head.size() + suffix.size() < kNativeLineMost ? kNativeLineMost - head.size() - suffix.size() : 0;
    if (p.size() > room) {
        p.resize(room > 1 ? room - 1 : 0);
        while (!p.empty() && p.back() == ' ') p.pop_back();
        p += ".";
    }
    return head + p + suffix;
}

// The game's line for a headset alert with no short text of its own: the body's first sentence
// ("Farmstead is held."), else the title.
inline std::string NativeLine(const std::string& title, const std::string& body) {
    if (body.empty()) return NativeClip(title);
    std::string first = body;
    const size_t dot = first.find(". ");
    if (dot != std::string::npos) first.resize(dot);
    while (!first.empty() && (first.back() == '.' || first.back() == ' ')) first.pop_back();
    return NativeClip(first.empty() ? title : first);
}

// The short lines the parts give the game's banner (gender-neutral; QuestBook's own lines are
// BannerOf's), each within kNativeLineMost: "<what>: <place>".
inline std::string NativeRaidWarned(const std::string& place) { return NativeLabelled("Raid", place); }
inline std::string NativeRaidArrived(const std::string& place) { return NativeLabelled("Raiders at", place); }
inline std::string NativeRaidHeld(const std::string& place) { return NativeLabelled("Held", place); }
inline std::string NativeRaidLost(const std::string& place) { return NativeLabelled("Fallen", place); }
// A fortify level (fortress_react): "Fortified: Farmstead (2)", "Stronghold: Town (3)".
inline std::string NativeLevel(const std::string& place, int level) {
    if (level <= 0) return NativeLabelled("Garrison only", place);
    std::string name = fortressreact::LevelName(level);
    if (!name.empty()) name[0] = static_cast<char>(name[0] - ('a' <= name[0] && name[0] <= 'z' ? 32 : 0));
    return NativeLabelled(name, place, " (" + std::to_string(level) + ")");
}

// The game's banner for the book's own events (BannerOf's, the headset keeps those): short.
inline std::string NativeBannerOf(const Event& e) {
    if (e.quiet) return {};
    const Quest& q = e.quest;
    if (q.kind == Kind::Raid) {
        if (e.what == Event::What::Ended && q.state == State::Expired) return NativeLabelled("Raid over", q.place);
        return {};
    }
    if (e.what == Event::What::Ended && q.state == State::Done) return NativeLabelled("Freed", q.place);
    if (e.what == Event::What::Changed && q.state == State::Active && e.from == State::Offered) {
        return NativeLabelled("Liberate", q.place);
    }
    return {};
}

// The banners waiting for the game's thread: the same text again within kSameMs is dropped, at
// most one goes up every kGapMs, and one that waited kStaleMs (a menu, a load) goes to the
// headset instead. Not thread-safe: the caller locks.
struct NativeItem {
    std::string text;      // the game's line
    int kind = kAlertKind;
    uint64_t atMs = 0;     // queued
    // The headset fallback.
    bool alert = false;    // ShowAlert (title, body) or ShowBanner (body)
    std::string title, body;
    uint64_t ms = 0;
    float yawDeg = 0, pitchDeg = 0;
};

class NativeQueue {
public:
    static constexpr uint64_t kSameMs = 2000;
    static constexpr uint64_t kGapMs = 2000;
    static constexpr uint64_t kStaleMs = 15000;
    static constexpr size_t kMost = 8;

    // False: dropped (the same text within kSameMs, or kMost waiting).
    bool Push(const NativeItem& item) {
        for (const NativeItem& q : items_) {
            if (q.text == item.text) return false;
        }
        if (item.text == lastText_ && item.atMs - lastAtMs_ < kSameMs) return false;
        if (items_.size() >= kMost) return false;
        lastText_ = item.text;
        lastAtMs_ = item.atMs;
        items_.push_back(item);
        return true;
    }

    // The next one due now (and not stale), taken; false none.
    bool TakeDue(uint64_t nowMs, NativeItem* out) {
        if (items_.empty() || (posted_ && nowMs - lastPostMs_ < kGapMs)) return false;
        if (nowMs - items_.front().atMs >= kStaleMs) return false;  // TakeStale's
        *out = items_.front();
        items_.erase(items_.begin());
        posted_ = true;
        lastPostMs_ = nowMs;
        return true;
    }

    // The ones that waited kStaleMs, taken (for the headset).
    std::vector<NativeItem> TakeStale(uint64_t nowMs) {
        std::vector<NativeItem> out;
        while (!items_.empty() && nowMs - items_.front().atMs >= kStaleMs) {
            out.push_back(items_.front());
            items_.erase(items_.begin());
        }
        return out;
    }

    size_t Size() const { return items_.size(); }

private:
    std::vector<NativeItem> items_;
    std::string lastText_;
    uint64_t lastAtMs_ = 0;
    bool posted_ = false;
    uint64_t lastPostMs_ = 0;
};

// --- pin: the guiding wind at the picked quest (docs/QUESTS-GAME-UI-RESEARCH.md 3a, rank 2) ---------

// The place to pin: the war table's pick while it is an open quest (never an automatic one: the
// wind is the player's, so only a quest the player picked takes it); 0 none.
inline uint64_t PinTarget(const Settings& s, const Book& book, uint64_t picked) {
    if (!s.on || !s.pin || !picked) return 0;
    for (const Quest& q : book.All()) {
        if (Open(q.state) && Book::Id(q) == picked) return q.key;
    }
    return 0;
}

// The control thread's side. `pinned` is the ini's record (Saved::pinned): written before the
// game's thread is asked to follow a place, so a crash or a save in between leaves a record a
// load can clear; cleared when the game's thread let it go. A place the game already followed
// (the player's own track) is never ours: never recorded, never unfollowed.
struct PinOrder {
    uint64_t want = 0;    // the place the game's thread should follow, 0 none
    uint64_t record = 0;  // the place the game's thread should unfollow if it finds it followed
    bool wrote = false;   // `pinned` changed: write the ini
};

class PinControl {
public:
    PinOrder Step(uint64_t target, uint64_t* pinned) {
        if (target != notOurs_) notOurs_ = 0;
        PinOrder o;
        if (*pinned && *pinned != target) {
            // An earlier one first: it is let go before another is followed.
            o.record = *pinned;
            return o;
        }
        if (target && target != notOurs_ && *pinned != target) {
            *pinned = target;
            o.wrote = true;
        }
        o.want = target;
        o.record = *pinned;
        return o;
    }
    // The game's thread let `id` go (unfollowed, or not followed to begin with, or gone).
    bool Released(uint64_t id, uint64_t* pinned) {
        if (*pinned != id || !id) return false;
        *pinned = 0;
        return true;
    }
    // `id` was followed already (the player's own track), or the player took the wind from it:
    // left alone until the target changes.
    bool NotOurs(uint64_t id, uint64_t* pinned) {
        notOurs_ = id;
        return Released(id, pinned);
    }

private:
    uint64_t notOurs_ = 0;
};

// The game thread's next step, from what it holds now (`cur`: the place it followed or found
// followed, 0 none) and the order.
enum class PinStep : uint8_t {
    Nothing,  // as wanted (the caller checks every 10 s that it still holds)
    Release,  // let `cur` go (unfollow it if ours and still followed)
    Sweep,    // a record from before (a load, a crash): unfollow it if followed
    Follow,   // follow `want` (or adopt it when it is the record and already followed)
};

inline const char* PinStepName(PinStep s) {
    switch (s) {
        case PinStep::Nothing: return "nothing";
        case PinStep::Release: return "release";
        case PinStep::Sweep:   return "sweep";
        case PinStep::Follow:  return "follow";
    }
    return "?";
}

inline PinStep PlanPin(uint64_t cur, const PinOrder& o) {
    if (cur && cur != o.want) return PinStep::Release;
    if (!cur && o.record && o.record != o.want) return PinStep::Sweep;
    if (o.want && cur != o.want) return PinStep::Follow;
    return PinStep::Nothing;
}

// What Follow does with the place as found: followed now (the destination's own follow byte
// +0x220, or its waypoint's +0x244 when the player tracked it on the map), and whether it is the
// record (followed by us before a load).
enum class PinFollow : uint8_t { Follow, Adopt, NotOurs };
inline PinFollow OnFollow(bool followedNow, bool isRecord) {
    if (!followedNow) return PinFollow::Follow;
    return isRecord ? PinFollow::Adopt : PinFollow::NotOurs;
}

// The pin's target, a CHeroDestination (crash 2026-12-16 08:48:11, +0x6E70A3 from the
// destination's update +0x968C90). The pin used to call the WAYPOINT's setter +0x96E760 on the
// destination: that setter writes the waypoint's follow byte +0x244 and its refresh's bytes +0x245
// and +0x248, which in a destination are the high half of its banner reference (+0x240, a
// counted pointer the update hands to +0x6E70A0 when not null) and the low byte of its discovery
// field (+0x248). The banner pointer became 0x0000010100000000 and the next update near the place
// read through it. A destination is followed through its OWN setter +0x9665A0 (its vtable's
// slot +0x108, +0x962D20, ends in a jmp there): the byte +0x220, the followed list, and then the
// waypoint's setter on its own waypoint (+0x228). The layout, by the destination's constructor
// +0x960140 (vtable +0x121CC10) and the waypoint's +0x969520 (vtable +0x121D190):
inline constexpr uintptr_t kPinDestFollowByte = 0x220;   // the destination's follow byte
inline constexpr uintptr_t kPinDestWaypoint = 0x228;     // its waypoint (a CWaypoint-like object)
inline constexpr uintptr_t kPinDestBannerRef = 0x240;    // its banner's counted pointer (8 bytes)
inline constexpr uintptr_t kPinDestDiscovery = 0x248;    // its discovery field (4 bytes)
inline constexpr uintptr_t kPinWaypointFollowByte = 0x244;  // the waypoint's follow byte

// True when the byte at `at` lies inside none of the destination's fields the pin must never
// write (the banner pointer, the discovery field, the waypoint pointer).
inline constexpr bool PinByteClearOfDestFields(uintptr_t at) {
    return !(at >= kPinDestBannerRef && at < kPinDestBannerRef + 8) &&
           !(at >= kPinDestDiscovery && at < kPinDestDiscovery + 4) &&
           !(at >= kPinDestWaypoint && at < kPinDestWaypoint + 8);
}
static_assert(PinByteClearOfDestFields(kPinDestFollowByte), "the pin's follow byte overlaps a destination field");

// May the pin call the destination's setter on this object? Read on the game's thread just before
// each call: the object's vtable (`vtable`, 0 unread) against the destination's (`wantVtable`),
// its setter slot +0x108 (`slot`) against +0x962D20 (`wantSlot`), and its follow byte (`followByte`,
// -1 unread): a follow byte is 0 or 1 and anything else is not a destination's layout.
enum class PinGuard : uint8_t { Ok, NotDestination, SetterMoved, ByteUnread, ByteNotBool };
inline PinGuard GuardPinTarget(uintptr_t vtable, uintptr_t wantVtable, uintptr_t slot, uintptr_t wantSlot,
                               int followByte) {
    if (!vtable || vtable != wantVtable) return PinGuard::NotDestination;
    if (slot != wantSlot) return PinGuard::SetterMoved;
    if (followByte < 0) return PinGuard::ByteUnread;
    if (followByte > 1) return PinGuard::ByteNotBool;
    return PinGuard::Ok;
}
inline const char* PinGuardName(PinGuard g) {
    switch (g) {
        case PinGuard::Ok:             return "a destination";
        case PinGuard::NotDestination: return "not a CHeroDestination (another vtable)";
        case PinGuard::SetterMoved:    return "its setter slot is not the destination's";
        case PinGuard::ByteUnread:     return "its follow byte did not read";
        case PinGuard::ByteNotBool:    return "its follow byte is neither 0 nor 1";
    }
    return "?";
}

}  // namespace tsv::quests
