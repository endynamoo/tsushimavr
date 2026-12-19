// Offline checks for inventory v2, the items' own game models (docs/INVENTORY-3D.md):
// src/game/ItemModel.h (the .xmesh and record parsing, the decode, the detail class, the pose),
// ItemInk.h (the ink picture), ItemShelf.h (the cells, the turn), ItemModelTable.h against
// ItemModelIndex.h, and the Equipment page's v2 views (InGameMenuEquipment.h with models).
//   build\bin\item_model_selftest.exe [--install <game dir> [--preview <dir>]]
// --install reads every indexed mesh from that install (read only) and checks each makes a model;
// --preview writes each one's picture as <dir>/<mesh>.ppm (over the menu's dark ink).

#include <windows.h>

#include <chrono>
#include <cstdarg>
#include <map>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "debug/WideGlyphs.h"
#include "game/Gear.h"
#include "game/InGameMenuEquipment.h"
#include "game/InGameMenuPanel.h"
#include "game/ItemInk.h"
#include "game/ItemModel.h"
#include "game/ItemModelIndex.h"
#include "game/ItemModelLoad.h"
#include "game/ItemModelTable.h"
#include "game/ItemShelf.h"

namespace tsv {
void Log(const char*, ...) {}
}  // namespace tsv

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s\n", name);
    }
}

namespace im = tsv::itemmodel;
namespace ink = tsv::iteminkdraw;
namespace shelf = tsv::itemshelf;
namespace dp = tsv::debugpanel;
namespace gm = tsv::ingamemenu;

template <typename T>
void Put(std::vector<uint8_t>* b, size_t at, T v) {
    if (b->size() < at + sizeof(T)) b->resize(at + sizeof(T));
    std::memcpy(b->data() + at, &v, sizeof(T));
}

// A box (2a x 2b x 2c cm, its middle at `mid`) as an .xmesh with one submesh (positions s16, normals
// 10:10:10) and its record: the formats as the game's files have them.
struct Synthetic {
    std::vector<uint8_t> xmesh, record;
    uint64_t hash = 0x1122334455667788ull;
};
Synthetic Box(float a, float b, float c, const float mid[3]) {
    Synthetic s;
    const float scale = std::fmax(a, std::fmax(b, c));
    const uint64_t buffers = 128;
    const int nv = 8;
    const uint32_t posAt = 0, nrmAt = nv * 8, idxAt = nrmAt + nv * 4;
    std::vector<uint8_t>& x = s.xmesh;
    x.assign(buffers, 0);
    std::memcpy(x.data(), "SMBS", 4);
    Put<uint64_t>(&x, 24, buffers);
    Put<uint32_t>(&x, 40, 1);
    Put<uint64_t>(&x, 44, s.hash);
    Put<uint32_t>(&x, 52, idxAt);
    Put<uint16_t>(&x, 56, 0x0400);  // class 4
    x[58] = 2;
    Put<uint32_t>(&x, 59, posAt);
    Put<uint32_t>(&x, 63, nrmAt);
    for (int v = 0; v < nv; ++v) {
        const float p[3] = {(v & 1) ? a : -a, (v & 2) ? b : -b, (v & 4) ? c : -c};
        for (int k = 0; k < 3; ++k) Put<int16_t>(&x, buffers + posAt + v * 8 + 2 * k, static_cast<int16_t>(p[k] / scale * 32767.0f));
        float n[3] = {p[0] / a, p[1] / b, p[2] / c};
        const float l = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        uint32_t w = 0;
        for (int k = 0; k < 3; ++k) w |= static_cast<uint32_t>((n[k] / l * 0.5f + 0.5f) * 1023.0f + 0.5f) << (10 * k);
        Put<uint32_t>(&x, buffers + nrmAt + v * 4, w);
    }
    static const uint16_t kFaces[36] = {0, 2, 1, 1, 2, 3, 4, 5, 6, 5, 7, 6, 0, 1, 4, 1, 5, 4,
                                        2, 6, 3, 3, 6, 7, 0, 4, 2, 2, 4, 6, 1, 3, 5, 3, 7, 5};
    for (int i = 0; i < 36; ++i) Put<uint16_t>(&x, buffers + idxAt + 2 * i, kFaces[i]);
    std::vector<uint8_t>& r = s.record;
    r.assign(im::kRecordBytes, 0);
    for (int k = 0; k < 3; ++k) Put<float>(&r, 4 * k, mid[k]);
    Put<float>(&r, 12, scale);
    Put<uint64_t>(&r, 24, s.hash);
    Put<uint64_t>(&r, 24 + 32, 2);
    Put<uint32_t>(&r, 24 + 72, 36);
    Put<uint32_t>(&r, 24 + 96 + 8, im::kPosition16);
    Put<uint32_t>(&r, 24 + 96 + 12, 8);
    Put<uint32_t>(&r, 24 + 96 + 16, nv);
    Put<uint32_t>(&r, 24 + 120 + 8, im::kNormal10);
    Put<uint32_t>(&r, 24 + 120 + 12, 4);
    Put<uint32_t>(&r, 24 + 120 + 16, nv);
    return s;
}

