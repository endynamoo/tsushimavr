#pragma once

// The war table's page in the in-game VR menu (Big Crunch 0.2d, docs/WAR-TABLE.md): the MVP
// panel, before the physical table in the hub. Two views on one page (InGameMenu.h AddPage):
//   - the map: the places by phase (docs/MACRO-LOOP.md 2.1: the Mongols' held and dug in, yours
//     freed, restored and thriving), the upgrades, the class worn, the freed place most at risk of
//     a raid (its threat, Raids.h ThreatOf), the places under threat, retaken and dug in,
//     and a little top-down map of every known place coloured by its state (north up, east
//     right, the player a white ring), its legend the last line; rows Loadouts, Mark (a zone
//     here) (with fortress_react.txt `dev`: a "Test:" line and two test rows, Fortify and Win,
//     before them).
//   - the loadouts: the four classes (locked ones greyed with what unlocks them, the worn one
//     ticked; picking it again takes it off) and Back (to the map).
//   - the tales (quests.txt journal, QuestBook.h): the war phase, then the quests as rows (open
//     ones first, nearest first, with distance and direction; ended ones greyed), the tracked one
//     ticked (picking it tracks it), then Mark and Back. With the journal on, the map view's two
//     rows are Tales and Loadouts (Mark moves to the tales).
// Its page is "War" (InGameMenu.h kPageWar): one word a button (OneWord), the tales' and the
// loadouts' own names apart.
// Pure: tested by war_table_selftest. Lines on the map view stay left of the map's box and
// short (about 48 characters at the panel's scale 2).

#include <cstdio>
#include <string>
#include <vector>

#include "game/FortressReact.h"
#include "game/InGameMenu.h"
#include "game/QuestBook.h"
#include "game/Raids.h"
#include "game/Territory.h"
#include "game/WarUpgrades.h"

