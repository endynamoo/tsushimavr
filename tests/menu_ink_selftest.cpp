// Offline checks for the VR menus' ink look (src/game/MenuInk.h; the owner, 2026-12-16: "The
// entire VR menu needs the same makeover as our banners so it makes sense"): the seal of each page,
// the titles in capitals, the rows' states (plain, lit, chosen, greyed), the panel's soft brushed
// edge, a label that fits its row, the picture kept between frames (only the pointers' dots drawn
// each frame), every button still drawn where it is clicked, and the menus' letter sizes as angles.
//
//   build\bin\menu_ink_selftest.exe
//   build\bin\menu_ink_selftest.exe --preview <dir>   (the pages' pictures for tools/menu_ink_image.py)
//
// Built with MENU_INK_BEFORE (tools: the scratch build of the code before the makeover), only the
// preview is compiled, against the old headers: the "before" pictures.

#include <windows.h>  // NOMINMAX, WIN32_LEAN_AND_MEAN: CMakeLists.txt

#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <string>
#include <vector>

#include "debug/DebugPanel.h"
#include "debug/WideGlyphs.h"
#include "game/ControlsCard.h"
#include "game/InGameMenuInventory.h"
#include "game/InGameMenuPanel.h"
#include "game/InGameMenuTalk.h"
#include "game/SamuraiArt.h"
#include "game/SamuraiCreator.h"
#include "game/SkillTree.h"
#include "game/VrMainMenuPanel.h"
#include "game/WarTable.h"
#if __has_include("game/TrainingPage.h")
#include "game/TrainingPage.h"
#endif
#ifndef MENU_INK_BEFORE
#include "game/MenuInk.h"
#endif

namespace tsv {
bool g_logToStdout = false;
void Log(const char* fmt, ...) {
    if (!g_logToStdout) return;
    va_list args;
    va_start(args, fmt);
    std::vprintf(fmt, args);
    va_end(args);
    std::printf("\n");
}
}  // namespace tsv

using namespace tsv;
namespace dp = tsv::debugpanel;
namespace ig = tsv::ingamemenu;
namespace vm = tsv::vrmainmenu;

namespace {

int g_checks = 0;
int g_failures = 0;
bool g_systemFonts = false;  // main's second round

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s\n", name);
    }
}

// --- The pages, as the game shows them ---------------------------------------------------------------

std::vector<vm::SaveEntry> Saves() {
    std::vector<vm::SaveFile> files = {{"auto.sav", 900}, {"manual_0002.sav", 700}, {"backup_03.sav", 500}};
    std::vector<vm::SaveEntry> s = vm::SaveList(files);
    for (vm::SaveEntry& e : s) e.label = vm::SlotTitle(e.slot) + "  Dec 16, 13:40";
    return s;
}

// The right hand's laser on the button `at` of `buttons` (u, v of the panel).
template <typename B>
void Point(ig::Hand* h, const std::vector<B>& buttons, size_t at) {
    if (at >= buttons.size()) return;
    const B& b = buttons[at];
    h->onPanel = true;
    h->u = (static_cast<float>(b.x0) + 0.72f * static_cast<float>(b.x1 - b.x0)) / static_cast<float>(ig::kWidth);
    h->v = 0.5f * static_cast<float>(b.y0 + b.y1) / static_cast<float>(ig::kHeight);
}

tsv::quests::Quest MakeQuest(uint64_t key, tsv::quests::Kind kind, const char* place, int level, tsv::quests::State state,
                             float x, float y) {
    tsv::quests::Quest q;
    q.key = key;
    q.kind = kind;
    q.place = place;
    q.level = level;
    q.state = state;
    q.x = x;
    q.y = y;
    return q;
}

ig::PageContent TalesContent() {
    tsv::war::TableIn in;
    in.journal.on = true;
    in.journal.phase = 2;
    in.you.known = true;
    using tsv::quests::Kind;
    using tsv::quests::State;
    in.journal.quests = {MakeQuest(1, Kind::Raid, "Komatsu Forge", 0, State::Active, 30000, 40000),
                         MakeQuest(2, Kind::Fortress, "Town", 3, State::Active, -50000, 10000),
                         MakeQuest(3, Kind::Fortress, "Warcamp", 1, State::Offered, 9000, -70000)};
    in.journal.tracked = tsv::quests::Book::Id(in.journal.quests[1]);
    return tsv::war::TalesPage(in);
}

// The Settings page as xr/HeadTracking.cpp InGameSettingsPage makes it.
ig::PageContent SettingsContent() {
    ig::PageContent page;
    page.title = ig::kPageSettings;
    page.lines.push_back("More settings: the launcher's Settings, and Game > Options.");
    page.lines.push_back("Menu button: this menu (menu_button.txt vr).");
    page.rows.push_back({"guide", ig::kSettingsControls, true, false, false});
    page.rows.push_back({"debug", ig::kSettingsDebug, true, false, false});
    page.rows.push_back({"card", controlscard::kRowShow, true, false, false});
#ifndef MENU_INK_BEFORE
    page.side = true;  // phase 2: as xr/HeadTracking.cpp makes it, its rows' pictures under the lines
    for (const char* row : {"guide", "debug", "card"}) {
        ig::GridCell cell;
        cell.icon = tsv::menuart::RowIcon(row, "");
        cell.caption = row == std::string("guide") ? "Controls" : row == std::string("debug") ? "Debug" : "Tips";
        cell.row = row;
        cell.detail = cell.caption + ": its line.";
        page.grid.push_back(cell);
    }
#endif
    return page;
}

ig::PageContent SamuraiContent() {
    creator::Look look;
    look.pick[1] = 1;
    creator::PageState st;
    st.previewOn = true;
    st.shown = 14;
    st.hidden = 3;
    return creator::Page(look, creator::Config{}, st);
}

// The gear the Equipment and Inventory pictures show (made up: a Legendary katana, an Epic charm, armour).
tsv::gear::Item MakePiece(uint32_t id, tsv::gear::Kind kind, tsv::gear::Rarity rarity, int level, const char* name,
                          tsv::gear::Slot armourSlot = tsv::gear::Slot::Count) {
    namespace gr = tsv::gear;
    gr::Item item;
    item.id = id;
    item.kind = kind;
    item.rarity = rarity;
    item.level = level;
    item.name = name;
    if (kind == gr::Kind::Katana) {
        item.stat = gr::Stat::DoubleDamageChance;
        item.value = 0.2f;
    } else if (kind == gr::Kind::Charm) {
        item.stat = gr::Stat::ResolveGain;
        item.value = 0.12f;
    } else if (kind == gr::Kind::KunaiPouch) {
        item.stat = gr::Stat::KunaiClipSize;
        item.value = 2.0f;
    } else if (kind == gr::Kind::Taken) {
        item.type = 7;
        item.stat = gr::Stat::TakenHit;
        item.value = 0.08f;
    }
    if (kind == gr::Kind::Armour) {
        item.stat = gr::Stat::Defence;
        item.value = 0.07f;
        for (int gk = 0; gk < gr::kGearKinds; ++gk) {
            item.gearKind = gk;
            if (gr::SlotOfItem(item) == armourSlot) break;
        }
    }
    return item;
}

tsv::gear::Inventory MakeGear() {
    namespace gr = tsv::gear;
    gr::Inventory inv;
    inv.equipped[static_cast<int>(gr::Slot::Katana)] =
        MakePiece(1, gr::Kind::Katana, gr::Rarity::Legendary, 60, "Masamune's Edge");
    inv.equipped[static_cast<int>(gr::Slot::Charm1)] = MakePiece(2, gr::Kind::Charm, gr::Rarity::Epic, 48, "");
    inv.equipped[static_cast<int>(gr::Slot::Chest)] =
        MakePiece(3, gr::Kind::Armour, gr::Rarity::Rare, 44, "Traveler's Attire", gr::Slot::Chest);
    inv.satchel.push_back(MakePiece(4, gr::Kind::KunaiPouch, gr::Rarity::Rare, 40, ""));
    inv.satchel.push_back(MakePiece(5, gr::Kind::Taken, gr::Rarity::Uncommon, 36, "spear"));
    inv.satchel.push_back(MakePiece(6, gr::Kind::Katana, gr::Rarity::Epic, 52, ""));
    inv.satchel.push_back(MakePiece(7, gr::Kind::Armour, gr::Rarity::Epic, 50, "Ronin's Hat", gr::Slot::Head));
    inv.satchel.push_back(MakePiece(8, gr::Kind::SmokePouch, gr::Rarity::Common, 30, ""));
    inv.satchel.back().fresh = true;
    inv.nextId = 9;
    return inv;
}