bool MakeModel(const Synthetic& s, im::Model* m) {
    uint64_t buffers = 0;
    std::vector<im::Sub> subs;
    const char* why = "";
    if (!im::ParseXmesh(s.xmesh.data(), s.xmesh.size(), &buffers, &subs, &why) || subs.size() != 1) return false;
    im::Record r;
    if (!im::ParseRecord(s.record.data(), s.record.size(), s.hash, subs[0].streams, &r, &why)) return false;
    return im::AddSub(s.xmesh.data(), s.xmesh.size(), buffers, subs[0], r, m, &why);
}

void Parsing() {
    const float mid[3] = {1.0f, 2.0f, 150.0f};
    Synthetic s = Box(10.0f, 5.0f, 3.0f, mid);
    uint64_t buffers = 0;
    std::vector<im::Sub> subs;
    const char* why = "";
    Check("xmesh: parsed", im::ParseXmesh(s.xmesh.data(), s.xmesh.size(), &buffers, &subs, &why));
    Check("xmesh: one submesh, class 4, two streams", subs.size() == 1 && subs[0].Class() == 4 && subs[0].streams == 2);
    Check("xmesh: not SMBS refused", !im::ParseXmesh(s.record.data(), s.record.size(), &buffers, &subs, &why));
    im::Record r;
    Check("record: read", im::ParseRecord(s.record.data(), s.record.size(), s.hash, 2, &r, &why));
    Check("record: 36 indices, scale 10", r.indices == 36 && std::fabs(r.scale - 10.0f) < 1e-5f);
    Check("record: another hash refused", !im::ParseRecord(s.record.data(), s.record.size(), s.hash + 1, 2, &r, &why));
    Check("record: another stream count refused", !im::ParseRecord(s.record.data(), s.record.size(), s.hash, 3, &r, &why));
    std::vector<uint8_t> bad = s.record;
    Put<float>(&bad, 12, NAN);
    Check("record: a NaN scale refused", !im::ParseRecord(bad.data(), bad.size(), s.hash, 2, &r, &why));
    bad = s.record;
    Put<uint32_t>(&bad, 24 + 72, 35);
    Check("record: not whole triangles refused", !im::ParseRecord(bad.data(), bad.size(), s.hash, 2, &r, &why));
    bad = s.record;
    Put<uint32_t>(&bad, 24 + 96 + 8, im::kNormal10);
    Check("record: no position first refused", !im::ParseRecord(bad.data(), bad.size(), s.hash, 2, &r, &why));
    Check("record: cut short refused", !im::ParseRecord(s.record.data(), 100, s.hash, 2, &r, &why));
    im::Model m;
    Check("model: made", MakeModel(s, &m));
    Check("model: 8 vertices, 12 triangles", m.Vertices() == 8 && m.Triangles() == 12);
    Check("model: box from the record's scale and offset",
          std::fabs(m.lo[0] - (-9.0f)) < 0.01f && std::fabs(m.hi[0] - 11.0f) < 0.01f && std::fabs(m.lo[2] - 147.0f) < 0.01f &&
              std::fabs(m.hi[2] - 153.0f) < 0.01f);
    float nl = 0.0f;
    for (int k = 0; k < 3; ++k) nl += m.n[k] * m.n[k];
    Check("model: normals unit", std::fabs(nl - 1.0f) < 0.02f);
    // An index past the vertices: refused, nothing past the file read.
    Synthetic broken = s;
    Put<uint16_t>(&broken.xmesh, 128 + 8 * 8 + 8 * 4, 9);
    im::Model mb;
    Check("model: an index past the vertices refused", !MakeModel(broken, &mb));
    Synthetic cut = s;
    cut.xmesh.resize(cut.xmesh.size() - 10);
    im::Model mc;
    Check("model: indices past the file refused", !MakeModel(cut, &mc));
}