namespace tsv::war {

namespace im = tsv::ingamemenu;

enum class View { Map, Loadouts, Tales };

// Where the player is (world cm) and looks (radians, 0 is +x, toward +y positive), if known.
struct You {
    bool known = false;
    float x = 0, y = 0;
    bool facing = false;
    float yaw = 0;
};

// A line another package puts on the map view (WarTableGame.h AddMapLines), with its picture
// (game/MenuArt.h; "" the one its first words give).
struct MapLine {
    std::string text;
    std::string icon;
};

struct TableIn {
    std::vector<tt::Place> places;
    int raidsHeld = 0;
    Class worn = Class::None;
    Switch sw;
    uint64_t nowMs = 0;  // the book's clock (Place::changedMs), for "raided N min"
    You you;             // the "you are here" ring
    bool fortDev = false;  // fortress_react.txt `dev`: the nearest place's line and two test rows
    quests::Journal journal;  // quests.txt journal: the tales (QuestsGame.h JournalNow)
    // Rows the other packages add to the map view (WarTableGame.h AddMapRows: the economy's Collect,
    // WP4), before Loadouts.
    std::vector<im::PageRow> extraRows;
    // And their lines, first under the title: the campaign's chapter, then what the village near you has
    // waiting, then how its people are (kExtraLines at most).
    std::vector<MapLine> extraLines;
};

// The map view's lines: kMapLines, so its two rows sit under the map's box. The last is the
// map's legend (kLegend).
inline constexpr size_t kMapLines = 9;
// With lines of other packages the page is one longer (all the panel draws, InGameMenu.h kMaxLines), and
// with all three of them the Loadout line gives its place (its own page says what is worn), so the places
// under threat keep theirs.
inline constexpr size_t kMapLinesMost = im::kMaxLines;
inline constexpr size_t kExtraLines = 3;
// The rows that fit under either (tight, two columns: InGameMenu.h RowsLayout).
inline constexpr size_t kMapRows = 4;
inline constexpr const char* kLegend = "N up  big=town  white=you  green=free  red=held";

// The dots. The game's world is x, y the ground and z the height (Territory.h's places come
// from the locations' pos[0..2]: the Komoda shore is at z -453, sea level). From the game's own
// places (docs/WAR-TABLE.md "Which way is north"): +y is north and +x is east, so the map puts
// +y up and +x right, the same scale both ways, fitted round every place and the player.
// Every place known; settlements big; the player last (`you`).
inline std::vector<im::MapDot> Dots(const std::vector<tt::Place>& places, const You& you = {}) {
    std::vector<im::MapDot> out;
    if (places.empty() && !you.known) return out;
    float x0 = 0, x1 = 0, y0 = 0, y1 = 0;
    bool first = true;
    const auto grow = [&](float x, float y) {
        if (first) {
            x0 = x1 = x;
            y0 = y1 = y;
            first = false;
            return;
        }
        x0 = x < x0 ? x : x0;
        x1 = x > x1 ? x : x1;
        y0 = y < y0 ? y : y0;
        y1 = y > y1 ? y : y1;
    };
    for (const tt::Place& p : places) grow(p.x, p.y);
    if (you.known) grow(you.x, you.y);
    float span = x1 - x0 > y1 - y0 ? x1 - x0 : y1 - y0;
    if (!(span > 1.0f)) span = 1.0f;
    const float cx = (x0 + x1) * 0.5f, cy = (y0 + y1) * 0.5f;
    const auto at = [&](float x, float y, im::MapDot* d) {
        d->u = 0.5f + (x - cx) / span;  // east right
        d->v = 0.5f - (y - cy) / span;  // north up (v grows down the panel)
    };
    for (const tt::Place& p : places) {
        im::MapDot d;
        at(p.x, p.y, &d);
        d.kind = static_cast<int>(p.state);
        d.big = Settlement(p.kind);
        out.push_back(d);
    }
    if (you.known) {
        im::MapDot d;
        at(you.x, you.y, &d);
        d.you = true;
        d.facing = you.facing;
        d.yaw = you.yaw;  // the map keeps the world's axes (+x right, +y up), so the angle too
        out.push_back(d);
    }
    return out;
}

inline std::string PlaceName(const tt::Place& p) {
    if (!p.name.empty()) return p.name.size() > 24 ? p.name.substr(0, 24) : p.name;
    char b[32];
    std::snprintf(b, sizeof(b), "place %llu", static_cast<unsigned long long>(p.id));
    return b;
}

// A place's phase for its line: "Under threat 3 min", "Dug in 2", "Thriving" (the minutes since
// the move for the phases a move starts: under threat, retaken, contested).
inline std::string PhaseLabel(const tt::Place& p, uint64_t nowMs) {
    const tt::Phase ph = tt::PhaseOf(p);
    std::string s = tt::PhaseName(ph);
    const bool timed = ph == tt::Phase::UnderThreat || ph == tt::Phase::Retaken || ph == tt::Phase::Contested;
    if (timed && p.changedMs && nowMs >= p.changedMs && nowMs - p.changedMs < 24ull * 3600 * 1000) {
        s += " " + std::to_string((nowMs - p.changedMs) / 60000) + " min";
    }
    return s;
}

// The two phase lines: "Mongols: held 40, dug in 5 (2/2/1)", "Yours: freed 3, restored 1, thriving 0".
inline std::string MongolLine(const tt::PhaseCount& c) {
    char b[96];
    std::snprintf(b, sizeof(b), "Mongols: held %d, dug in %d (%d/%d/%d)", c.Of(tt::Phase::Held) + c.Of(tt::Phase::Retaken),
                  c.DugIn(), c.Of(tt::Phase::DugIn1), c.Of(tt::Phase::DugIn2), c.Of(tt::Phase::DugIn3));
    return b;
}
inline std::string YoursLine(const tt::PhaseCount& c) {
    char b[96];
    std::snprintf(b, sizeof(b), "Yours: freed %d, restored %d, thriving %d", c.Of(tt::Phase::Freed),
                  c.Of(tt::Phase::Restored), c.Of(tt::Phase::Thriving));
    return b;
}

// The freed place a raid would pick now (Raids.h: the highest threat), for the map's risk line:
// "Raid risk: Farmstead (threat 6)", "Raid risk: none, their lands are clear". Empty: nothing freed.
inline std::string RiskLine(const std::vector<tt::Place>& places, uint64_t nowMs, float threatM = 1500.0f) {
    const tt::Place* best = nullptr;
    float bestT = 0.0f;
    bool any = false;
    for (const tt::Place& p : places) {
        if (p.state != tt::State::Freed) continue;
        any = true;
        const float t = raids::ThreatOf(p, places, threatM, nowMs).total;
        if (t > bestT) {
            bestT = t;
            best = &p;
        }
    }
    if (!any) return {};
    if (!best) return "Raid risk: none, their lands are clear";
    char b[96];
    std::snprintf(b, sizeof(b), "Raid risk: %s (threat %.0f)", fortressreact::ShortName(best->name).substr(0, 20).c_str(),
                  bestT);
    return b;
}

// fortress_react.txt `dev`: the book's place nearest the player, for the two test rows.
inline std::string TestLine(const TableIn& in) {
    if (!in.you.known) return "Test: where you are is not known yet";
    float d = 0;
    const int i = fortressreact::NearestPlace(in.places, in.you.x, in.you.y, &d);
    if (i < 0) return "Test: no place in the book yet";
    const tt::Place& p = in.places[static_cast<size_t>(i)];
    char b[96];
    std::snprintf(b, sizeof(b), "Test: %s %.0f m L%d", PlaceName(p).substr(0, 20).c_str(), d, p.fort);
    return b;
}

// The map view's row to the tales: "Tales (2 open)".
inline std::string TalesRowLabel(const quests::Journal& j) {
    int open = 0;
    for (const quests::Quest& q : j.quests) open += quests::Open(q.state);
    return open ? "Tales (" + std::to_string(open) + " open)" : std::string("Tales");
}

inline im::PageContent MapPage(const TableIn& in) {
    im::PageContent page;
    page.title = "War table";
    const Tally t = Count(in.places);
    char b[160];
    // The phases (MACRO-LOOP.md 2.1): the Mongols' places, then yours.
    const tt::PhaseCount phases = tt::CountPhases(in.places);
    // A picture on each line (docs/VR-MENU-QUALITY.md; game/MenuArt.h): the line just added.
    const auto icon = [&](const char* name) { im::SetLineIcon(&page, page.lines.size() - 1, name); };
    const size_t most = in.extraLines.empty() ? kMapLines : kMapLinesMost;
    for (size_t i = 0; i < in.extraLines.size() && i < kExtraLines; ++i) {
        page.lines.push_back(in.extraLines[i].text);
        icon(in.extraLines[i].icon.c_str());
    }
    page.lines.push_back(MongolLine(phases));
    icon("war");
    page.lines.push_back(YoursLine(phases));
    icon("win");
    if (in.fortDev) page.lines.push_back(TestLine(in));
    const Upgrades u = UpgradesFor(t, in.raidsHeld);
    if (!in.sw.upgrades) {
        page.lines.push_back("Upgrades: off (wartable.txt no_upgrades)");
    } else {
        std::snprintf(b, sizeof(b), "Upgrades +%d: dmg x%.2f hp x%.2f Res x%.2f", u.points, u.damageTaken, u.maxHealth,
                      u.resolveGain);
        page.lines.push_back(b);
    }
    icon("fortify");
    if (in.extraLines.size() < kExtraLines) {
        page.lines.push_back(std::string("Loadout: ") + ClassTitle(in.worn) + (in.sw.buffs ? "" : " (no_buffs)"));
        icon("loadouts");
    }
    if (t.known == 0) {
        page.lines.push_back("No places known yet: freeing camps");
        icon("map");
        page.lines.push_back("and villages fills the map.");
    }
    const std::string risk = RiskLine(in.places, in.nowMs);
    if (!risk.empty()) {
        page.lines.push_back(risk);
        icon("mark");
    }
    // The places that need the player first: under threat (a raid), then retaken, then the most
    // dug in, then villages held. Each with its phase.
    const auto add = [&](tt::State s, bool settlementsOnly, int minFort, int maxFort = 99) {
        for (const tt::Place& p : in.places) {
            if (page.lines.size() >= most - 1) return;
            if (p.state != s || (settlementsOnly && !Settlement(p.kind)) || p.fort < minFort || p.fort > maxFort) {
                continue;
            }
            page.lines.push_back((s == tt::State::Raided ? "! " : "  ") + PlaceName(p) + ": " + PhaseLabel(p, in.nowMs));
            // Under threat a red flag, held by the Mongols their banners, freed the win's.
            icon(s == tt::State::Raided ? "mark" : s == tt::State::Freed ? "win" : s == tt::State::Clearing ? "spar" : "war");
        }
    };
    add(tt::State::Raided, false, 0);
    add(tt::State::Lost, true, 0);
    // fortress_react.txt's levels, the highest first (an attempt under way with them).
    for (int level = 3; level >= 1; --level) {
        add(tt::State::Clearing, false, level, level);
        add(tt::State::Occupied, false, level, level);
    }
    add(tt::State::Freed, true, 0);
    while (page.lines.size() < most - 1) page.lines.push_back("");
    page.lines.push_back(kLegend);
    icon("map");
    // fortress_react.txt `dev`: its two test rows first. Two rows fit under the map's lines at full
    // size; with the test rows there are four, laid out tight in two columns (InGameMenu.h
    // RowsLayout), so Tales and Loadouts stay in reach.
    if (in.fortDev) {
        page.rows.push_back({"fort:level", "Fortify", true, false, false});  // the nearest place's level +1
        page.rows.push_back({"fort:won", "Win", true, false, false});          // the nearest place won
    }
    // quests.txt journal: the tales first (Mark is on the tales' view then).
    if (in.journal.on) page.rows.push_back({"view:tales", TalesRowLabel(in.journal), true, false, false});
    for (const im::PageRow& r : in.extraRows) page.rows.push_back(r);  // the other packages' (AddMapRows)
    page.rows.push_back({"view:loadouts", "Loadouts", true, false, false});
    // zones.txt (SpawnZones.h): a zone where the onryō stands, as Ctrl+F7.
    if (!in.journal.on) page.rows.push_back({"zone:mark", "Mark", true, false, false});  // a zone here
    // More rows than fit (the two test rows with Collect, and Feed while the onryō is at a village) would
    // leave the last off the page, and that is a player's: the test rows give way, Fortify first.
    while (page.rows.size() > kMapRows && page.rows.front().id.rfind("fort:", 0) == 0) page.rows.erase(page.rows.begin());
    page.dots = Dots(in.places, in.you);
    if (page.dots.empty()) page.dots.push_back({0.5f, 0.5f, 0, false});  // the empty box still drawn
    return page;
}

// A row's label at scale 3 past its tick box: about 44 characters.
inline constexpr size_t kMostRowChars = 44;

inline std::string RowId(Class c) { return std::string("class:") + ClassName(c); }

inline im::PageContent LoadoutPage(const TableIn& in) {
    im::PageContent page;
    page.title = "War table: loadouts";
    const Tally t = Count(in.places);
    char b[160];
    std::snprintf(b, sizeof(b), "Worn: %s. Villages freed: %d. Pick again to take off.", ClassTitle(in.worn),
                  t.everFreed);
    page.lines.push_back(b);
    for (int i = 0; i < kClasses; ++i) {
        const Class c = static_cast<Class>(i);
        const bool open = Unlocked(c, t.everFreed, in.sw.unlockAll);
        std::string label = ClassTitle(c);
        if (open) {
            label += ": ";
            label += ProfileOf(c).brief;
        } else {
            label += ": free " + std::to_string(UnlockAt(c)) + " villages";
        }
        if (label.size() > kMostRowChars) label.resize(kMostRowChars);
        const bool worn = in.worn == c;
        page.rows.push_back({RowId(c), label, open, true, worn, worn && open, worn && open ? "Worn" : ""});
    }
    page.rows.push_back({"view:map", "Back", true, false, false});  // to the map
    return page;
}

// The tales' view: quests as rows at most (with one line above them, five rows fit: the quests,
// Mark and Back).
inline constexpr size_t kTaleRows = 3;

inline std::string TaleRowId(const quests::Quest& q) {
    return "tale:" + std::to_string(quests::Book::Id(q));
}

// The tracked tale's row: ticked, drawn chosen (InGameMenuPanel.h: a gold bar, a brush check, a
// warmer red) with this tag at its right (the owner, 2026-12-16: "I didn't see a real good visual
// feedback that a Tale was selected").
inline constexpr const char* kTrackedTag = "Tracked";

inline im::PageContent TalesPage(const TableIn& in) {
    im::PageContent page;
    page.title = "War table: tales";
    const quests::Journal& j = in.journal;
    int open = 0;
    const quests::Quest* tracked = nullptr;
    for (const quests::Quest& q : j.quests) {
        open += quests::Open(q.state);
        if (quests::Open(q.state) && j.tracked && quests::Book::Id(q) == j.tracked) tracked = &q;
    }
    const std::string more = " +" + std::to_string(j.quests.size() > kTaleRows ? j.quests.size() - kTaleRows : 0) + " more.";
    const std::string pick = tracked ? " Tracking: " + tracked->place.substr(0, 20) + "." : std::string(" Pick one to track.");
    char b[192];
    std::snprintf(b, sizeof(b), "War phase %d: %s. %d open.%s", j.phase, quests::PhaseName(j.phase), open,
                  j.quests.size() > kTaleRows ? more.c_str() : pick.c_str());
    page.lines.push_back(b);
    if (j.quests.empty()) page.lines.push_back("No tales yet: raids and dug-in camps come here.");
    for (size_t i = 0; i < j.quests.size() && i < kTaleRows; ++i) {
        const quests::Quest& q = j.quests[i];
        const bool open = quests::Open(q.state);
        const bool picked = open && quests::Book::Id(q) == j.tracked;
        page.rows.push_back({TaleRowId(q), quests::JournalLabel(q, in.you.known, in.you.x, in.you.y, kMostRowChars),
                             open, true, picked, picked, picked ? kTrackedTag : ""});
    }
    page.rows.push_back({"zone:mark", "Mark", true, false, false});  // a zone here
    page.rows.push_back({"view:map", "Back", true, false, false});    // to the map
    return page;
}

// What a row asks.
struct RowAsk {
    enum class What { Nothing, ShowMap, ShowLoadouts, ShowTales, Track, Wear, MarkZone, FortLevel, FortWon } what =
        What::Nothing;
    Class cls = Class::None;
    uint64_t tale = 0;  // Track: the quest (quests::Book::Id)
};

inline RowAsk AskOf(const std::string& id) {
    RowAsk a;
    if (id == "view:map") a.what = RowAsk::What::ShowMap;
    if (id == "view:loadouts") a.what = RowAsk::What::ShowLoadouts;
    if (id == "view:tales") a.what = RowAsk::What::ShowTales;
    if (id.rfind("tale:", 0) == 0 && id.size() > 5) {
        try {
            a.tale = std::stoull(id.substr(5));
            a.what = RowAsk::What::Track;
        } catch (...) {
        }
    }
    if (id == "zone:mark") a.what = RowAsk::What::MarkZone;
    if (id == "fort:level") a.what = RowAsk::What::FortLevel;
    if (id == "fort:won") a.what = RowAsk::What::FortWon;
    if (id.rfind("class:", 0) == 0 && ClassFromName(id.substr(6), &a.cls) && a.cls != Class::None) {
        a.what = RowAsk::What::Wear;
    }
    return a;
}

// Picking a class: worn now -> taken off; locked -> refused (false).
inline bool Pick(Class asked, Class worn, int everFreed, bool unlockAll, Class* out) {
    if (!Unlocked(asked, everFreed, unlockAll)) return false;
    *out = asked == worn ? Class::None : asked;
    return true;
}

}  // namespace tsv::war