tsv::ingamemenu::equip::In GearIn(const tsv::gear::Inventory& inv) {
    tsv::ingamemenu::equip::In in;
    in.inv = &inv;
    in.gearOn = true;
    in.mode = tsv::gameinv::Mode::On;
    in.jutsuPage = tsv::ingamemenu::kPageSkills;
    in.loadoutPage = "War";
    in.kiLine = "Your Ki 46";
    return in;
}

ig::PageContent TrainingContent() {
#if __has_include("game/TrainingPage.h")
    // docs/VR-MENU-QUALITY.md: the page the game makes (TrainingPage.h), lesson 11 under way.
    tsv::training::PageIn in;
    in.lesson = 10;
    in.got = 1;
    in.need = 4;
    in.doneLine = "Done: 1 2 3 4 5 6 7 (7 of 12)";
    in.sparring = true;
    return tsv::training::Page(in);
#else
    ig::PageContent c;
    c.title = "Training yard";
    c.lines.push_back("Start makes the yard where you stand. Dummies need enemies near.");
    c.lines.push_back("Lesson 2 of 6: Parry (1 of 3)");
    c.lines.push_back("Block as the dummy's strike lands ...");
    c.rows.push_back({"start", "Start", true, false, false});
    c.rows.push_back({"reset", "Reset", false, false, false});
    c.rows.push_back({"spar", "Sparring", true, true, false});
    c.rows.push_back({"next", "Next: 3 Dodge", true, true, false});
    return c;
#endif
}

std::vector<std::string> Pages() {
    return {ig::kPageInventory, ig::kPageWar, ig::kPageEquipment, ig::kPageSamurai, ig::kPageSettings, ig::kPageSkills,
            ig::kPageTraining};
}

int PageIndex(const char* name) {
    const std::vector<std::string> p = Pages();
    for (size_t i = 0; i < p.size(); ++i) {
        if (p[i] == name) return static_cast<int>(i);
    }
    return 0;
}

ig::Machine OnPage(const char* name, const ig::PageContent& content) {
    ig::Machine m;
    m.Open(Pages());
    m.ShowPage(PageIndex(name));
    m.SetContent(content);
    return m;
}

// The laser on a button: lit (the machine's hover and focus), as the moment before a click.
void Hover(ig::Machine* m, ig::Hand hands[2], size_t at) {
    Point(&hands[1], m->Buttons(), at);
    ig::Input in;
    in.hand[1] = hands[1];
    m->Update(in);
}

void Dump(const std::string& dir, const std::string& name, const dp::Canvas& c) {
    const std::string path = dir + "\\" + name + ".rgba";
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) {
        std::printf("could not write %s\n", path.c_str());
        return;
    }
    std::fprintf(f, "%d %d\n", c.width, c.height);
    std::fwrite(c.pixels.data(), 4, c.pixels.size(), f);
    std::fclose(f);
}

#ifndef MENU_INK_BEFORE
// The game's inventory as read (made up): ammo, materials, money, the game's worn slots.
tsv::gameinv::Snapshot MakeSnapshot() {
    namespace gi = tsv::gameinv;
    gi::Snapshot s;
    s.read = true;
    s.countsRead = true;
    for (int k = 0; k < gi::kCraftKinds; ++k) {
        s.count[k] = 0;
        s.most[k] = 0;
    }
    const struct {
        int kind, count, most;
    } kHave[] = {{0, 24, 30}, {1, 6, 10}, {6, 4, 8}, {15, 5, 6}, {16, 3, 4}, {10, 2, 3}, {13, 1, 3},
                 {19, 18, 0}, {22, 7, 0}, {27, 12, 0}, {31, 3, 0}, {37, 9, 0}, {42, 340, 0}, {44, 75, 0}};
    for (const auto& h : kHave) {
        s.count[h.kind] = h.count;
        s.most[h.kind] = h.most;
    }
    s.slot[gi::kSlotKatana] = 300;
    s.slot[gi::kSlotTanto] = 306;
    s.slot[gi::kSlotBow] = 309;
    s.slot[15] = 328;  // the quiver
    s.slot[16] = 329;  // the tool bag
    s.slot[3] = 10;    // armour: the exe's own name
    std::snprintf(s.name[3], sizeof(s.name[3]), "%s", "Traveler's Attire");
    s.tier[3] = 2;
    return s;
}