void Classes() {
    std::vector<im::ClassTris> subs = {{4, 6000}, {4, 5000}, {9, 3000}, {13, 900}, {32, 12}};
    Check("class: the finest within the budget (4: 11000 > 9000, so 9)", im::ChooseClass(subs, 9000) == 9);
    Check("class: the finest when it fits", im::ChooseClass(subs, 20000) == 4);
    Check("class: the coarsest when none fits", im::ChooseClass(subs, 5) == 32);
    Check("class: none", im::ChooseClass({}, 9000) == -1);
}

void Poses() {
    const float zero[3] = {0.0f, 0.0f, 0.0f};
    im::Model blade;
    MakeModel(Box(50.0f, 2.0f, 0.5f, zero), &blade);
    const im::Pose pb = im::PoseOf(blade);
    Check("pose: a blade is long", pb.lying);
    Check("pose: a blade turns about its length", pb.up[0] == 1.0f);
    Check("pose: a blade is seen on its flat", std::fabs(pb.toward[2]) == 1.0f);
    im::Model helm;
    MakeModel(Box(12.0f, 11.0f, 13.0f, zero), &helm);
    const im::Pose ph = im::PoseOf(helm);
    Check("pose: a helmet is not long, turns about the world's up", !ph.lying && ph.up[2] == 1.0f);
    Check("pose: radius is half the box's diagonal", std::fabs(ph.radius - std::sqrt(12.f * 12 + 11 * 11 + 13 * 13)) < 0.05f);
    // A mask: an open shell (the box's +y face and sides only): seen from its outer side (+y).
    im::Model mask;
    MakeModel(Box(9.0f, 4.0f, 10.0f, zero), &mask);
    std::vector<uint32_t> keep;
    for (size_t i = 0; i + 2 < mask.index.size(); i += 3) {
        bool front = true;
        for (int k = 0; k < 3; ++k) front = front && mask.p[3 * mask.index[i + k] + 1] > 0.0f;
        if (front) keep.insert(keep.end(), mask.index.begin() + static_cast<long>(i), mask.index.begin() + static_cast<long>(i) + 3);
    }
    mask.index = keep;
    const im::Pose pm = im::PoseOf(mask);
    Check("pose: an open shell seen from the side it faces", pm.toward[1] != 0.0f);
}

im::Model Sphere(int rings, int segments, float r) {
    im::Model m;
    for (int i = 0; i <= rings; ++i) {
        const float th = 3.14159265f * i / rings;
        for (int j = 0; j <= segments; ++j) {
            const float ph = 6.2831853f * j / segments;
            const float n[3] = {std::sin(th) * std::cos(ph), std::sin(th) * std::sin(ph), std::cos(th)};
            for (int k = 0; k < 3; ++k) {
                m.p.push_back(n[k] * r);
                m.n.push_back(n[k]);
                m.lo[k] = std::fmin(m.lo[k], n[k] * r);
                m.hi[k] = std::fmax(m.hi[k], n[k] * r);
            }
        }
    }
    for (int i = 0; i < rings; ++i) {
        for (int j = 0; j < segments; ++j) {
            const uint32_t a = i * (segments + 1) + j, b = a + segments + 1;
            m.index.insert(m.index.end(), {a, b, a + 1, a + 1, b, b + 1});
        }
    }
    return m;
}

