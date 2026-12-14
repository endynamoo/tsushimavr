#pragma once

// The war table's page in the in-game VR menu (Big Crunch 0.2d, docs/WAR-TABLE.md): the MVP
// panel, before the physical table in the hub. Two views on one page (InGameMenu.h AddPage):
//   - the map: the counts, the upgrades, the class worn, the places under raid, lost and held,
//     and a little top-down map of every known place coloured by its state; one row, Loadouts.
//   - the loadouts: the four classes (locked ones greyed with what unlocks them, the worn one
//     ticked; picking it again takes it off) and a row back to the map.
// Pure: tested by war_table_selftest. Lines on the map view stay left of the map's box and
// short (about 48 characters at the panel's scale 2).

#include <cstdio>
#include <string>
#include <vector>

#include "game/FortressReact.h"
#include "game/InGameMenu.h"
#include "game/Territory.h"
#include "game/WarUpgrades.h"

namespace tsv::war {

namespace im = tsv::ingamemenu;

enum class View { Map, Loadouts };

struct TableIn {
    std::vector<tt::Place> places;
    int raidsHeld = 0;
    Class worn = Class::None;
    Switch sw;
    uint64_t nowMs = 0;  // the book's clock (Place::changedMs), for "raided N min"
};

// The map view's lines: kMapLines, so its two rows sit under the map's box.
inline constexpr size_t kMapLines = 9;

// The dots: the places' x and z (assumed the ground plane, y up), fitted into the box with the
// same scale both ways, north (-z, assumed) up. Every place known; settlements big.
inline std::vector<im::MapDot> Dots(const std::vector<tt::Place>& places) {
    std::vector<im::MapDot> out;
    if (places.empty()) return out;
    float x0 = places[0].x, x1 = x0, z0 = places[0].z, z1 = z0;
    for (const tt::Place& p : places) {
        x0 = p.x < x0 ? p.x : x0;
        x1 = p.x > x1 ? p.x : x1;
        z0 = p.z < z0 ? p.z : z0;
        z1 = p.z > z1 ? p.z : z1;
    }
    float span = x1 - x0 > z1 - z0 ? x1 - x0 : z1 - z0;
    if (!(span > 1.0f)) span = 1.0f;
    const float cx = (x0 + x1) * 0.5f, cz = (z0 + z1) * 0.5f;
    for (const tt::Place& p : places) {
        im::MapDot d;
        d.u = 0.5f + (p.x - cx) / span;
        d.v = 0.5f + (p.z - cz) / span;
        d.kind = static_cast<int>(p.state);
        d.big = Settlement(p.kind);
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

// "raided 3 min" (the time since, while the raid's own clock is not exposed by 0.2c).
inline std::string Since(const tt::Place& p, uint64_t nowMs) {
    std::string s = tt::StateName(p.state);
    if (p.changedMs && nowMs >= p.changedMs && nowMs - p.changedMs < 24ull * 3600 * 1000) {
        const uint64_t min = (nowMs - p.changedMs) / 60000;
        s += " " + std::to_string(min) + " min";
    }
    return s;
}

inline im::PageContent MapPage(const TableIn& in) {
    im::PageContent page;
    page.title = "War table";
    const Tally t = Count(in.places);
    char b[160];
    std::snprintf(b, sizeof(b), "Freed %d  Occupied %d  Raided %d  Lost %d", t.freed, t.occupied + t.clearing,
                  t.raided, t.lost);
    page.lines.push_back(b);
    // fortress_react.txt: how dug in the Mongols are (levels 1/2/3), and the places restored.
    page.lines.push_back(fortressreact::TallyLine(fortressreact::Count(in.places)));
    const Upgrades u = UpgradesFor(t, in.raidsHeld);
    if (!in.sw.upgrades) {
        page.lines.push_back("Upgrades: off (wartable.txt no_upgrades)");
    } else {
        std::snprintf(b, sizeof(b), "Upgrades +%d: %d villages, %d forts, %d raids", u.points, u.villages,
                      u.fortresses, u.raidsHeld);
        page.lines.push_back(b);
        std::snprintf(b, sizeof(b), " damage x%.2f health x%.2f Resolve x%.2f", u.damageTaken, u.maxHealth,
                      u.resolveGain);
        page.lines.push_back(b);
    }
    page.lines.push_back(std::string("Loadout: ") + ClassTitle(in.worn) + (in.sw.buffs ? "" : " (no_buffs)"));
    if (t.known == 0) {
        page.lines.push_back("No places known yet: freeing camps");
        page.lines.push_back("and villages fills the map.");
    }
    // The places that need the player first: raided, then lost, then the strongest held by the
    // Mongols, then villages held. Each with its fortify level or restore stage.
    const auto add = [&](tt::State s, bool settlementsOnly, int minFort) {
        for (const tt::Place& p : in.places) {
            if (page.lines.size() >= kMapLines) return;
            if (p.state != s || (settlementsOnly && !Settlement(p.kind)) || p.fort < minFort) continue;
            page.lines.push_back((s == tt::State::Raided ? "! " : "  ") + PlaceName(p) + ": " + Since(p, in.nowMs) +
                                 fortressreact::Mark(p));
        }
    };
    add(tt::State::Raided, false, 0);
    add(tt::State::Lost, true, 0);
    add(tt::State::Occupied, false, 2);
    add(tt::State::Freed, true, 0);
    while (page.lines.size() < kMapLines) page.lines.push_back("");
    page.rows.push_back({"view:loadouts", "Loadouts", true, false, false});
    // zones.txt (SpawnZones.h): a zone where the onryō stands, as Ctrl+F7.
    page.rows.push_back({"zone:mark", "Mark a zone here", true, false, false});
    page.dots = Dots(in.places);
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
        page.rows.push_back({RowId(c), label, open, true, in.worn == c});
    }
    page.rows.push_back({"view:map", "Back to the map", true, false, false});
    return page;
}

// What a row asks.
struct RowAsk {
    enum class What { Nothing, ShowMap, ShowLoadouts, Wear, MarkZone } what = What::Nothing;
    Class cls = Class::None;
};

inline RowAsk AskOf(const std::string& id) {
    RowAsk a;
    if (id == "view:map") a.what = RowAsk::What::ShowMap;
    if (id == "view:loadouts") a.what = RowAsk::What::ShowLoadouts;
    if (id == "zone:mark") a.what = RowAsk::What::MarkZone;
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