// docs/DIALOGUE.md: the Talk page, each of the four people and the talk's turns (made-up villages).
void TalkShots(const std::string& dir, const char* prefix) {
    namespace dl = tsv::dialogue;
    using tsv::gear::Material;
    const auto shoot = [&](const std::string& name, const dl::View& v, const dl::Facts& f, size_t hover) {
        std::vector<std::string> pages = Pages();
        pages.push_back(ig::kPageTalk);
        ig::Machine m;
        m.Open(pages);
        m.ShowPage(static_cast<int>(pages.size()) - 1);
        m.SetContent(dl::Page(v, f));
        ig::Hand hands[2];
        Hover(&m, hands, hover);
        tsv::menuink::Painter painter;
        dp::Canvas c(ig::kWidth, ig::kHeight, false);
        ig::Draw(&c, m, hands, true, nullptr, &painter);
        Dump(dir, std::string(prefix) + name, c);
    };
    const auto village = [](dl::Role role, tsv::territory::Phase phase, tsv::economy::Trade trade) {
        dl::Facts f;
        f.nowMs = 9 * tsv::economy::kHourMs;
        f.village = 0x51;
        f.name = "Azamo";
        f.role = role;
        f.phase = phase;
        tsv::economy::VillagePlan plan;
        plan.trade = trade;
        dl::FillEconomy(&f, tsv::economy::kHourMs, plan, 0, 0.0f);
        const struct {
            Material m;
            int n;
        } kHave[] = {{Material::Supplies, 340}, {Material::Bamboo, 18}, {Material::Ore, 7}, {Material::Steel, 3}, {Material::Cloth, 12}, {Material::Linen, 9}};
        for (const auto& h : kHave) f.purse.have[static_cast<int>(h.m)] = h.n;
        f.raids = 2;
        f.daysFree = 3;
        f.heldNear = 3;
        f.nearId = 0x77;
        f.nearName = "Farmstead";
        f.nearDir = "north-east";
        f.nearM = 926;
        f.nearFort = 2;
        f.party = 1;
        f.food = 14;
        return f;
    };
    // How its people are (docs/MORALE.md).
    const auto people = [](dl::Facts* f, int morale, int larder, int fighters, bool foul, uint64_t stockMs) {
        tsv::morale::Folk folk;
        folk.moraleMs = static_cast<int64_t>(morale) * static_cast<int64_t>(tsv::economy::kHourMs);
        folk.larderMs = static_cast<int64_t>(larder) * static_cast<int64_t>(tsv::economy::kHourMs);
        folk.fighters = fighters;
        if (foul) tsv::morale::Fouled(&folk);
        tsv::morale::Sight s;
        s.phase = f->phase;
        s.restore = f->phase == tsv::territory::Phase::Thriving ? 3 : f->phase == tsv::territory::Phase::Restored ? 2 : 0;
        s.stockMs = stockMs;
        s.ratePermille = tsv::economy::RatePermille(f->phase, 0);
        s.trade = f->plan.trade;
        dl::FillFolk(f, folk, s, f->food);
    };
    using tsv::economy::Trade;
    using tsv::territory::Phase;
    dl::Request r;
    dl::Result ok;
    ok.ok = true;
    {
        dl::Memory m;
        dl::Conversation c;
        dl::Facts f = village(dl::Role::Headman, Phase::Restored, Trade::Weavers);
        m.Of(dl::SpeakerKey(f))->visits = 2;  // met before, the raids since
        people(&f, 62, 9, 1, true, tsv::economy::kHourMs);
        c.Open(f, &m);
        shoot("talk-headman", c.view(), f, 0);
        c.Choose("collect", &r);
        ok.got = r.get;
        ok.food = r.foodGet;
        for (int i = 0; i < tsv::gear::kMaterials; ++i) f.purse.have[i] += r.get.n[i];
        f.waiting = {};
        people(&f, 62, 9, 1, true, 0);
        c.Update(f);
        c.Resolve(r.seq, ok);
        shoot("talk-paid", c.view(), f, 0);
        c.Choose("news", &r);
        c.Resolve(r.seq, ok);
        shoot("talk-news", c.view(), f, 0);
        c.Choose("back", &r);
        c.Choose("folk", &r);
        shoot("talk-people", c.view(), f, 0);
        f.phase = Phase::UnderThreat;
        c.Update(f);
        shoot("talk-raid", c.view(), f, 0);
    }
    {
        dl::Memory m;
        dl::Conversation c;
        dl::Facts f = village(dl::Role::Recruiter, Phase::Restored, Trade::Weavers);
        f.trialOpen = true;
        f.trialId = 0x99;
        f.trial = "Kaneda";
        f.food = 6;
        people(&f, 30, 0, 2, false, 0);
        f.fighters = 0;
        f.hiresLeft = 1;
        c.Open(f, &m);
        shoot("talk-recruiter-short", c.view(), f, 1);
        f.food = 34;
        people(&f, 86, 14, 1, false, tsv::economy::kHourMs);
        dl::Memory other;
        c.Open(f, &other);
        shoot("talk-recruiter", c.view(), f, 0);
    }
    {
        // A village just freed: nobody has eaten; then the player gives what there is.
        dl::Memory m;
        dl::Conversation c;
        dl::Facts f = village(dl::Role::Headman, Phase::Freed, Trade::Mine);
        f.raids = 0;
        f.heldNear = 1;
        m.Of(dl::SpeakerKey(f))->visits = 1;
        people(&f, 38, 0, 0, true, tsv::economy::kHourMs / 8);
        c.Open(f, &m);
        shoot("talk-hungry", c.view(), f, 1);
        c.Choose("feed", &r);
        ok.food = r.food;
        f.food -= r.food;
        people(&f, 38, r.food, 0, true, tsv::economy::kHourMs / 8);
        c.Update(f);
        c.Resolve(r.seq, ok);
        shoot("talk-fed", c.view(), f, 0);
    }
    {
        dl::Memory m;
        dl::Conversation c;
        const dl::Facts f = village(dl::Role::Smith, Phase::Thriving, Trade::Forge);
        c.Open(f, &m);
        shoot("talk-smith", c.view(), f, 0);
    }
    {
        dl::Memory m;
        dl::Conversation c;
        const dl::Facts f = village(dl::Role::Trader, Phase::Thriving, Trade::Rice);
        c.Open(f, &m);
        shoot("talk-trader", c.view(), f, 0);
        c.Choose("buy", &r);
        shoot("talk-buy", c.view(), f, 1);
        c.Choose("back", &r);
        c.Choose("swap", &r);
        shoot("talk-swap", c.view(), f, 0);
        c.Choose(c.view().answers[0].id, &r);
        shoot("talk-swap-for", c.view(), f, 0);
    }
}

// docs/VR-MENU-QUALITY.md: every view of the Equipment page (words and models), the Inventory page's
// piece with models on, and the War table's map, as the game shows them (models: their icons here).
void QualityShots(const std::string& dir, const char* prefix) {
    namespace eq = tsv::ingamemenu::equip;
    namespace ip = tsv::ingamemenu::invpage;
    const auto shoot = [&](const std::string& name, const char* page, const ig::PageContent& content, size_t hover) {
        ig::Machine m = OnPage(page, content);
        ig::Hand hands[2];
        Hover(&m, hands, hover);
        tsv::menuink::Painter painter;
        dp::Canvas c(ig::kWidth, ig::kHeight, false);
        ig::Draw(&c, m, hands, true, nullptr, &painter);
        tsv::itemshelf::DrawCells(&c, m.content().models, nullptr,
                                  [&](dp::Canvas* cv, const tsv::itemshelf::Cell& cell, int x, int y, int w, int h) {
                                      return tsv::menuart::Draw(cv, painter.Art(), cell.icon, x, y, w, h);
                                  });
        Dump(dir, std::string(prefix) + name, c);
    };
    tsv::gear::Inventory inv = MakeGear();
    // Equipment v2: perks on the Epic hat, a second perk on the katana.
    inv.satchel[3].extra[0] = {tsv::gear::Stat::Quiet, 0.12f};
    inv.satchel[3].extras = 1;
    tsv::gear::Item& katana = inv.equipped[static_cast<int>(tsv::gear::Slot::Katana)];
    katana.extra[0] = {tsv::gear::Stat::Opening, 0.6f};
    katana.extras = 1;
    const tsv::gameinv::Snapshot snap = MakeSnapshot();
    for (int models = 0; models < 2; ++models) {
        eq::In in = GearIn(inv);
        in.game = &snap;
        in.models = models == 1;
        in.lookPage = in.models ? ig::kPageSamurai : "";
        in.forge = true;
        in.purseKnown = true;
        in.purse.have[0] = 340;
        in.purse.have[3] = 3;
        in.purse.have[4] = 12;
        const std::string sfx = models ? "-models" : "";
        eq::State st;
        shoot("equipment" + sfx, ig::kPageEquipment, eq::Build(st, in), 1);
        st.view = eq::View::Inventory;
        shoot("equipment-inventory" + sfx, ig::kPageEquipment, eq::Build(st, in), 0);
        st.view = eq::View::Item;
        st.id = 7;
        shoot("equipment-item" + sfx, ig::kPageEquipment, eq::Build(st, in), 0);
        st.id = 1;
        shoot("equipment-worn-item" + sfx, ig::kPageEquipment, eq::Build(st, in), 2);
        if (models) {
            ip::State item;
            item.view = ip::View::Item;
            item.id = 7;
            shoot("inventory-item-models", ig::kPageInventory, ip::Build(item, in), 0);
            ip::State top;
            shoot("inventory-models", ig::kPageInventory, ip::Build(top, in), 1);
            continue;
        }
        st.view = eq::View::Smith;
        st.id = 7;
        shoot("equipment-smith", ig::kPageEquipment, eq::Build(st, in), 0);
        st.confirm = 7;
        shoot("equipment-smith-confirm", ig::kPageEquipment, eq::Build(st, in), 2);
        st.confirm = 0;
        st.view = eq::View::Reroll;
        shoot("equipment-reroll", ig::kPageEquipment, eq::Build(st, in), 0);
        st = eq::State{};
        st.view = eq::View::TakeOff;
        shoot("equipment-worn", ig::kPageEquipment, eq::Build(st, in), 0);
        st.view = eq::View::Ammo;
        shoot("equipment-gadgets", ig::kPageEquipment, eq::Build(st, in), 0);
        st.view = eq::View::Materials;
        in.food = 14;
        shoot("equipment-materials", ig::kPageEquipment, eq::Build(st, in), 0);
        st.view = eq::View::Game;
        shoot("equipment-gear", ig::kPageEquipment, eq::Build(st, in), 0);
    }
    // The war table's map: the phases, a few places, you.
    tsv::war::TableIn war;
    war.journal.on = true;
    const struct {
        const char* name;
        tsv::territory::Kind kind;
        tsv::territory::State state;
        float x, y;
        int fort;
    } kPlaces[] = {
        {"Komatsu Forge", tsv::territory::Kind::Village, tsv::territory::State::Freed, 1000, 2000, 0},
        {"Azamo Bay camp", tsv::territory::Kind::Camp, tsv::territory::State::Occupied, -3000, 4000, 2},
        {"Yarikawa", tsv::territory::Kind::Village, tsv::territory::State::Raided, 4000, -2000, 0},
        {"Castle Kaneda", tsv::territory::Kind::Fortress, tsv::territory::State::Occupied, -1000, -5000, 3},
        {"Hiyoshi Springs", tsv::territory::Kind::Camp, tsv::territory::State::Clearing, 2500, 5200, 1},
    };
    uint64_t id = 1;
    for (const auto& k : kPlaces) {
        tsv::territory::Place p;
        p.id = id++;
        p.name = k.name;
        p.kind = k.kind;
        p.state = k.state;
        p.x = k.x;
        p.y = k.y;
        p.fort = k.fort;
        war.places.push_back(p);
    }
    war.you.known = true;
    war.extraLines = {{"Chapter 1: Izuhara. 3 of 6 places free. Gear cap 120.", ""},
                      {"Azamo: 36 Supplies, 12 Food waiting", "supplies"},
                      {"Azamo: Hungry. Food none, water cloudy", "folk"}};
    war.extraRows.push_back({"economy:collect", "Collect", true, false, false, false, "", "supplies"});
    war.extraRows.push_back({"economy:feed", "Feed", true, false, false, false, "", "food", "14"});
    war.journal.quests = {MakeQuest(1, tsv::quests::Kind::Raid, "Komatsu Forge", 0, tsv::quests::State::Active, 30000, 40000)};
    shoot("war", ig::kPageWar, tsv::war::MapPage(war), 0);
    shoot("war-loadouts", ig::kPageWar, tsv::war::LoadoutPage(war), 0);
}
#endif