void Pictures() {
    const im::Model ball = Sphere(48, 96, 10.0f);  // 9216 triangles: the budget
    const im::Pose pose = im::PoseOf(ball);
    dp::Canvas art;
    ink::Look look;
    const auto t0 = std::chrono::steady_clock::now();
    const ink::Stats st = ink::Draw(ball, pose, 0.3f, 110, 98, false, look, &art);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::printf("  a 9216-triangle model at 110 x 98: %.1f ms (worker, one picture)\n", ms);
    Check("ink: a dense model's picture within 40 ms", ms < 40.0);
    Check("ink: triangles drawn", st.drawn > 1000);
    // The ball's disc: it fills kFill of the picture's height (its reach and its height both 20 cm).
    const float discPx = 0.5f * ink::kFill * 98.0f;
    const float disc = 3.14159265f * discPx * discPx;
    Check("ink: the ball's disc covered", st.covered > 0.85f * disc && st.covered < 1.2f * disc);
    Check("ink: the corners clear", art.At(0, 0) == 0u && art.At(109, 97) == 0u);
    Check("ink: the middle opaque", (art.At(55, 49) >> 24) == 255u);
    bool premultiplied = true;
    for (uint32_t v : art.pixels) {
        const uint32_t a = v >> 24;
        if ((v & 0xFF) > a || ((v >> 8) & 0xFF) > a || ((v >> 16) & 0xFF) > a) premultiplied = false;
    }
    Check("ink: premultiplied", premultiplied);
    // Lit from the upper left: that side is brighter than the lower right.
    const auto lum = [&](int x, int y) {
        const uint32_t v = art.At(x, y);
        return static_cast<int>(v & 0xFF) + static_cast<int>((v >> 8) & 0xFF) + static_cast<int>((v >> 16) & 0xFF);
    };
    Check("ink: the light from the upper left", lum(40, 34) > lum(70, 64));
    dp::Canvas bgra;
    ink::Draw(ball, pose, 0.3f, 110, 98, true, look, &bgra);
    const uint32_t a = art.At(40, 34), b = bgra.At(40, 34);
    Check("ink: bgra swaps red and blue", (a & 0xFF) == ((b >> 16) & 0xFF) && ((a >> 16) & 0xFF) == (b & 0xFF));
    dp::Canvas none;
    Check("ink: an empty model draws nothing", ink::Draw(im::Model{}, pose, 0.0f, 50, 50, false, look, &none).covered == 0);
    // Turns: a full turn about the up for a round thing, a rock for a long one.
    im::Pose lying = pose;
    lying.lying = true;
    Check("turn: a round thing turns all the way", std::fabs(ink::TurnAt(pose, 0.5f) - 3.14159265f) < 1e-4f);
    Check("turn: a long thing rocks within its angle",
          std::fabs(ink::TurnAt(lying, 0.25f)) <= ink::kRockDeg * 0.0174533f + 1e-4f && ink::TurnAt(lying, 0.0f) == 0.0f);
}

void Shelf() {
    for (int i = 0; i < 10; ++i) {
        const shelf::Cell c = shelf::Tile(i, shelf::kTop);
        Check("shelf: tiles inside the text area", c.x0 >= shelf::kLeft && c.x1 <= shelf::kRight);
    }
    Check("shelf: two rows end above line 8", shelf::Tile(9, shelf::kTop).y1 <= shelf::kTop + 8 * shelf::kLineH);
    Check("shelf: lines under the tiles", shelf::LinesUnder(shelf::Tile(9, shelf::kTop).y1) == 8);
    Check("shelf: 72 steps a turn", shelf::kSteps == 72 && shelf::StepAt(shelf::kTurnMs) == 0 && shelf::StepAt(shelf::kStepMs) == 1);
    Check("shelf: phase", std::fabs(shelf::PhaseOf(36) - 0.5f) < 1e-6f && shelf::PhaseOf(-1) > 0.98f);
    std::vector<shelf::Cell> cells(3);
    for (int i = 0; i < 3; ++i) cells[i] = shelf::Tile(i, shelf::kTop);
    cells[0].mesh = "katana_shimura_geom";
    cells[1].icon = "charm";
    cells[2].mesh = "x";
    cells[2].icon = "katana";
    dp::Canvas c(1024, 896, false);
    int asked = 0;
    const shelf::Drawn d = shelf::DrawCells(
        &c, cells,
        [&](dp::Canvas*, const shelf::Cell& cell, int, int, int, int) {
            ++asked;
            return cell.mesh == "katana_shimura_geom";
        },
        [&](dp::Canvas*, const shelf::Cell&, int, int, int, int) { return true; });
    Check("shelf: a model, then icons where no model", d.models == 1 && d.icons == 2 && d.bare == 0 && asked == 2);
    const shelf::Drawn bare = shelf::DrawCells(&c, cells, nullptr, nullptr);
    Check("shelf: no sources: bare plates", bare.bare == 3);
    Check("shelf: the plates are drawn", c.At(cells[0].x0 + 2, cells[0].y0 + 2) != 0u);
    Check("shelf: nothing turns", !shelf::AnyTurning(cells));
    cells[0].turning = true;
    Check("shelf: a turning model", shelf::AnyTurning(cells));
}

