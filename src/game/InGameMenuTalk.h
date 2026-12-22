#pragma once

// The in-game VR menu's Talk page (docs/DIALOGUE.md; docs/MACRO-LOOP.md 6.2): someone of a freed
// village, what they say, and up to four one-word answers. Pictures before words, as the other pages
// (docs/VR-MENU-QUALITY.md):
//
//   the hero      their picture, who they are, the village's phase; the village is the title
//   the speech    their words, larger than any other text of the menu: they are the subtitles
//   the lines     a plain fact or two with a picture each: what is carried, the nearest held place,
//                 why an answer is greyed
//   the grid      what changes hands, a picture each: "+34" waiting, "-60" for a hire, the shelf
//   the needs     under the answers at the headman and the recruiter: how the village is, in one word,
//                 and food, water, shelter and supplies, a picture and a word each (Morale.h)
//   the rows      the answers, in the right column; Leave is the button at the foot (and B), always
//                 in the same place, so a raid never moves it
//
// It has no button on the first page (InGameMenu.h HiddenPage): the walk-up opens it, and Leave or B
// closes the menu. Pure: dialogue_selftest checks it, menu_ink_selftest draws it.

#include <string>
#include <vector>

#include "game/Dialogue.h"
#include "game/InGameMenu.h"

namespace tsv::dialogue {

namespace ig = tsv::ingamemenu;

inline const char* RoleTitle(Role r) {
    switch (r) {
        case Role::Headman: return "Headman";
        case Role::Recruiter: return "Recruiter";
        case Role::Smith: return "Smith";
        case Role::Trader: return "Trader";
        default: return "?";
    }
}
inline const char* RolePicture(Role r) {
    switch (r) {
        case Role::Recruiter: return "talk_recruiter";
        case Role::Smith: return "talk_smith";
        case Role::Trader: return "talk_trader";
        default: return "talk_headman";
    }
}
inline const char* MaterialPicture(Material m) {
    switch (m) {
        case Material::Supplies: return "supplies";
        case Material::Bamboo: return "bamboo";
        case Material::Ore: return "ore";
        case Material::Steel: return "steel";
        case Material::Cloth: return "cloth";
        case Material::Linen: return "linen";
        case Material::Leather: return "leather";
        case Material::Silk: return "silk";
        case Material::Silver: return "silver";
        case Material::Gold: return "gold";
        case Material::Yew:
        case Material::WaxTree: return "wood";
        default: return "materials";
    }
}
// A material under its picture: one short word ("Wax tree wood" is too long for a cell).
inline std::string MaterialWord(Material m) {
    if (m == Material::Yew) return "Yew";
    if (m == Material::WaxTree) return "Wax tree";
    return gear::MaterialName(m);
}

// Words cut into rows of at most `cols` letters, at spaces.
inline std::vector<std::string> Rows(const std::string& text, size_t cols) {
    std::vector<std::string> out;
    std::string row;
    std::istringstream in(text);
    std::string word;
    while (in >> word) {
        if (!row.empty() && row.size() + 1 + word.size() > cols) {
            out.push_back(row);
            row.clear();
        }
        row += (row.empty() ? "" : " ") + word;
    }
    if (!row.empty()) out.push_back(row);
    return out;
}

inline std::string PhaseSays(Phase p) {
    switch (p) {
        case Phase::Freed: return "Freed: half the work. A recruiter comes next.";
        case Phase::Restored: return "Restored: a smith and a trader come next.";
        case Phase::Thriving: return "Thriving: the smith and the trader are open.";
        case Phase::UnderThreat: return "Under threat: defend it.";
        default: return std::string(territory::PhaseName(p)) + ".";
    }
}

// "Farmstead: 926 m north-east, dug in 2"
inline std::string NearSays(const Facts& f) {
    std::string s = ShortName(f.nearName) + ": " + std::to_string(f.nearM) + " m " + f.nearDir;
    if (f.nearFort > 0) s += ", dug in " + std::to_string(f.nearFort);
    return s;
}

inline std::string TimeSays(int minutes) {
    if (minutes < 60) return std::to_string(minutes < 1 ? 1 : minutes) + " min";
    const int half = (minutes + 15) / 30;  // to the half hour
    return std::to_string(half / 2) + (half % 2 ? ".5 h" : " h");
}

// What the purse holds of what this cost asks ("340 Supplies, 6 Bamboo"; "0 Bamboo" said too).
inline std::string Carried(const Facts& f, const Cost& asked) {
    std::string out;
    for (int m = 0; m < gear::kMaterials; ++m) {
        if (asked.n[m] <= 0) continue;
        out += (out.empty() ? "" : ", ") + std::to_string(f.purse.have[m]) + " " + MaterialWord(static_cast<Material>(m));
    }
    return out;
}

// Under the name: what this person's business stands at.
inline std::string SubSays(const Facts& f) {
    if (f.phase == Phase::UnderThreat) return "The village is under attack";
    if (f.role == Role::Recruiter && f.party >= 0) {
        return "With you: " + std::to_string(f.party) + " of " + std::to_string(f.partyMost);
    }
    if (!f.plan.on) return "Nothing is made here now";
    if (f.role == Role::Headman && !f.perHour.Empty()) return economy::GoodsText(f.perHour, f.foodPerHour) + " an hour";
    return std::string("The village makes ") + GoodsWord(f.plan.trade);
}

// The person's picture: larger than the other pages' heroes, and the same in every turn of the talk.
inline constexpr int kPortrait = 128;

inline ig::PageContent Page(const View& v, const Facts& f) {
    ig::PageContent c;
    c.title = f.name.empty() ? std::string("Village") : ShortName(f.name);
    c.side = true;
    c.hero = true;
    c.heroSize = kPortrait;
    c.art = RolePicture(f.role);
    c.artCaption = RoleTitle(f.role);
    c.artNote = territory::PhaseName(f.phase);
    c.artSub = SubSays(f);
    c.lines.push_back(c.artCaption + " of " + c.title);  // the heading the hero stands for
    c.speech = Rows(v.text, ig::kSpeechCols);

    const auto line = [&](const std::string& icon, const std::string& text) {
        c.lines.push_back(text);
        ig::SetLineIcon(&c, c.lines.size() - 1, icon);
    };
    // One cell for one material: `sign` before its count.
    const auto cell = [&](Material m, const std::string& badge, const std::string& caption, const std::string& row,
                          const std::string& detail, bool dim) {
        ig::GridCell g;
        g.icon = MaterialPicture(m);
        g.badge = badge;
        g.caption = caption;
        g.row = row;
        g.detail = detail;
        g.dim = dim;
        c.grid.push_back(g);
    };
    const auto cells = [&](const Cost& cost, const char* sign, const std::string& row, bool paying) {
        for (int i = 0; i < gear::kMaterials && c.grid.size() < static_cast<size_t>(ig::kGridCols); ++i) {
            if (cost.n[i] <= 0) continue;
            const Material m = static_cast<Material>(i);
            cell(m, sign + std::to_string(cost.n[i]), MaterialWord(m), row, "", paying && f.purse.have[i] < cost.n[i]);
        }
    };

    const auto foodCell = [&](int n, const std::string& row, bool dim) {
        ig::GridCell g;
        g.icon = "food";
        g.badge = (n > 0 ? "+" : "") + std::to_string(n);
        g.caption = "Food";
        g.row = row;
        g.dim = dim;
        c.grid.push_back(g);
    };

    if (!v.got.Empty()) cells(v.got, "+", "", false);
    if (v.gotFood) foodCell(v.gotFood, "", false);
    // Why an answer is greyed: once, for the first that is.
    std::string greyed;
    for (const Answer& a : v.answers) {
        if (!a.enabled && !a.why.empty() && greyed.empty()) greyed = a.label + ": " + a.why;
    }
    switch (v.node) {
        case Node::Root:
            if (f.role == Role::Headman && f.plan.on) {
                // (One line over the pictures is all there is room for: a greyed answer's reason goes first.)
                if (greyed.empty() || f.waiting.Empty()) {
                    if (f.full) line("satchel", "The store is full: work has stopped");
                    else if (f.minutesToFull >= 0) line("satchel", "Full in " + TimeSays(f.minutesToFull) + " of play");
                }
                cells(f.waiting, "+", "collect", false);
                if (f.waitingFood > 0) foodCell(f.waitingFood, "collect", false);
            }
            break;
        case Node::News:
            if (f.heldNear > 0 && !f.nearName.empty() && f.nearM >= 0) line("war", NearSays(f));
            if (f.heldNear > 1) line("fortify", "Held places near here: " + std::to_string(f.heldNear));
            if (f.heldNear == 0) line("win", "No held place near enough to raid here");
            if (f.raids > 0) line("mark", "Raids beaten here: " + std::to_string(f.raids));
            break;
        case Node::Fed: line("food", "You carry " + std::to_string(f.food) + " Food"); break;
        case Node::Marked:
            line("map", "Marked on your map");
            if (f.role == Role::Recruiter) line("spar", ShortName(f.trial));
            else line("war", NearSays(f));
            break;
        case Node::Folk:
            if (f.role == Role::Headman) line("win", PhaseSays(f.phase));
            break;
        case Node::Trial:
            line("spar", "A duel at " + ShortName(f.trial));
            break;
        case Node::Swap:
        case Node::SwapFor:
        case Node::Buy:
        case Node::Bought:
        case Node::Swapped:
        case Node::Hired:
        case Node::Failed: break;
        default: break;
    }
    // The recruiter's price, wherever Hire is an answer.
    for (const Answer& a : v.answers) {
        if (a.request.ask != Ask::Hire) continue;
        if (a.enabled) line("food", "You carry " + std::to_string(f.food) + " Food");  // greyed: `why` says what is short
        if (c.grid.empty()) foodCell(-a.request.food, "hire", f.food < a.request.food);
    }
    if (f.role == Role::Smith && v.node == Node::Root) {
        Cost shown;
        shown[Material::Supplies] = shown[Material::Steel] = 1;
        line("satchel", "You carry " + Carried(f, shown));
    }
    // The shelf, what can be given, what it can become.
    if (v.node == Node::Buy || (v.node == Node::Root && f.role == Role::Trader)) {
        Cost money;
        money[Material::Supplies] = 1;
        line("satchel", "You carry " + Carried(f, money));
    }
    for (const Answer& a : v.answers) {
        if (a.material == Material::Count) continue;
        const std::string have = std::to_string(f.purse.have[static_cast<int>(a.material)]);
        const std::string deal = forge::CostText(a.request.get) + " for " + forge::CostText(a.request.pay) + ". You have " + have + ".";
        if (v.node == Node::Buy) {
            cell(a.material, "+" + std::to_string(a.request.get[a.material]),
                 "for " + std::to_string(a.request.pay[Material::Supplies]), a.id, deal, !a.enabled);
        } else if (v.node == Node::Swap) {
            cell(a.material, "have " + have, MaterialWord(a.material), a.id, "", false);
        } else {
            cell(a.material, "+" + std::to_string(a.request.get[a.material]), MaterialWord(a.material), a.id, deal,
                 !a.enabled);
        }
    }
    if (!greyed.empty()) line("tips", greyed);
    if (!v.note.empty()) line("tips", v.note);

    // How they are, where they are spoken of: the headman's village, the recruiter's fighters.
    const bool war = v.node == Node::Raid || v.node == Node::Lost || v.node == Node::Shut;
    if (f.folk && f.plan.on && !war && (f.role == Role::Headman || f.role == Role::Recruiter)) {
        c.sideTitle = morale::MoodName(f.mood);
        for (int i = 0; i < morale::kNeeds; ++i) {
            const morale::Need need = static_cast<morale::Need>(i);
            const morale::State state = f.needs[need];
            c.sideNotes.push_back({morale::NeedPicture(need), std::string(morale::NeedName(need)) + ": " + morale::NeedWord(f.needs, need),
                                   state == morale::State::Met ? 0 : state == morale::State::Short ? 1 : 2});
        }
    }

    for (const Answer& a : v.answers) {
        if (a.next == Node::End && a.request.ask == Ask::None) continue;  // Leave: the foot's button
        ig::PageRow r;
        r.id = a.id;
        r.label = a.label;
        r.icon = a.material != Material::Count ? std::string(MaterialPicture(a.material)) : a.icon;
        r.enabled = a.enabled && !v.waiting;  // a request is out: only Leave works
        c.rows.push_back(r);
    }
    return c;
}

}  // namespace tsv::dialogue