// The pages for tools/menu_ink_image.py: the VR main menu's home, the in-game menu's first page,
// War > Tales (a tale just picked: its confirmation), Samurai and Settings.
int Preview(const std::string& dir, const char* prefix) {
    g_logToStdout = true;
    dp::wideglyphs::Install();
    {
        vm::Machine m;
        m.Open(true, false, Saves(), true, true);
        ig::Hand hands[2];
        Point(&hands[1], vm::Buttons(m.view()), 1);
        vm::Input in;
        in.hand[1] = hands[1];
        m.Update(in);
        dp::Canvas c(vm::kWidth, vm::kHeight, false);
        vm::Draw(&c, m, hands);
        Dump(dir, std::string(prefix) + "home", c);
    }
    {
        ig::Machine m;
        m.Open(Pages());
        ig::Hand hands[2];
        Hover(&m, hands, 4);  // War, in the right column
        dp::Canvas c(ig::kWidth, ig::kHeight, false);
        ig::Draw(&c, m, hands, true);
        Dump(dir, std::string(prefix) + "paused", c);
    }
    {
        ig::Machine m = OnPage(ig::kPageWar, TalesContent());
        ig::Hand hands[2];
        Hover(&m, hands, 1);
        m.SetStatus("Tracking: Town");
        m.SetToast("Tracking: Town", 3000);
        dp::Canvas toast;
        ig::ToastArt(&toast, m.toast(), false);
        dp::Canvas c(ig::kWidth, ig::kHeight, false);
        ig::Draw(&c, m, hands, true, &toast);
        Dump(dir, std::string(prefix) + "tales", c);
    }
    {
        ig::Machine m = OnPage(ig::kPageSamurai, SamuraiContent());
        ig::Hand hands[2];
        Hover(&m, hands, 1);
        dp::Canvas c(ig::kWidth, ig::kHeight, false);
        ig::Draw(&c, m, hands, true);
        Dump(dir, std::string(prefix) + "samurai", c);
    }
    {
        ig::Machine m = OnPage(ig::kPageSettings, SettingsContent());
        ig::Hand hands[2];
        Hover(&m, hands, 0);
        dp::Canvas c(ig::kWidth, ig::kHeight, false);
        ig::Draw(&c, m, hands, true);
        Dump(dir, std::string(prefix) + "settings", c);
    }
#ifndef MENU_INK_BEFORE
    // The art's pages (game/MenuArt.h): Inventory, its Weapons, a Legendary katana; Equipment; Training.
    {
        namespace ip = tsv::ingamemenu::invpage;
        namespace eq = tsv::ingamemenu::equip;
        const tsv::gear::Inventory inv = MakeGear();
        const eq::In in = GearIn(inv);
        struct Shot {
            const char* name;
            const char* page;
            ig::PageContent content;
            size_t hover;
        };
        ip::State top;
        ip::State weapons;
        weapons.view = ip::View::Group;
        weapons.group = ip::Group::Weapons;
        ip::State item;
        item.view = ip::View::Item;
        item.id = 1;
        eq::State worn;
        eq::State piece;
        piece.view = eq::View::Item;
        piece.id = 7;
        const Shot shots[] = {
            {"inventory", ig::kPageInventory, ip::Build(top, in), 1},
            {"inventory-weapons", ig::kPageInventory, ip::Build(weapons, in), 0},
            {"inventory-item", ig::kPageInventory, ip::Build(item, in), 0},
            {"equipment", ig::kPageEquipment, eq::Build(worn, in), 0},
            {"equipment-item", ig::kPageEquipment, eq::Build(piece, in), 0},
            {"training", ig::kPageTraining, TrainingContent(), 2},
        };
        for (const Shot& shot : shots) {
            ig::Machine m = OnPage(shot.page, shot.content);
            ig::Hand hands[2];
            Hover(&m, hands, shot.hover);
            dp::Canvas c(ig::kWidth, ig::kHeight, false);
            ig::Draw(&c, m, hands, true);
            Dump(dir, std::string(prefix) + shot.name, c);
        }
        creator::Look look;
        creator::PageState st;
        st.headView = true;
        ig::Machine m = OnPage(ig::kPageSamurai, creator::Page(look, creator::Config{}, st));
        ig::Hand hands[2];
        Hover(&m, hands, 0);
        dp::Canvas c(ig::kWidth, ig::kHeight, false);
        ig::Draw(&c, m, hands, true);
        Dump(dir, std::string(prefix) + "samurai-head", c);
    }
    // Phase 2: the pictures before words (the grids), as the game draws them: the page, then its
    // model cells (here every model "not read": the icon in its place, as with item_models.txt off).
    {
        const auto shoot = [&](const char* name, const char* page, const ig::PageContent& content, size_t hover) {
            ig::Machine m = OnPage(page, content);
            ig::Hand hands[2];
            Hover(&m, hands, hover);
            tsv::menuink::Painter painter;
            dp::Canvas c(ig::kWidth, ig::kHeight, false);
            ig::Draw(&c, m, hands, true, nullptr, &painter);
            tsv::itemshelf::DrawCells(&c, m.content().models, nullptr,
                                      [&](dp::Canvas* cv, const tsv::itemshelf::Cell& cell, int x, int y, int w, int h) {
                                          return tsv::menuart::Draw(cv, painter.Art(), cell.icon, x, y, w, h);
                                      });
            Dump(dir, std::string(prefix) + name, c);
        };
        creator::Look look;
        look.pick[static_cast<int>(creator::Row::Look)] = 2;
        look.pick[static_cast<int>(creator::Row::Mask)] = 20;   // Menpo: one of the inventory's models
        look.pick[static_cast<int>(creator::Row::Helmet)] = 2;  // Clan 1: one of them too
        look.pick[static_cast<int>(creator::Row::Hair)] = 1;
        creator::Config cfg;
        creator::PageState st;
        st.previewOn = true;
        st.shown = 14;
        st.hidden = 3;
        ig::PageContent main = creator::Page(look, cfg, st);
        tsv::samuraiart::AddGrid(&main, look, cfg, st);
        shoot("samurai-grid", ig::kPageSamurai, main, 2);
        st.headView = true;
        ig::PageContent head = creator::Page(look, cfg, st);
        tsv::samuraiart::AddGrid(&head, look, cfg, st);
        shoot("samurai-head-grid", ig::kPageSamurai, head, 0);
        const tsv::gear::Inventory inv = MakeGear();
        tsv::ingamemenu::equip::In in = GearIn(inv);
        namespace ip = tsv::ingamemenu::invpage;
        ip::State weapons;
        weapons.view = ip::View::Group;
        weapons.group = ip::Group::Weapons;
        shoot("inventory-weapons-grid", ig::kPageInventory, ip::Build(weapons, in), 1);
        in.models = true;
        shoot("inventory-weapons-models", ig::kPageInventory, ip::Build(weapons, in), 0);
    }
    QualityShots(dir, prefix);
    TalkShots(dir, prefix);
#endif
    std::printf("preview written to %s\n", dir.c_str());
    return 0;
}