void Table() {
    // The index: every mesh has records, in range.
    bool ranges = true, records = true;
    for (int i = 0; i < im::index::kMeshCount; ++i) {
        const auto& m = im::index::kMeshes[i];
        if (m.firstRecord + m.records > im::index::kRecordCount) ranges = false;
        if (m.records == 0) records = false;
        for (int k = m.firstRecord; k < m.firstRecord + m.records && k < im::index::kRecordCount; ++k) {
            const char a = im::index::kRecords[k].archive;
            if (!(a >= 'a' && a <= 'y') || im::index::kRecords[k].at < im::kRecordBefore) ranges = false;
        }
    }
    Check("index: record ranges in the table", ranges);
    Check("index: every mesh has its records", records);
    // Every name the table gives is in the index.
    bool named = true;
    for (const char* stance : tsv::gear::kKatanaStances) named = named && im::IndexOf(im::KatanaMesh(stance)) >= 0;
    named = named && im::IndexOf(im::KatanaMesh(tsv::gear::kLegendaryKatana)) >= 0 && im::IndexOf(im::KatanaMesh("")) >= 0;
    for (int t = 0; t < 80; ++t) {
        const char* m = im::TakenMesh(t);
        if (*m && im::IndexOf(m) < 0) named = false;
    }
    int armourModels = 0;
    for (int i = 0; i < tsv::gear::kArmourEntries; ++i) {
        const char* m = im::ArmourMesh(tsv::gear::kArmourTable[i].gearName);
        if (*m) {
            ++armourModels;
            if (im::IndexOf(m) < 0) named = false;
        }
    }
    for (const char* m : {im::kOwnKatana, im::kOwnTanto, im::kOwnBow, im::kKunaiPair}) named = named && im::IndexOf(m) >= 0;
    Check("table: every mesh named is in the index", named);
    Check("table: masks and helmets are head gear, a katana is not",
          im::IsHeadGear("hero_oni_mask_02") && im::IsHeadGear("hero_mask_kibafudo") &&
              im::IsHeadGear("hero_samurai_elite_helmet") && !im::IsHeadGear("katana_kaede_geom") && !im::IsHeadGear(""));
    im::Model head;
    head.p = {0, 0, 150, 10, 10, 170};
    head.lo[0] = 0; head.lo[1] = 0; head.lo[2] = 150;
    head.hi[0] = 10; head.hi[1] = 10; head.hi[2] = 170;
    head.n = {1, 0, 0, 1, 0, 0};
    head.index = {0, 1, 0};
    const im::Pose hp = im::PoseFor("hero_oni_mask_02", head);
    Check("table: head gear seen from its front (+x), upright", hp.toward[0] == 1.0f && hp.up[2] == 1.0f && !hp.lying);
    Check("table: the 16 helmets and masks have models (chests have icons)", armourModels == 16);
    // Every item has a model or an icon.
    bool shown = true;
    for (int k = 0; k < tsv::gear::kKinds; ++k) {
        tsv::gear::Item it;
        it.id = 1;
        it.kind = static_cast<tsv::gear::Kind>(k);
        it.type = 8;
        it.gearKind = 270;
        if (!*im::MeshOf(it) && !*im::IconOf(it)) shown = false;
    }
    Check("table: every kind has a model or an icon", shown);
    tsv::gear::Item kunai;
    kunai.kind = tsv::gear::Kind::KunaiPouch;
    Check("table: the kunai pouch is the game's kunai pair", std::string(im::MeshOf(kunai)) == im::kKunaiPair);
    tsv::gear::Item charm;
    charm.kind = tsv::gear::Kind::Charm;
    Check("table: a charm has no model, its icon", !*im::MeshOf(charm) && std::string(im::IconOf(charm)) == "charm");
}

tsv::gear::Item Piece(uint32_t id, tsv::gear::Kind kind, tsv::gear::Rarity r, const char* augment) {
    tsv::gear::Item i;
    i.id = id;
    i.kind = kind;
    i.rarity = r;
    i.augment = augment;
    i.level = 30;
    return i;
}