#ifndef MENU_INK_BEFORE
namespace mi = tsv::menuink;

uint8_t Alpha(uint32_t px) { return static_cast<uint8_t>(px >> 24); }
uint32_t At(const dp::Canvas& c, int x, int y) { return c.pixels[static_cast<size_t>(y) * c.width + x]; }

void Seals() {
    for (const std::string& p : Pages()) {
        const std::string s = mi::SealOfPage(p);
        size_t at = 0;
        const uint32_t cp = dp::NextLetter(s, &at);
        Check("seals: one kanji a page", cp >= 0x4E00 && cp <= 0x9FFF && at == s.size());
    }
    Check("seals: the owner's", mi::SealOfPage("War") == std::string("\xE6\x88\xA6") &&
                                    mi::SealOfPage("Samurai") == std::string("\xE4\xBE\x8D") &&
                                    mi::SealOfPage("Inventory") == std::string("\xE5\x93\x81") &&
                                    mi::SealOfPage("Equipment") == std::string("\xE8\xA3\x85") &&
                                    mi::SealOfPage("Skills") == std::string("\xE8\xA1\x93") &&
                                    mi::SealOfPage("Settings") == std::string("\xE8\xA8\xAD") &&
                                    mi::SealOfPage("Training") == std::string("\xE7\xB7\xB4"));
    Check("seals: an old page name too", mi::SealOfPage("War table") == mi::SealOfPage("War"));
    Check("seals: anything else", !mi::SealOfPage("Something new").empty());
    Check("titles: capitals, a dot for the colon", mi::TitleText("War table: tales") == "WAR TABLE \xC2\xB7 TALES" &&
                                                       mi::TitleText("Paused") == "PAUSED");
}

void Sizes() {
    const mi::Metrics m = mi::MenuMetrics();
    char line[160];
    const float ppd = mi::kPxPerDeg;
    std::snprintf(line, sizeof(line), "sizes: the title's capitals at least 1.2 deg (%.2f)", m.titleCap / ppd);
    Check(line, m.titleCap / ppd >= 1.2f);
    std::snprintf(line, sizeof(line), "sizes: a button's word at least 0.95 deg capitals (%.2f)", m.navCap / ppd);
    Check(line, m.navCap / ppd >= 0.95f);
    std::snprintf(line, sizeof(line), "sizes: a row's x-height at least 0.6 deg (%.2f)", m.rowCap * 0.7f / ppd);
    Check(line, m.rowCap * 0.7f / ppd >= 0.6f);
    std::snprintf(line, sizeof(line), "sizes: a line's x-height at least 0.45 deg (%.2f)", m.lineCap * 0.7f / ppd);
    Check(line, m.lineCap * 0.7f / ppd >= 0.45f);
    Check("sizes: the least a row shrinks to", m.rowMinCap * 0.7f / ppd >= 0.45f);
    Check("sizes: the header above the rows", m.ruleY < 96 && m.titleBase < m.ruleY && m.sealY + m.seal <= 92);
}

// Every button's middle is in a row stroke (its click and its picture where they were).
template <typename B>
void ButtonsDrawn(const char* name, const dp::Canvas& c, const std::vector<B>& buttons) {
    bool all = true;
    for (const B& b : buttons) {
        const uint32_t px = At(c, (b.x0 + b.x1) / 2, (b.y0 + b.y1) / 2);
        all = all && Alpha(px) > 200;
    }
    Check(name, all);
}

void Panel() {
    ig::Machine m;
    m.Open(Pages());
    ig::Hand hands[2];
    dp::Canvas c(ig::kWidth, ig::kHeight, false);
    mi::Painter painter;
    ig::Draw(&c, m, hands, true, nullptr, &painter);
    Check("panel: soft corners", Alpha(At(c, 0, 0)) < 40 && Alpha(At(c, c.width - 1, c.height - 1)) < 40);
    Check("panel: dense in the middle", Alpha(At(c, c.width / 2, 300)) > 200);
    Check("panel: a soft edge, not a line", Alpha(At(c, 1, c.height / 2)) < Alpha(At(c, 24, c.height / 2)));
    ButtonsDrawn("panel: every button of the first page drawn", c, m.Buttons());
    // The seal at the top left: vermilion.
    const mi::Metrics mm = mi::MenuMetrics();
    const uint32_t red = At(c, mm.sealX + mm.seal / 8, mm.sealY + mm.seal / 8);
    Check("panel: the seal", (red & 0xFF) > 120 && ((red >> 8) & 0xFF) < 70);
    // The same picture again: kept, the same pixels; the pointer's dot moves on a kept picture.
    dp::Canvas again(ig::kWidth, ig::kHeight, false);
    ig::Draw(&again, m, hands, true, nullptr, &painter);
    Check("panel: the same every time", again.pixels == c.pixels);
    Check("panel: composed once", painter.composed() == 1);
    hands[1].onPanel = true;
    hands[1].u = 0.33f;
    hands[1].v = 0.9f;
    ig::Draw(&again, m, hands, true, nullptr, &painter);
    Check("panel: a pointer's dot does not compose again", painter.composed() == 1 && again.pixels != c.pixels);
    // A lit button composes again (and is brighter than before).
    ig::Input in;
    Point(&in.hand[1], m.Buttons(), 1);
    m.Update(in);
    ig::Hand lit[2];
    lit[1] = in.hand[1];
    ig::Draw(&again, m, lit, true, nullptr, &painter);
    Check("panel: a lit button composes again", painter.composed() == 2);
    const ig::Button& b = m.Buttons()[1];
    const uint32_t before = At(c, b.x0 + 60, b.y0 + 8), after = At(again, b.x0 + 60, b.y0 + 8);
    Check("panel: lit is brighter", (after & 0xFF) > (before & 0xFF) + 30);
    // Timing: a kept picture is a copy (well under a millisecond), a new one a few.
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 20; ++i) {
        lit[1].u = 0.33f + 0.001f * static_cast<float>(i);
        ig::Draw(&again, m, lit, true, nullptr, &painter);
    }
    const double kept =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 20.0;
    std::printf("menu: a kept picture %.2f ms a frame\n", kept);
    Check("panel: a kept picture is cheap", kept < 2.0);
    // A new state (the laser on another button): composed again; how long that takes.
    const std::vector<ig::Button> all = m.Buttons();
    const auto t1 = std::chrono::steady_clock::now();
    for (int i = 0; i < 10; ++i) {
        ig::Input next;
        Point(&next.hand[1], all, static_cast<size_t>(i % 2 ? 1 : 4));
        m.Update(next);
        ig::Hand h2[2];
        h2[1] = next.hand[1];
        ig::Draw(&again, m, h2, true, nullptr, &painter);
    }
    const double compose =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count() / 10.0;
    std::printf("menu: a new state composed in %.2f ms\n", compose);
    Check("panel: a new state is composed", painter.composed() >= 12);
}

void Rows() {
    // The Tales page: the chosen row's gold bar, its check, its tag; the rows' buttons drawn.
    ig::Machine m = OnPage(ig::kPageWar, TalesContent());
    ig::Hand hands[2];
    dp::Canvas c(ig::kWidth, ig::kHeight, false);
    ig::Draw(&c, m, hands, true);
    ButtonsDrawn("rows: every button of the Tales page drawn", c, m.Buttons());
    const std::vector<ig::Button> buttons = m.Buttons();
    const ig::Button* row = nullptr;
    for (const ig::Button& b : buttons) {
        if (b.item == ig::Item::Row && b.index == 1) row = &b;
    }
    Check("rows: the chosen row is a button", row != nullptr);
    if (row) {
        const uint32_t bar = At(c, row->x0 + 3, (row->y0 + row->y1) / 2);
        Check("rows: the chosen row's gold bar", (bar & 0xFF) > 190 && ((bar >> 8) & 0xFF) > 140 && ((bar >> 16) & 0xFF) < 140);
        int gold = 0;
        for (int x = row->x1 - 130; x < row->x1 - 10; ++x) {
            const uint32_t p = At(c, x, (row->y0 + row->y1) / 2);
            gold += (p & 0xFF) > 190 && ((p >> 8) & 0xFF) > 140 && ((p >> 16) & 0xFF) < 140;
        }
        Check("rows: the tag at the right", gold > 4);
    }
    // A greyed row is dimmer than a plain one.
    ig::PageContent grey = SettingsContent();
    grey.rows[1].enabled = false;
    ig::Machine g = OnPage(ig::kPageSettings, grey);
    dp::Canvas gc(ig::kWidth, ig::kHeight, false);
    ig::Draw(&gc, g, hands, true);
    const std::vector<ig::Button> gb = g.Buttons();
    const uint32_t plain = At(gc, gb[0].x0 + 200, gb[0].y0 + 10), dim = At(gc, gb[1].x0 + 200, gb[1].y0 + 10);
    Check("rows: greyed is greyer", (dim & 0xFF) < (plain & 0xFF));
    // The Samurai page (rows in the right column) and the first page's Quit and Back.
    ig::Machine s = OnPage(ig::kPageSamurai, SamuraiContent());
    dp::Canvas sc(ig::kWidth, ig::kHeight, false);
    ig::Draw(&sc, s, hands, true);
    ButtonsDrawn("rows: every button of the Samurai page drawn", sc, s.Buttons());
    // The war map: its box still drawn.
    tsv::war::TableIn in;
    in.journal.on = true;
    tsv::territory::Place p;
    p.id = 1;
    p.name = "Komatsu Forge";
    p.x = 1000;
    p.y = 2000;
    in.places.push_back(p);
    ig::Machine mapm = OnPage(ig::kPageWar, tsv::war::MapPage(in));
    dp::Canvas mc(ig::kWidth, ig::kHeight, false);
    ig::Draw(&mc, mapm, hands, true);
    // The campaign's and the economy's lines (WarTable.h extraLines), at their longest: whole left of the
    // map, shrunk at most to the lines' least size, never cut. With the headset's fonts: the built-in
    // letters without them are wider (no line of 48 letters fits in those).
    if (g_systemFonts) {
        const mi::Metrics mm = mi::MenuMetrics();
        const int whole = ig::kMapX0 - 16 - 40;  // the chapter's has no picture
        for (const char* l : {"Chapter 1: Izuhara. 12 of 14 places free, 2 retaken. Gear cap 120.",
                              "Chapter 4: the Khan. Every region free. Gear cap 120.",
                              "Ride to Komatsu Forge, 900 m north-east: 6 items, 9 Food",  // 56 letters: the most (kRideChars)
                              "Ride to Komatsu Forge, north-east: 161 items, 54 Food",
                              "Defend Komatsu first: 30 Supplies, 6 Leather, 2 Food",
                              "Komatsu Forge: 161 items, 54 Food waiting, full",
                              "Komatsu Forge: Hungry. Supplies none, shelter patched"}) {
            const int width = l[0] == 'C' ? whole : whole - ig::kLineIcon - ig::kLineIconGap;
            const int w = mi::Width(mi::Face::Body, l, mm.lineMinCap);
            if (w > width) std::printf("  %d px of %d: \"%s\"\n", w, width, l);
            Check("lines: the War page's other parts' lines fit", w <= width);
        }
    }
    Check("rows: the war map's box", Alpha(At(mc, (ig::kMapX0 + ig::kMapX1) / 2, ig::kMapY0 + 6)) > 200);
    ButtonsDrawn("rows: every button of the War page drawn", mc, mapm.Buttons());
    // The quit question.
    ig::Machine q;
    q.Open(Pages());
    for (const ig::Button& b : q.Buttons()) {
        if (b.item != ig::Item::Quit) continue;
        ig::Input qi;
        qi.hand[1].onPanel = true;
        qi.hand[1].u = (b.x0 + b.x1) * 0.5f / ig::kWidth;
        qi.hand[1].v = (b.y0 + b.y1) * 0.5f / ig::kHeight;
        qi.hand[1].trigger = 0.0f;
        q.Update(qi);
        qi.hand[1].trigger = 1.0f;
        q.Update(qi);
    }
    dp::Canvas qc(ig::kWidth, ig::kHeight, false);
    ig::Draw(&qc, q, hands, true);
    Check("rows: the quit question", q.page() == ig::Page::ConfirmQuit);
    ButtonsDrawn("rows: Yes and No drawn", qc, q.Buttons());
}

void Boot() {
    vm::Machine m;
    m.Open(true, false, Saves(), true, true);
    ig::Hand hands[2];
    dp::Canvas c(vm::kWidth, vm::kHeight, false);
    vm::Draw(&c, m, hands);
    const std::vector<vm::Button> buttons = vm::Buttons(m.view());
    std::vector<vm::Button> rows;
    for (const vm::Button& b : buttons) {
        if (b.item != vm::Item::AutoLoad) rows.push_back(b);
    }
    ButtonsDrawn("boot: every button of the home page drawn", c, rows);
    Check("boot: soft corners", Alpha(At(c, 0, 0)) < 40);
    // Load: the saves.
    vm::Machine l;
    l.Open(true, false, Saves(), true, true);
    vm::Input in;
    Point(&in.hand[1], vm::Buttons(l.view()), 1);
    in.hand[1].trigger = 0.0f;
    l.Update(in);
    in.hand[1].trigger = 1.0f;
    l.Update(in);
    dp::Canvas lc(vm::kWidth, vm::kHeight, false);
    vm::Draw(&lc, l, hands);
    Check("boot: the Load page", l.page() == vm::Page::Load);
    ButtonsDrawn("boot: every save drawn", lc, vm::Buttons(l.view()));
}