void Pages() {
    namespace eq = gm::equip;
    tsv::gear::Inventory inv;
    inv.equipped[static_cast<int>(tsv::gear::Slot::Katana)] =
        Piece(1, tsv::gear::Kind::Katana, tsv::gear::Rarity::Legendary, tsv::gear::kLegendaryKatana);
    tsv::gear::Item helm = Piece(2, tsv::gear::Kind::Armour, tsv::gear::Rarity::Common, "HeadHelmet02");
    helm.gearKind = 1;
    inv.equipped[static_cast<int>(tsv::gear::Slot::Head)] = helm;
    for (uint32_t i = 0; i < 7; ++i) {
        tsv::gear::Item it = Piece(10 + i, i % 2 ? tsv::gear::Kind::Charm : tsv::gear::Kind::Katana, tsv::gear::Rarity::Rare,
                                   "MeleeMoon");
        it.fresh = i == 0;
        inv.satchel.push_back(it);
    }
    eq::In in;
    in.inv = &inv;
    in.gearOn = true;
    in.models = true;
    in.lookPage = "Samurai";
    in.jutsuPage = "Skills";
    in.loadoutPage = "War";
    eq::State st;
    gm::PageContent worn = eq::Build(st, in);
    // docs/VR-MENU-QUALITY.md: the paper doll is the page's grid of pictures (InGameMenu.h GridCell), each
    // slot's cell standing for its line; the worn pieces' models in their pictures' places.
    const gm::GridPlan wornPlan = gm::PlanOf(worn, true);
    Check("v2 worn: ten cells, drawn as a grid", worn.grid.size() == 10 && wornPlan.grid && worn.gridModels);
    Check("v2 worn: the legendary katana's model, gold", worn.models.size() == 2 && worn.models[0].mesh == "katana_kaede_geom" &&
                                                            worn.models[0].rarity == 4);
    Check("v2 worn: the helmet's model", worn.models[1].mesh == "hero_samurai_elite_helmet" && !worn.models[1].dim);
    Check("v2 worn: an empty mask slot quiet with its icon", worn.grid[2].dim && worn.grid[2].icon == "half_mask" &&
                                                                worn.grid[2].mesh.empty());
    Check("v2 worn: no more than the panel's lines", worn.lines.size() <= static_cast<size_t>(gm::kMaxLines));
    bool stats = false;
    for (const size_t i : wornPlan.shown) stats = stats || worn.lines[i].find("Stats") != std::string::npos;
    Check("v2 worn: the stats under the cells", stats);
    bool hidden = true;
    for (const size_t i : wornPlan.shown) hidden = hidden && worn.lines[i].rfind("Katana:", 0) != 0 && worn.lines[i].rfind("Charms:", 0) != 0;
    Check("v2 worn: no doll words beside their pictures", hidden);
    Check("v2 worn: Look opens the samurai", !worn.rows.empty() && worn.rows.back().label == "Look" &&
                                                 worn.rows.back().id == "link:Samurai");
    Check("v2 worn: the side column holds every row", worn.rows.size() <= static_cast<size_t>(gm::kSideRows));
    st.view = eq::View::Inventory;
    gm::PageContent list = eq::Build(st, in);
    Check("v2 inventory: five in the grid", list.grid.size() == 5 && gm::PlanOf(list, true).grid);
    bool fresh = false, charmIcon = false;
    for (const gm::GridCell& c : list.grid) {
        fresh = fresh || c.badge == "NEW";
        charmIcon = charmIcon || (c.mesh.empty() && c.icon == "charm");
    }
    Check("v2 inventory: the new one marked", fresh);
    Check("v2 inventory: each cell lit by its row", list.grid[0].row.rfind("open:", 0) == 0 && !list.grid[0].detail.empty());
    size_t meshes = 0;
    for (const gm::GridCell& c : list.grid) meshes += c.mesh.empty() ? 0 : 1;
    Check("v2 inventory: the katanas' models in their cells", meshes > 0 && list.models.size() == meshes && list.gridModels);
    Check("v2 inventory: a charm shows its icon", charmIcon);
    st.view = eq::View::Item;
    st.id = 1;
    gm::PageContent item = eq::Build(st, in);
    Check("v2 item: the large hero, its model turning there", item.hero && item.heroSize == gm::kHeroLarge && item.models.size() == 1 &&
                                                                 item.models[0].turning && item.models[0].x1 - item.models[0].x0 >= 120 &&
                                                                 gm::HeroModelled(item));
    Check("v2 item: the lines under the hero fit", gm::PlanOf(item, true).linesTop + 
                                                       static_cast<int>(gm::PlanOf(item, true).shown.size()) * gm::kLineH <= gm::kGridBottom);
    Check("v2 item: its name first (under the hero)", !item.lines.empty() && item.lines[0].find("katana") != std::string::npos);
    // Without the models: the page as before.
    in.models = false;
    st = eq::State{};
    gm::PageContent old = eq::Build(st, in);
    Check("v1 worn: no cells, the words", old.models.empty() && !old.lines.empty() && old.lines[0].rfind("Katana:", 0) == 0);
}

// --- --install: a real install ----------------------------------------------------------------------