// The art (game/MenuArt.h): every picture decodes to its size; every name the pages give is a picture;
// the library keeps what it made (one decode a picture, size and tint) within its cap; a page with its
// art composes in a few milliseconds; the art is the ink look's only.
void Art() {
    namespace ma = tsv::menuart;
    namespace sk = tsv::skills;
    namespace gr = tsv::gear;
    // Every picture: its runs fill it exactly, its size its kind's.
    bool all = true, sized = true;
    size_t pixels = 0;
    std::vector<uint8_t> bytes;
    for (const ma::data::Picture& p : ma::data::kPictures) {
        all = all && ma::Bytes(p, &bytes) && bytes.size() == static_cast<size_t>(p.w) * p.h;
        pixels += bytes.size();
        if (p.kind == ma::data::Kind::Icon) sized = sized && p.w == 96 && p.h == 96;
        if (p.kind == ma::data::Kind::Header) sized = sized && p.w == 420 && p.h == 72;
    }
    Check("art: every picture decodes to its size", all && ma::data::kPictureCount >= 100);
    Check("art: icons 96 square, headers 420 x 72", sized);
    Check("art: the blob is what the table says", ma::Blob().size() == ma::data::kBlobSize);
    std::printf("menu art: %d pictures, %zu pixels from %u bytes of runs\n", ma::data::kPictureCount, pixels,
                ma::data::kBlobSize);
    // Every name a page gives is a picture: the pages, the first page's own, every node and school of
    // the Jutsu page, the Samurai rows, the gear's kinds and slots, the known rows and lines.
    std::vector<std::string> missing;
    const auto need = [&](const std::string& name, const std::string& from) {
        if (!ma::Has(name)) missing.push_back(from + " -> \"" + name + "\"");
    };
    for (const std::string& page : Pages()) {
        need(ma::PageIcon(page), "page " + page);
        need(ma::HeaderOf(page), "header " + page);
    }
    for (const char* name : {"Paused", "Quit", ig::kPageTalk}) need(ma::HeaderOf(name), name);
    for (const char* name : {ma::kResumeIcon, ma::kGameIcon, ma::kMapIcon, ma::kQuitIcon, "previous", "done", "scene_paused"}) {
        need(name, name);
    }
    for (const sk::Node& n : sk::kNodes) need(ma::RowIcon(std::string("node:") + n.id, n.button), n.id);
    for (const sk::SchoolInfo& s : sk::kSchoolTable) need(ma::RowIcon(std::string("school:") + s.id, s.name), s.id);
    for (const char* id : {"loadout", "respec", "more", "next", "back", "confirm", "reset", "sort", "view:head",
                           "next:look", "next:mask", "next:helmet", "next:sounds", "next:hair", "next:beard", "next:band",
                           "next:brow", "next:her_hair", "view:inventory", "view:take off", "view:gadgets & ammo",
                           "view:materials", "view:the game's gear", "view:tales", "view:loadouts", "zone:mark",
                           "fort:level", "fort:won", "start", "leave", "spar", "guide", "debug", "card", "card_done",
                           "group:worn", "group:weapons", "group:gadgets", "group:satchel", "group:materials",
                           "learn:urami", "equip:urami", "swap:urami", "unequip:urami", "signs:urami", "clap:urami",
                           "seal:urami", "reset:urami", "wear:1", "stash:1", "drop:1", "tale:7", "class:samurai",
                           "class:hunter", "class:ronin", "class:assassin", "link:Jutsu", "link:Equipment", "link:War",
                           "hand:L", "dir:forward", "tip:back", "tip:in", "tip:out", "list", "spirit:rise", "pick:gofu",
                           "takeoff:gofu"}) {
        need(ma::RowIcon(id, ""), id);
    }
    for (const char* word : {"Continue", "Load", "New", "Fresh", "Training", "Settings", "Recalibrate", "Quit", "Back", "Yes",
                             "No"}) {
        need(ma::BootIcon(word), std::string("boot ") + word);
    }
    for (const char* seal : {"Home", "Load", "New", "Busy"}) need(ma::BootHeader(seal), std::string("boot ") + seal);
    need(ma::kSaveIcon, "a save");
    need(ma::kRealmScene, "the realm");
    for (const char* line : {"Katana: x", "Tanto: x", "Bow: x", "Back: x", "Head: x", "Armour: x", "Belt: x", "Charms: x",
                             "Look: x", "Hair: x", "Voice: x", "Stats: x", "Perk: x", "Cost: x", "Clap (both hands): x",
                             "Seal (one fist): x", "Supplies 3, flowers 2", "Worn: x", "Satchel: x", "Source: x"}) {
        need(ma::LineIcon(line), line);
    }
    for (int k = 0; k < gr::kKinds; ++k) {
        gr::Item item;
        item.id = 1;
        item.kind = static_cast<gr::Kind>(k);
        need(ig::ItemIcon(item), "gear kind");
    }
    for (int sl = 0; sl < gr::kSlots; ++sl) need(ig::SlotIcon(static_cast<gr::Slot>(sl)), "gear slot");
    for (const std::string& m : missing) std::printf("  no picture: %s\n", m.c_str());
    Check("art: every name the pages give is a picture", missing.empty());
    Check("art: unknown ids and lines get none", ma::RowIcon("open:3", "Item 3").empty() && ma::LineIcon("Rank I of III.").empty() &&
                                                    !ma::Has("") && !ma::Has("no such picture"));
    // The library: the size and tint asked, premultiplied, kept (no second decode), capped.
    ma::Library lib;
    const dp::Canvas* a = lib.Get("katana", 40, 40, ma::kPlain, false);
    Check("art: a picture at the size asked", a && a->width == 40 && a->height == 40);
    bool premul = a != nullptr;
    int inked = 0;
    for (uint32_t px : a ? a->pixels : std::vector<uint32_t>{}) {
        const uint32_t al = px >> 24;
        premul = premul && (px & 0xFF) <= al && ((px >> 8) & 0xFF) <= al && ((px >> 16) & 0xFF) <= al;
        inked += al > 128;
    }
    Check("art: premultiplied, and inked", premul && inked > 40);
    lib.Get("katana", 40, 40, ma::kPlain, false);
    Check("art: kept, not decoded again", lib.decodes() == 1 && lib.kept() == 1);
    const dp::Canvas* g = lib.Get("katana", 40, 40, ma::kGrey, false);
    Check("art: a greyed tint is its own, and dimmer", lib.decodes() == 2 && g && a &&
                                                         (g->pixels[20 * 40 + 20] >> 24) <= (a->pixels[20 * 40 + 20] >> 24));
    for (const ma::data::Picture& p : ma::data::kPictures) lib.Get(p.name, 24, 24, ma::kPlain, true);
    Check("art: the library keeps at most its cap", lib.kept() <= ma::Library::kMostKept);
    Check("art: no such picture: none, nothing drawn", lib.Get("no such picture", 0, 0, ma::kPlain, false) == nullptr);
    // A page with its art: drawn (the plate's pixels inked), every button where it is clicked; the time.
    {
        mi::Painter painter;
        ig::Hand hands[2];
        dp::Canvas c(ig::kWidth, ig::kHeight, false);
        {
            ig::Machine first;  // the panel's wash made (as when the menu opens), the first page's art too
            first.Open(Pages());
            ig::Draw(&c, first, hands, true, nullptr, &painter);
        }
        ig::PageContent content = SamuraiContent();
        ig::Machine m = OnPage(ig::kPageSamurai, content);
        const auto t0 = std::chrono::steady_clock::now();
        ig::Draw(&c, m, hands, true, nullptr, &painter);
        const double cold = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        int top = 0, size = 0;
        ig::PlateBox(m.content(), false, &top, &size);
        int plate = 0;
        for (int y = top; y < top + size; ++y) {
            for (int x = 40; x < 40 + size; ++x) plate += (At(c, x, y) & 0xFF) > 160;
        }
        Check("art: the Samurai page's plate drawn", size >= ig::kPlateLeast && plate > 200);
        ButtonsDrawn("art: every button of the Samurai page drawn", c, m.Buttons());
        // The header painting, right of the title.
        int head = 0;
        for (int y = 10; y < mi::MenuMetrics().ruleY; ++y) {
            for (int x = 700; x < 930; ++x) head += (At(c, x, y) & 0xFF) > 120;
        }
        Check("art: the header's painting", head > 200);
        ig::Input in;
        Point(&in.hand[1], m.Buttons(), 1);
        m.Update(in);
        const auto t1 = std::chrono::steady_clock::now();
        ig::Draw(&c, m, hands, true, nullptr, &painter);
        const double warm = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count();
        std::printf("menu art: the Samurai page composed in %.2f ms making its pictures, %.2f ms with them kept; %zu "
                    "pictures kept, %zu KB\n", cold, warm, painter.Art()->kept(), painter.Art()->bytes() / 1024);
        Check("art: a page making its pictures composes in time", cold < 60.0);
        Check("art: the kept pictures stay small", painter.Art()->bytes() < 4u * 1024u * 1024u);
    }
    // The old look (vr_ui.txt style old) draws no art: its first page has no painting at the header's right.
    {
        ig::Machine m;
        m.Open(Pages());
        ig::Hand hands[2];
        dp::Canvas c(ig::kWidth, ig::kHeight, false);
        ig::Draw(&c, m, hands, true, nullptr, nullptr, false);
        int head = 0;
        for (int y = 10; y < 70; ++y) {
            for (int x = 760; x < 930; ++x) head += (At(c, x, y) & 0xFF) > 120;
        }
        Check("art: none in the old look", head == 0);
    }
}