void WritePpm(const std::string& path, const dp::Canvas& art) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    std::fprintf(f, "P6\n%d %d\n255\n", art.width, art.height);
    for (uint32_t v : art.pixels) {
        // Over the menu's dark ink (MenuInk.h kInkTop).
        const uint32_t a = v >> 24, keep = 255 - a;
        const uint8_t rgb[3] = {static_cast<uint8_t>((v & 0xFF) + 27 * keep / 255),
                                static_cast<uint8_t>(((v >> 8) & 0xFF) + 17 * keep / 255),
                                static_cast<uint8_t>(((v >> 16) & 0xFF) + 14 * keep / 255)};
        std::fwrite(rgb, 1, 3, f);
    }
    std::fclose(f);
}

// The Equipment page's v2 views with the install's models, as the headset's panel shows them (over a
// dark grey), for a look before the headset: <dir>/equipment_<view>.ppm.
void PagePreviews(const std::string& dir, const std::map<std::string, im::Model>& models) {
    dp::wideglyphs::Install();
    tsv::gear::Inventory inv;
    tsv::gear::Item katana = Piece(1, tsv::gear::Kind::Katana, tsv::gear::Rarity::Legendary, tsv::gear::kLegendaryKatana);
    katana.stat = tsv::gear::Stat::DoubleDamageChance;
    katana.value = 0.12f;
    katana.level = 60;
    inv.equipped[static_cast<int>(tsv::gear::Slot::Katana)] = katana;
    tsv::gear::Item helm = Piece(2, tsv::gear::Kind::Armour, tsv::gear::Rarity::Uncommon, "HeadHelmet01");
    helm.gearKind = 0;
    helm.name = "helmet 01";
    inv.equipped[static_cast<int>(tsv::gear::Slot::Head)] = helm;
    tsv::gear::Item oni = Piece(3, tsv::gear::Kind::Armour, tsv::gear::Rarity::Epic, "HeadOniMask02");
    oni.gearKind = 147;
    oni.name = "Oni mask 02";
    inv.equipped[static_cast<int>(tsv::gear::Slot::MaskFull)] = oni;
    inv.equipped[static_cast<int>(tsv::gear::Slot::Gadget1)] =
        Piece(4, tsv::gear::Kind::KunaiPouch, tsv::gear::Rarity::Rare, "Kunai");
    tsv::gear::Item spear = Piece(5, tsv::gear::Kind::Taken, tsv::gear::Rarity::Rare, "");
    spear.type = 15;
    spear.name = "spear";
    inv.equipped[static_cast<int>(tsv::gear::Slot::Back)] = spear;
    inv.equipped[static_cast<int>(tsv::gear::Slot::Charm1)] =
        Piece(6, tsv::gear::Kind::Charm, tsv::gear::Rarity::Epic, "Charm");
    const char* satchel[5][2] = {{"MeleeWater", ""}, {"HeadMaskHalf03", "half mask 03"}, {"HeadKibaFudoMask", "Kiba Fudo mask"},
                                 {"", "round shield"}, {"MeleeStone", ""}};
    for (int i = 0; i < 5; ++i) {
        tsv::gear::Item it;
        if (i == 3) {
            it = Piece(20 + i, tsv::gear::Kind::Taken, tsv::gear::Rarity::Uncommon, "");
            it.type = 17;
            it.name = satchel[i][1];
        } else if (satchel[i][1][0]) {
            it = Piece(20 + i, tsv::gear::Kind::Armour, static_cast<tsv::gear::Rarity>(i % 5), satchel[i][0]);
            it.name = satchel[i][1];
            it.gearKind = i == 1 ? 108 : 158;
        } else {
            it = Piece(20 + i, tsv::gear::Kind::Katana, static_cast<tsv::gear::Rarity>((i + 2) % 5), satchel[i][0]);
        }
        it.fresh = i == 2;
        inv.satchel.push_back(it);
    }
    namespace eq = gm::equip;
    eq::In in;
    in.inv = &inv;
    in.gearOn = true;
    in.models = true;
    in.lookPage = gm::kPageSamurai;
    in.jutsuPage = gm::kPageSkills;
    in.loadoutPage = gm::kPageWar;
    in.kiLine = "Your Ki 34";
    const std::vector<std::string> pages = {gm::kPageInventory, gm::kPageWar,    gm::kPageEquipment, gm::kPageSamurai,
                                            gm::kPageSettings,  gm::kPageSkills, gm::kPageTraining};
    struct View {
        eq::View view;
        uint32_t id;
        const char* name;
    };
    const View views[] = {{eq::View::Worn, 0, "worn"}, {eq::View::Inventory, 0, "inventory"}, {eq::View::Item, 1, "item"}};
    for (const View& v : views) {
        eq::State st;
        st.view = v.view;
        st.id = v.id;
        gm::Machine m;
        m.Open(pages);
        m.ShowPage(2);
        m.SetContent(eq::Build(st, in));
        gm::Hand hands[2];
        dp::Canvas c(gm::kWidth, gm::kHeight, false);
        gm::Draw(&c, m, hands, true);
        int step = 0;
        const shelf::Drawn d = shelf::DrawCells(
            &c, m.content().models,
            [&](dp::Canvas* out, const shelf::Cell& cell, int x, int y, int w, int h) {
                auto it = models.find(cell.mesh);
                if (it == models.end()) return false;
                const im::Pose pose = im::PoseFor(cell.mesh.c_str(), it->second);
                ink::Look look;
                look.accent = cell.rarity >= 0 ? shelf::RarityColour(cell.rarity) : shelf::kPaper;
                look.rim = cell.rarity >= 0 ? 0.55f : 0.25f;
                look.alpha = cell.dim ? 0.55f : 1.0f;
                dp::Canvas art;
                ink::Draw(it->second, pose, cell.turning ? ink::TurnAt(pose, shelf::PhaseOf(step += 9)) : (pose.lying ? 0.0f : 0.6f),
                          w, h, out->bgra, look, &art);
                shelf::Over(out, art, x, y);
                return true;
            },
            nullptr);
        std::printf("  page %s: %zu cells, %d models, %d bare (no icon source offline)\n", v.name, m.content().models.size(),
                    d.models, d.bare);
        dp::Canvas back(gm::kWidth, gm::kHeight, false);
        back.Fill(0, 0, back.width, back.height, back.Pack({40, 42, 44, 255}));
        shelf::Over(&back, c, 0, 0);
        WritePpm(dir + "/equipment_" + v.name + ".ppm", back);
    }
}