// Phase 2: pictures before words. The hero stands for line 0, a grid's cells for their lines; a grid
// that does not fit leaves the page its words; the cells lit with their rows; the Samurai grid's game
// models only for meshes the inventory knows; a grid page composes in time.
void Grids() {
    namespace sk = tsv::skills;
    ig::PageContent p;
    p.side = true;
    p.art = "urami";
    p.hero = true;
    for (int i = 0; i < 6; ++i) p.lines.push_back("line " + std::to_string(i));
    for (int i = 2; i < 5; ++i) {
        ig::GridCell cell;
        cell.icon = "katana";
        cell.line = i;
        cell.row = "r" + std::to_string(i);
        p.grid.push_back(cell);
    }
    ig::GridPlan g = ig::PlanOf(p, true);
    Check("grids: the hero drawn, line 0 under it", g.hero && g.linesTop == ig::kHeroLinesTop &&
                                                        (g.shown.empty() || g.shown.front() != 0));
    Check("grids: the cells' lines not drawn, the rest are", g.grid && g.shown == std::vector<size_t>({1, 5}));
    Check("grids: the cells under the lines, five a row", g.boxes.size() == 3 &&
                                                              g.gridTop >= g.linesTop + 2 * ig::kLineH &&
                                                              g.boxes[1].x0 == g.boxes[0].x1 + ig::kGridGapX);
    Check("grids: no hero without its picture", !ig::PlanOf(p, false).hero && ig::PlanOf(p, false).linesTop == 96);
    for (int i = 0; i < 12; ++i) p.grid.push_back(p.grid.front());
    g = ig::PlanOf(p, true);
    Check("grids: one that does not fit: the words", !g.grid && g.shown.size() == 5);
    ig::PageContent wide = p;
    wide.side = false;
    Check("grids: none on a page without the side column", !ig::PlanOf(wide, true).grid && !ig::PlanOf(wide, true).hero);
    // The Samurai grid: Look, Mask, Helmet, Hair (and Voice), each with its row; Menpo's mesh one of the
    // inventory's models, the hidden helmet none.
    creator::Look look;
    look.pick[static_cast<int>(creator::Row::Mask)] = 20;  // Menpo
    creator::Config cfg;
    creator::PageState st;
    ig::PageContent sam = creator::Page(look, cfg, st);
    tsv::samuraiart::AddGrid(&sam, look, cfg, st);
    bool rows = sam.grid.size() >= 4;
    for (const ig::GridCell& cell : sam.grid) {
        bool found = false;
        for (const ig::PageRow& r : sam.rows) found = found || r.id == cell.row;
        rows = rows && found && tsv::menuart::Has(cell.icon);
    }
    Check("grids: the Samurai page's cells, each a row of its", rows);
    Check("grids: a known mask shows its model", sam.grid.size() > 1 && sam.grid[1].mesh == "hero_mask_half_menpo" &&
                                                     sam.gridModels && sam.models.size() == 1);
    Check("grids: the Samurai grid fits", ig::PlanOf(sam, true).grid);
    st.headView = true;
    ig::PageContent head = creator::Page(look, cfg, st);
    tsv::samuraiart::AddGrid(&head, look, cfg, st);
    Check("grids: the Head view's cells", head.grid.size() == 3 && ig::PlanOf(head, true).grid && head.models.empty());
    // A grid page drawn: a lit row lights its cell (gold under it); the time.
    tsv::menuink::Painter painter;
    ig::Hand hands[2];
    dp::Canvas c(ig::kWidth, ig::kHeight, false);
    {
        ig::Machine first;
        first.Open(Pages());
        ig::Draw(&c, first, hands, true, nullptr, &painter);
    }
    ig::Machine m = OnPage(ig::kPageSamurai, sam);
    const auto t0 = std::chrono::steady_clock::now();
    ig::Draw(&c, m, hands, true, nullptr, &painter);
    const double cold = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    const ig::GridPlan sp = ig::PlanOf(sam, true);
    const auto goldUnder = [&](const dp::Canvas& cv, size_t i) {
        int n = 0;
        for (int x = sp.boxes[i].x0 + 6; x < sp.boxes[i].x1 - 6; ++x) {
            const uint32_t px = At(cv, x, sp.boxes[i].y1 - 3);
            n += (px & 0xFF) > 190 && ((px >> 8) & 0xFF) > 140 && ((px >> 16) & 0xFF) < 140;
        }
        return n;
    };
    const int before = goldUnder(c, 1);
    ig::Input in;
    Point(&in.hand[1], m.Buttons(), 3);  // the Mask row (Body, Head, Look, Mask)
    m.Update(in);
    const auto t1 = std::chrono::steady_clock::now();
    ig::Draw(&c, m, hands, true, nullptr, &painter);
    const double warm = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count();
    Check("grids: the lit row lights its cell", before < 10 && goldUnder(c, 1) > 40);
    std::printf("menu art: a grid page composed in %.2f ms making its pictures, %.2f ms with them kept (%zu kept, %zu KB)\n",
                cold, warm, painter.Art()->kept(), painter.Art()->bytes() / 1024);
    Check("grids: a grid page composes in time", cold < 60.0 && painter.Art()->kept() <= tsv::menuart::Library::kMostKept);
    // The boot menu: its painting and the realm in the first page's corner.
    vm::Machine bm;
    bm.Open(true, false, Saves(), true, true);
    dp::Canvas bc(vm::kWidth, vm::kHeight, false);
    vm::Draw(&bc, bm, hands);
    int realm = 0;
    for (int y = 330; y < 540; ++y) {
        for (int x = 660; x < 900; ++x) realm += (At(bc, x, y) & 0xFF) > 150;
    }
    Check("grids: the boot menu's realm painting", realm > 500);
    (void)sizeof(sk::kNodes);
}

void Words() {
    // The fit: a word too wide for its row at its size goes down a size, never past the least.
    const mi::Metrics m = mi::MenuMetrics();
    const int cap = mi::FitCap(mi::Face::Body, "a label far too long for this row of the panel at all", m.rowCap, m.rowMinCap, 200);
    Check("words: shrinks to the least", cap == m.rowMinCap);
    Check("words: a short one keeps its size", mi::FitCap(mi::Face::Body, "Done", m.rowCap, m.rowMinCap, 400) == m.rowCap);
    const std::string cut = mi::FitWords(mi::Face::Body, std::string(80, 'w'), m.rowMinCap, 200);
    Check("words: then cut with dots", cut.size() > 3 && cut.substr(cut.size() - 3) == "..." &&
                                           bannerart::TextWidth(bannerart::Face::Body, cut, m.rowMinCap, 0) <= 200);
}
#endif

}  // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);  // every line out before a crash
    if (argc > 2 && std::string(argv[1]) == "--preview") return Preview(argv[2], argc > 3 ? argv[3] : "");
#ifndef MENU_INK_BEFORE
    Seals();
    Sizes();
    Panel();
    Rows();
    Boot();
    Words();
    Art();
    Grids();
    // With the system's fonts: the same checks hold (the menus draw with them in the headset).
    dp::wideglyphs::Install();
    g_systemFonts = true;
    {
        const bannerart::FaceGlyphFn fn = bannerart::FaceSource().load();
        if (fn && fn(mi::Face::Seal, 0x6226, 30)) {
            Check("fonts: a kanji in a row's face (the seal's fonts)", fn(mi::Face::Body, 0x6226, 21) != nullptr &&
                                                                          fn(mi::Face::Title, 0x6226, 25) != nullptr);
        }
    }
    Panel();
    Rows();
    Boot();
#endif
    std::printf("menu_ink_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