int Install(const std::string& dir, const std::string& preview) {
    im::Archives archives([dir](const std::string& name) -> tsv::classbank::FileRead {
        const std::string path = dir + "/cache_pc/psarc/" + name;
        FILE* f = std::fopen(path.c_str(), "rb");
        if (!f) return tsv::classbank::FileRead();
        return [f](uint64_t offset, void* dst, size_t n) {
            if (_fseeki64(f, static_cast<long long>(offset), SEEK_SET) != 0) return false;
            return std::fread(dst, 1, n, f) == n;
        };
    });
    int ok = 0;
    std::map<std::string, im::Model> kept;
    for (int i = 0; i < im::index::kMeshCount; ++i) {
        const auto& m = im::index::kMeshes[i];
        im::Model model;
        im::Loaded info;
        const char* why = "";
        const auto t0 = std::chrono::steady_clock::now();
        const bool read = im::LoadIndexed(m, &archives, &model, &info, &why);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        if (!read) {
            std::printf("  %-34s NOT read: %s\n", m.name, why);
            continue;
        }
        ++ok;
        kept[m.name] = model;
        const im::Pose pose = im::PoseFor(m.name, model);
        double drawMs = 0.0;
        if (!preview.empty()) {
            ink::Look look;
            look.accent = shelf::RarityColour(4);
            dp::Canvas art;
            const auto d0 = std::chrono::steady_clock::now();
            ink::Draw(model, pose, pose.lying ? 0.0f : 0.6f, 220, 196, false, look, &art);
            drawMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - d0).count();
            WritePpm(preview + "/" + m.name + ".ppm", art);
        }
        std::printf("  %-34s class %2d, %2d part(s), %5d tris, %5d verts, box %4.0f x %4.0f x %4.0f cm, %s; read %.0f ms, "
                    "drawn %.1f ms\n",
                    m.name, info.cls, info.parts, model.Triangles(), model.Vertices(), model.hi[0] - model.lo[0],
                    model.hi[1] - model.lo[1], model.hi[2] - model.lo[2], pose.lying ? "long" : "round", ms, drawMs);
    }
    std::printf("install: %d of %d meshes read\n", ok, im::index::kMeshCount);
    if (!preview.empty()) PagePreviews(preview, kept);
    Check("install: every indexed mesh read", ok == im::index::kMeshCount);
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    std::string install, preview;
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], "--install") == 0) install = argv[i + 1];
        if (std::strcmp(argv[i], "--preview") == 0) preview = argv[i + 1];
    }
    Parsing();
    Classes();
    Poses();
    Pictures();
    Shelf();
    Table();
    Pages();
    if (!install.empty()) Install(install, preview);
    std::printf("item_model_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
