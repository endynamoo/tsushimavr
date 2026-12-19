// The player's own signs and the jutsu levels (src/game/JutsuSigns.h, docs/JUTSU-SIGNS.md): the
// defaults, the reserved first signs, first-sign uniqueness, settling a newcomer, the tables a level a
// row, level = min(signs, rank) with the rank-I first sign casting at once and rank II waiting, the
// recording, the record's lines, and hand_signs.txt's migration (the owner's tuned file).

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "game/HandSigns.h"
#include "game/JutsuArts.h"
#include "game/JutsuLoadout.h"
#include "game/JutsuSigns.h"
#include "game/OneHandSeal.h"

using namespace tsv;
namespace hs = tsv::handsigns;
namespace sg = tsv::jutsu::signs;
using jutsu::Spell;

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

// --- Driving the clap's recognizer (as tests/hand_signs_selftest.cpp) ----------------------------

constexpr float kFrame = 1.0f / 90.0f;
constexpr float kRad = 0.0174532925f;

void AxisAngle(float x, float y, float z, float degrees, float q[4]) {
    const float h = 0.5f * degrees * kRad;
    q[0] = x * std::sin(h);
    q[1] = y * std::sin(h);
    q[2] = z * std::sin(h);
    q[3] = std::cos(h);
}

void Base(int side, float q[4]) {
    float a[4], b[4];
    AxisAngle(0.0f, 1.0f, 0.0f, side == 0 ? 80.0f : -80.0f, a);
    AxisAngle(1.0f, 0.0f, 0.0f, 20.0f, b);
    hs::Multiply(a, b, q);
}

void Tipped(int side, float degrees, float q[4]) {
    float base[4], tip[4];
    Base(side, base);
    AxisAngle(1.0f, 0.0f, 0.0f, -degrees, tip);
    hs::Multiply(base, tip, q);
}

hs::Input Clap() {
    hs::Input in;
    in.inPlay = true;
    vrmenu::Hands& h = in.hands;
    h.valid[0] = h.valid[1] = true;
    h.headValid = true;
    h.head[1] = 1.6f;
    const float at[2][3] = {{-0.04f, 1.30f, -0.20f}, {0.04f, 1.30f, -0.20f}};
    std::memcpy(h.at, at, sizeof(at));
    h.grip[0] = h.grip[1] = h.trigger[0] = h.trigger[1] = 1.0f;
    for (int side = 0; side < 2; ++side) {
        in.turnValid[side] = true;
        Base(side, in.turn[side]);
    }
    return in;
}

hs::Input Let(hs::Input in) {
    in.hands.grip[0] = in.hands.grip[1] = in.hands.trigger[0] = in.hands.trigger[1] = 0.0f;
    return in;
}

hs::Input At(const std::string& word) {
    hs::Sign sign;
    hs::ParseSign(word, &sign, 90.0f);
    hs::Input in = Clap();
    Tipped(0, 80.0f * static_cast<float>(sign.l), in.turn[0]);
    Tipped(1, 80.0f * static_cast<float>(sign.r), in.turn[1]);
    return in;
}

struct Seen {
    int cast = -1;
    float castAt = -1.0f;  // s into the run
    int accepted = 0;
};

Seen Run(hs::Recognizer* r, const hs::Input& in, float seconds) {
    Seen seen;
    hs::Input step = in;
    step.dt = kFrame;
    const int frames = static_cast<int>(seconds / kFrame + 0.5f);
    for (int i = 0; i < frames; ++i) {
        const hs::Output out = r->Update(step);
        if (out.accepted > 0) ++seen.accepted;
        if (out.cast >= 0 && seen.cast < 0) {
            seen.cast = out.cast;
            seen.castAt = static_cast<float>(i + 1) * kFrame;
        }
    }
    return seen;
}

bool Enter(hs::Recognizer* r) {
    Run(r, Let(Clap()), 0.5f);
    Run(r, Clap(), 0.35f);
    return r->state() == hs::State::Stance;
}

std::string IdOf(const hs::Recognizer& r, int cast) {
    return cast >= 0 && cast < static_cast<int>(r.config().spells.size()) ? r.config().spells[static_cast<size_t>(cast)].id
                                                                           : "";
}

// The owner's hand_signs.txt (tuned by hand): today's spells with menutap 0.2.
const char* kOwnerFile =
    "probe\nstep 90\ntolerance 29\nhold 0.15\ntimeout 2.7\npurity 47\nmenutap 0.2\nsettle 0.1\n"
    "spell ghost_host R+90\nspell guide L-90\nspell genjutsu L+90R+90\n"
    "spell kanashibari L+90R-90 out in\n"
    "spell onibi L+90 R+90\nspell ikazuchi L+90 L+90\n"
    "spell tsukumo R-90 R+90\nspell hitodama R-90 L-90\nspell gofu R-90 L+90\n"
    "spell urami L-90R-90 L+90R+90\n"
    "spell sumigakure L-90R+90 R-90\nspell kagefumi L-90R+90 R+90\nspell reigan L-90R+90 L+90\n"
    "spell nukegara L-90R+90 L-90\nspell shijima L-90R+90 L-90R+90\n";

std::vector<Spell> FirstRun() {
    return {Spell::Gofu, Spell::Hitodama, Spell::Urami, Spell::Onibi, Spell::Ikazuchi, Spell::Tsukumo};
}
std::vector<Spell> Owners() {
    return {Spell::Urami, Spell::Sumigakure, Spell::Ikazuchi, Spell::Tsukumo, Spell::Genjutsu, Spell::Kanashibari};
}

void Ranks(int out[jutsu::kSpells], int r) {
    for (int i = 0; i < jutsu::kSpells; ++i) out[i] = r;
}

// --- The tests -------------------------------------------------------------------------------------

void TestDefaults() {
    const sg::Book none;
    bool ok = true, three = true, seal = true;
    for (int i = 0; i < jutsu::kSpells; ++i) {
        const Spell s = static_cast<Spell>(i);
        if (!sg::Editable(s)) continue;
        std::string canon;
        const std::string clap = sg::ChainOf(none, s, sg::Way::Clap);
        ok = ok && sg::Canon(sg::Way::Clap, clap, &canon) && canon == clap;
        three = three && sg::CountOf(clap) == sg::kMostLevels;
        ok = ok && sg::ReservedBy(sg::Way::Clap, sg::FirstOf(clap)) == Spell::Count;
        const std::string tips = sg::ChainOf(none, s, sg::Way::Seal);
        if (sg::TwoHandsOnly(s)) {
            seal = seal && tips.empty();
        } else {
            seal = seal && sg::Canon(sg::Way::Seal, tips, &canon) && canon == tips &&
                   sg::ReservedBy(sg::Way::Seal, sg::FirstOf(tips)) == Spell::Count;
        }
    }
    Check("defaults: every art's clap chain is plain and in the book's words", ok);
    Check("defaults: three signs each (three levels)", three);
    Check("defaults: seal chains plain, none for two hands only, none starts with out", seal);
    Check("defaults: Shijima two hands only", sg::ChainOf(none, Spell::Shijima, sg::Way::Seal).empty());
    Check("fixed: the secret's and the Guide's chains", sg::ChainOf(none, Spell::Kanashibari, sg::Way::Clap) == "L+90R-90 out in" &&
                                                           sg::ChainOf(none, Spell::Guide, sg::Way::Clap) == "L-90" &&
                                                           sg::ChainOf(none, Spell::Guide, sg::Way::Seal) == "out out");
    // First signs unique in the first-run six and the owner's six.
    for (const auto& set : {FirstRun(), Owners()}) {
        int ranks[jutsu::kSpells];
        Ranks(ranks, 1);
        const sg::Plan p = sg::MakePlan(none, set, ranks);
        bool clapLeft = false;
        for (const sg::Left& l : p.left) clapLeft = clapLeft || l.way == sg::Way::Clap;
        Check("defaults: the first-run and the owner's loadouts have unique first clap signs", !clapLeft);
    }
    // Today's first signs kept for the owner's arts.
    Check("defaults: Urami both back first (today's)", sg::FirstOf(sg::ChainOf(none, Spell::Urami, sg::Way::Clap)) == "L-90R-90");
    Check("defaults: Ikazuchi left forward first (today's school)", sg::FirstOf(sg::ChainOf(none, Spell::Ikazuchi, sg::Way::Clap)) == "L+90");
    Check("defaults: Ghost Host right forward (today's)", sg::FirstOf(sg::ChainOf(none, Spell::GhostHost, sg::Way::Clap)) == "R+90");
}

void TestReserved() {
    sg::Book b;
    const std::vector<Spell> eq = FirstRun();
    sg::Recorded r = sg::Record(&b, Spell::Gofu, sg::Way::Clap, "L-90 R+90", eq);
    Check("reserved: the Guide's first sign refused", r.took == sg::Took::Reserved && r.other == Spell::Guide);
    r = sg::Record(&b, Spell::Gofu, sg::Way::Clap, "L+90R-90", eq);
    Check("reserved: the secret's first sign refused", r.took == sg::Took::Reserved && r.other == Spell::Kanashibari);
    r = sg::Record(&b, Spell::Gofu, sg::Way::Seal, "out out back", eq);
    Check("reserved: the seal's out out refused (the Guide's)", r.took == sg::Took::Reserved && r.other == Spell::Guide);
    r = sg::Record(&b, Spell::Gofu, sg::Way::Seal, "out in", eq);
    Check("free: the seal's out is a first tip now (the owner)", r.took == sg::Took::Kept || r.took == sg::Took::Same);
    r = sg::Record(&b, Spell::Gofu, sg::Way::Clap, "R+90 L-90 L+90R-90", eq);
    Check("reserved: as a later sign the Guide's and the secret's are fine", r.took == sg::Took::Same || r.took == sg::Took::Kept);
    r = sg::Record(&b, Spell::Kanashibari, sg::Way::Clap, "R+90", eq);
    Check("fixed: the secret's chain is not the player's", r.took == sg::Took::Fixed);
    r = sg::Record(&b, Spell::Shijima, sg::Way::Seal, "back", eq);
    Check("fixed: no seal for two hands only", r.took == sg::Took::Fixed);
    Check("bad: four signs refused", sg::Record(&b, Spell::Gofu, sg::Way::Clap, "R+90 L+90 R-90 L-90", eq).took == sg::Took::Bad);
    Check("bad: a tip is no clap sign here", sg::Record(&b, Spell::Gofu, sg::Way::Clap, "R+90 out", eq).took == sg::Took::Bad);
    Check("bad: 180 is no plain sign", sg::Record(&b, Spell::Gofu, sg::Way::Clap, "R+180", eq).took == sg::Took::Bad);
    // A plan with a reserved first sign leaves the art out.
    b.own[static_cast<int>(Spell::Gofu)][0] = "L-90 R+90";
    int ranks[jutsu::kSpells];
    Ranks(ranks, 3);
    const sg::Plan p = sg::MakePlan(b, eq, ranks);
    Check("reserved: an art whose first sign is the Guide's is left out", p.left.size() >= 1 && p.left[0].spell == Spell::Gofu &&
                                                                       p.left[0].by == Spell::Guide);
}

void TestUnique() {
    sg::Book b;
    const std::vector<Spell> eq = FirstRun();  // Ikazuchi's first is L+90
    sg::Recorded r = sg::Record(&b, Spell::Gofu, sg::Way::Clap, "L+90 R+90", eq);
    Check("unique: another equipped art's first sign refused", r.took == sg::Took::Taken && r.other == Spell::Ikazuchi);
    Check("unique: the book untouched", !sg::IsOwn(b, Spell::Gofu, sg::Way::Clap));
    r = sg::Record(&b, Spell::Gofu, sg::Way::Clap, "R+90 R-90 R+90", eq);
    Check("unique: only the FIRST sign counts (the rest are the art's own)", r.took == sg::Took::Kept &&
                                                                             sg::ChainOf(b, Spell::Gofu, sg::Way::Clap) == "R+90 R-90 R+90");
    r = sg::Record(&b, Spell::Gofu, sg::Way::Clap, "r+90 l+90 r-90", eq);
    Check("unique: back to the default is no own chain", r.took == sg::Took::Kept && !sg::IsOwn(b, Spell::Gofu, sg::Way::Clap));
    r = sg::Record(&b, Spell::Gofu, sg::Way::Clap, "R+90 L+90 R-90", eq);
    Check("unique: the same chain again", r.took == sg::Took::Same);
    // An art not equipped may share a first sign (checked when it is equipped).
    r = sg::Record(&b, Spell::GhostHost, sg::Way::Clap, "L+90 R+90", eq);
    Check("unique: an art not equipped may record any free-or-not first sign", r.took == sg::Took::Taken);
    std::vector<Spell> without = eq;
    without.pop_back();  // Tsukumo off
    r = sg::Record(&b, Spell::GhostHost, sg::Way::Clap, "R-90 L+90", without);
    Check("unique: a first sign of an art not equipped is free", r.took == sg::Took::Kept);
    // Seal: the first-run six cannot all have one (three tips).
    sg::Book none;
    int ranks[jutsu::kSpells];
    Ranks(ranks, 1);
    const sg::Plan p = sg::MakePlan(none, eq, ranks);
    Check("seal: at most 4 equipped arts have a chain", p.rows[1].size() <= 4 && p.rows[1].size() >= 1);
    bool firstsDiffer = true;
    for (size_t a = 0; a < p.rows[1].size(); ++a) {
        for (size_t c = a + 1; c < p.rows[1].size(); ++c) {
            firstsDiffer = firstsDiffer && sg::FirstOf(p.rows[1][a].chain) != sg::FirstOf(p.rows[1][c].chain);
        }
    }
    Check("seal: the plan's first tips differ", firstsDiffer);
    for (int w = 0; w < 2; ++w) {
        bool differ = true;
        for (size_t a = 0; a < p.rows[w].size(); ++a) {
            for (size_t c = a + 1; c < p.rows[w].size(); ++c) {
                differ = differ && sg::FirstOf(p.rows[w][a].chain) != sg::FirstOf(p.rows[w][c].chain);
            }
        }
        Check("plan: first signs differ in each way", differ);
    }
}

void TestSettle() {
    sg::Book b;
    // Gofu (R+90) is there; Ghost Host (R+90 too) arrives in Tsukumo's slot (R-90).
    std::vector<Spell> before = FirstRun();
    std::vector<Spell> after = before;
    after[5] = Spell::GhostHost;
    std::vector<std::string> said;
    const int n = sg::Settle(&b, after, before, Spell::Tsukumo, &said);
    Check("settle: the newcomer yields, taking the replaced art's first sign", n >= 1 &&
          sg::FirstOf(sg::ChainOf(b, Spell::GhostHost, sg::Way::Clap)) == "R-90" &&
          sg::ChainOf(b, Spell::GhostHost, sg::Way::Clap) == "R-90 L+90 L-90R-90");
    Check("settle: the one there keeps its sign", !sg::IsOwn(b, Spell::Gofu, sg::Way::Clap));
    Check("settle: said", !said.empty() && said[0].find("ghost_host's clap chain now starts with R-90") == 0);
    // Settled: nothing more to change.
    Check("settle: settled stays", sg::Settle(&b, after, after) == 0);
    // At load (no incumbents) the slot order decides.
    sg::Book c;
    c.own[static_cast<int>(Spell::Hitodama)][0] = "R+90 L-90";
    std::vector<std::string> said2;
    sg::Settle(&c, FirstRun(), {}, Spell::Count, &said2);
    Check("settle: at load the later slot yields", sg::FirstOf(sg::ChainOf(c, Spell::Hitodama, sg::Way::Clap)) != "R+90" &&
                                                     !sg::IsOwn(c, Spell::Gofu, sg::Way::Clap));
    // The seal runs out: the fourth newcomer is left, not changed.
    sg::Book d;
    std::vector<std::string> said3;
    sg::Settle(&d, FirstRun(), {}, Spell::Count, &said3);
    int ranks[jutsu::kSpells];
    Ranks(ranks, 1);
    const sg::Plan p = sg::MakePlan(d, FirstRun(), ranks);
    Check("settle: the seal gives at most 4 (every tip; `out out` the Guide's)", p.rows[1].size() == 4);
    bool none = false;
    for (const std::string& s : said3) none = none || s.find("no first sign is free") != std::string::npos;
    Check("settle: said when no first sign is free", none);
    // The plan after a settle has every equipped art's clap.
    const sg::Plan q = sg::MakePlan(b, after, ranks);
    Check("settle: every clap chain in the plan, two left without a seal tip", q.rows[0].size() == 6 && q.left.size() == 2);
}

void TestLevels() {
    const sg::Book none;
    int ranks[jutsu::kSpells];
    Ranks(ranks, 1);
    ranks[static_cast<int>(Spell::Urami)] = 2;
    ranks[static_cast<int>(Spell::Onibi)] = 3;
    const sg::Plan p = sg::MakePlan(none, FirstRun(), ranks);
    const hs::Config c = sg::ClapTable(hs::Parse(true, kOwnerFile), p);
    int gofu = 0, urami = 0, onibi = 0;
    for (const hs::Spell& s : c.spells) {
        gofu += s.effect == "gofu";
        urami += s.effect == "urami";
        onibi += s.effect == "onibi";
    }
    Check("levels: a spell a level learned (I: 1, II: 2, III: 3)", gofu == 1 && urami == 2 && onibi == 3);
    Check("levels: the Guide and the secret are there", hs::SpellOf(c, {[] { hs::Sign s; hs::ParseSign("L-90", &s, 90); return s; }()}) >= 0);
    Check("levels: no chain is another's start but an art's own levels", [&] {
        for (const hs::Spell& a : c.spells) {
            for (const hs::Spell& b : c.spells) {
                if (&a == &b || a.signs.size() > b.signs.size()) continue;
                bool same = true;
                for (size_t i = 0; i < a.signs.size() && same; ++i) same = a.signs[i] == b.signs[i];
                if (same && a.effect != b.effect) return false;
            }
        }
        return true;
    }());
    std::string effect;
    int level = 0;
    sg::ParseLevelId("urami:2", &effect, &level);
    Check("levels: the id names the level", effect == "urami" && level == 2);
    sg::ParseLevelId("guide", &effect, &level);
    Check("levels: a fixed id has none", effect == "guide" && level == 0);
    Check("levels: LevelId", std::string(sg::LevelId(Spell::Onibi, 3)) == "onibi:3" && *sg::LevelId(Spell::Onibi, 4) == 0);

    // Rank I: the first sign casts at once (no other chain starts with it).
    {
        hs::Recognizer r;
        r.SetConfig(c);
        Check("rank I: the stance", Enter(&r));
        const Seen s = Run(&r, At("R+90"), 0.5f);  // Gofu's first
        Check("rank I: the first sign casts at once", IdOf(r, s.cast) == "gofu:1" && s.castAt < 0.3f);
    }
    // Rank II: the first sign waits kAloneS for the next, then casts level I alone.
    {
        hs::Recognizer r;
        r.SetConfig(c);
        Enter(&r);
        Seen s = Run(&r, At("L-90R-90"), 0.5f);  // Urami's first
        Check("rank II: the first sign does not cast at once", s.cast < 0 && s.accepted == 1);
        s = Run(&r, Clap(), hs::kAloneS + 0.3f);
        Check("rank II: alone, level I after kAloneS", IdOf(r, s.cast) == "urami:1");
    }
    // Rank II: two signs cast level II at once.
    {
        hs::Recognizer r;
        r.SetConfig(c);
        Enter(&r);
        Run(&r, At("L-90R-90"), 0.4f);
        Run(&r, Clap(), 0.2f);  // the clasp
        const Seen s = Run(&r, At("L+90R+90"), 0.5f);
        Check("rank II: the second sign casts level II at once", IdOf(r, s.cast) == "urami:2");
    }
    // Rank II: letting go after the first casts level I at once.
    {
        hs::Recognizer r;
        r.SetConfig(c);
        Enter(&r);
        Run(&r, At("L-90R-90"), 0.4f);
        const Seen s = Run(&r, Let(Clap()), 0.6f);
        Check("rank II: let go: level I", IdOf(r, s.cast) == "urami:1" && s.castAt < 0.6f);
    }
    // Rank I with a longer chain: the second sign is not in the table (the rank caps it).
    {
        hs::Recognizer r;
        r.SetConfig(c);
        Enter(&r);
        const Seen s = Run(&r, At("L+90"), 0.4f);  // Ikazuchi, rank I
        Check("rank I: Ikazuchi's first casts at once, level I", IdOf(r, s.cast) == "ikazuchi:1");
    }
    // Rank III: three signs.
    {
        hs::Recognizer r;
        r.SetConfig(c);
        Enter(&r);
        Run(&r, At("L+90R+90"), 0.4f);
        Run(&r, Clap(), 0.2f);
        Seen s = Run(&r, At("R+90"), 0.4f);
        Check("rank III: the second sign waits", s.cast < 0);
        Run(&r, Clap(), 0.2f);
        s = Run(&r, At("L+90"), 0.4f);
        Check("rank III: three signs, level III", IdOf(r, s.cast) == "onibi:3");
    }
    // The level an art plays at: min(signs, learned); its file's rank a floor.
    jutsu::TreeRank(Spell::Urami).store(3);
    jutsu::CastLevel(Spell::Urami).store(0);
    Check("rank: no cast level: the tree's", jutsu::RankNow(Spell::Urami, 0) == 3);
    jutsu::CastLevel(Spell::Urami).store(2);
    Check("rank: a cast of level II plays at II", jutsu::RankNow(Spell::Urami, 0) == 2);
    Check("rank: its file's rank stays a floor (tests)", jutsu::RankNow(Spell::Urami, 3) == 3);
    jutsu::CastLevel(Spell::Urami).store(1);
    Check("rank: level I", jutsu::RankNow(Spell::Urami, 0) == 1);
    jutsu::CastLevel(Spell::Urami).store(0);
    jutsu::TreeRank(Spell::Urami).store(0);
    Check("rank: nothing learned past the start: I", jutsu::RankNow(Spell::Urami, 0) == 1);
}

void TestSealTables() {
    const sg::Book none;
    int ranks[jutsu::kSpells];
    Ranks(ranks, 2);
    const sg::Plan p = sg::MakePlan(none, Owners(), ranks);
    const onehandseal::Table t = sg::SealTable(p);
    Check("seal table: levels and the Guide", t.count == static_cast<int>(p.rows[1].size()) * 2 + 1);
    Check("seal table: no chain collides but an art's own", [&] {
        for (int a = 0; a < t.count; ++a) {
            for (int b = 0; b < t.count; ++b) {
                const onehandseal::Entry& x = t.rows[a];
                const onehandseal::Entry& y = t.rows[b];
                if (a == b || x.count > y.count) continue;
                bool same = true;
                for (int i = 0; i < x.count && same; ++i) same = x.tips[i] == y.tips[i];
                std::string ex, ey;
                int lx = 0, ly = 0;
                sg::ParseLevelId(x.effect, &ex, &lx);
                sg::ParseLevelId(y.effect, &ey, &ly);
                if (same && ex != ey) return false;
            }
        }
        return true;
    }());
    const onehandseal::Table rec = sg::RecordSealTable();
    Check("record: 84 seal chains fit the table", rec.count == 84 && rec.count <= onehandseal::Table::kMost);
    const hs::Config clap = sg::RecordClapTable(hs::Parse(true, kOwnerFile));
    Check("record: 584 clap chains", clap.spells.size() == 584);
    Check("record: the owner's settings kept", clap.tolerance == 29.0f && clap.hold == 0.15f && clap.menuTap == 0.2f);
    // Recording by doing: three signs, cast as a chain at once.
    hs::Recognizer r;
    r.SetConfig(clap);
    Enter(&r);
    Run(&r, At("R-90"), 0.4f);
    Run(&r, Clap(), 0.2f);
    Run(&r, At("L+90R+90"), 0.4f);
    Run(&r, Clap(), 0.2f);
    const Seen s = Run(&r, At("L-90"), 0.4f);
    std::string made;
    if (s.cast >= 0) {
        for (const hs::Sign& sign : r.config().spells[static_cast<size_t>(s.cast)].signs) {
            made += (made.empty() ? "" : " ") + hs::SignText(sign, r.config().step);
        }
    }
    Check("record: three signs made are the chain", made == "R-90 L+90R+90 L-90");
    // `alone` in hand_signs.txt: about half a second by default (the owner), and read from the file.
    Check("alone: 0.6 s by default", hs::Config{}.alone == 0.6f);
    Check("alone: the word", hs::Parse(true, "alone 0.4\nspell ghost_host R+90\n").alone == 0.4f &&
                                 hs::Parse(true, "alone 9\nspell ghost_host R+90\n").alone == 0.6f);
    // One sign and nothing more: kAloneS later.
    hs::Recognizer one;
    one.SetConfig(clap);
    Enter(&one);
    Run(&one, At("R+90"), 0.4f);
    const Seen alone = Run(&one, Clap(), hs::kAloneS + 0.3f);
    Check("record: one sign alone is a chain of one",
          alone.cast >= 0 && one.config().spells[static_cast<size_t>(alone.cast)].signs.size() == 1);
}

void TestRecord() {
    // The loadout's record keeps the player's chains (and an old build's record has none).
    jutsu::loadout::Loadout l;
    l.equipped = FirstRun();
    sg::SetChain(&l.book, Spell::Gofu, sg::Way::Clap, "R+90 R-90");
    sg::SetChain(&l.book, Spell::Onibi, sg::Way::Seal, "forward in");
    l.book.seeded = true;
    const std::string text = jutsu::loadout::SaveText(l);
    jutsu::loadout::Loadout back;
    int bad = -1;
    Check("record: read back", jutsu::loadout::LoadText(text, &back, &bad) && bad == 0 && back.book == l.book &&
                                   back.equipped == l.equipped);
    Check("record: the lines", text.find("sign gofu clap R+90 R-90\n") != std::string::npos &&
                                   text.find("sign onibi seal forward in\n") != std::string::npos &&
                                   text.find("signs_seeded\n") != std::string::npos);
    jutsu::loadout::Loadout plain;
    Check("record: no chain of the player's, no line", jutsu::loadout::SaveText(plain).find("sign") == std::string::npos);
    Check("record: a bad sign line is counted, the rest kept",
          jutsu::loadout::LoadText("tsushimavr-jutsu 1\nequip gofu\nsign gofu clap R+45\nsign guide clap R+90\n", &back, &bad) &&
              bad == 2 && back.equipped.size() == 1 && !sg::IsOwn(back.book, Spell::Gofu, sg::Way::Clap));
    Check("record: an old id names the art", jutsu::loadout::LoadText("tsushimavr-jutsu 1\nsign chi_homura clap L+90\n", &back, &bad) &&
                                                 bad == 0 && sg::ChainOf(back.book, Spell::Urami, sg::Way::Clap) == "L+90");
}

void TestMigration() {
    // The owner's tuned file: its settings survive into the tables; no seed (its spells are shipped).
    bool migrated = false;
    const hs::Config file = hs::Parse(true, hs::Migrated(kOwnerFile, &migrated));
    Check("migration: the owner's file is a shipped table", jutsu::IsShippedTable(file));
    int ranks[jutsu::kSpells];
    Ranks(ranks, 1);
    const hs::Config c = sg::ClapTable(file, sg::MakePlan(sg::Book{}, Owners(), ranks));
    Check("migration: tolerance 29, hold 0.15, timeout 2.7, purity 47, menutap 0.2, settle 0.1, probe", c.on &&
          c.tolerance == 29.0f && c.hold == 0.15f && c.timeout == 2.7f && c.purity == 47.0f && c.menuTap == 0.2f &&
          c.settle == 0.1f && c.probe && c.step == 90.0f);
    // The Legends-era file of the same owner: the same.
    std::string legends = hs::kBetaLegends;
    const size_t at = legends.find("menutap 1");
    legends.replace(at, 9, "menutap 0.2");
    const hs::Config old = hs::Parse(true, hs::Migrated(legends, &migrated));
    Check("migration: an older shipped table with menutap 0.2 keeps it", migrated && old.menuTap == 0.2f &&
                                                                         jutsu::IsShippedTable(old));
    // A player's own spell lines seed once.
    sg::Book b;
    const hs::Config own = hs::Parse(true, "step 90\nspell chi_homura L+90\nspell my_gh as ghost_host R-90 L-90R-90 L+90 R+90\n"
                                           "spell genjutsu L+90R+90 out\n");
    Check("migration: a player's own table is no shipped one", !jutsu::IsShippedTable(own));
    Check("migration: three arts seeded", sg::Seed(&b, own) == 3 && b.seeded);
    Check("migration: chi_homura L+90 gives Urami's first sign, the rest its default",
          sg::ChainOf(b, Spell::Urami, sg::Way::Clap) == "L+90 L+90R+90 R+90");
    Check("migration: an `as` line, cut to three", sg::ChainOf(b, Spell::GhostHost, sg::Way::Clap) == "R-90 L-90R-90 L+90");
    Check("migration: a tip ends the seed", sg::ChainOf(b, Spell::Genjutsu, sg::Way::Clap) == "L+90R+90 R-90 L-90" &&
                                                !sg::IsOwn(b, Spell::Genjutsu, sg::Way::Clap));
    Check("migration: only once", sg::Seed(&b, own) == 0);
    Check("migration: the built-in table seeds nothing", [] {
        sg::Book e;
        return sg::Seed(&e, hs::Parse(true, "hold 0.2\n")) == 0;
    }());
}

void TestPicker() {
    Check("pick: the clap's signs", sg::PickSign('L', true) == "L+90" && sg::PickSign('R', false) == "R-90" &&
                                        sg::PickSign('B', true) == "L+90R+90" && sg::PickSign('T', true) == "L-90R+90" &&
                                        sg::PickSign('T', false) == "L+90R-90" && sg::PickSign(0, true).empty());
    Check("pick: a sign set, the rest kept", sg::ChainWith("R+90 L+90 R-90", 2, "L-90") == "R+90 L-90 R-90");
    Check("pick: the next sign added", sg::ChainWith("R+90", 2, "L+90") == "R+90 L+90" &&
                                           sg::ChainWith("R+90", 3, "L+90") == "R+90 L+90");
    Check("pick: never more than three", sg::ChainWith("a b c", 4, "d") == "a b c");
    Check("pick: Clear ends it there, the first stays", sg::ChainBefore("R+90 L+90 R-90", 2) == "R+90" &&
                                                            sg::ChainBefore("R+90 L+90", 1) == "R+90");
}

void TestWords() {
    Check("words: a sign", sg::SignSays(sg::Way::Clap, "L-90R+90") == "left back + right forward" &&
                               sg::SignSays(sg::Way::Clap, "L+90R+90") == "both forward");
    Check("words: the levels and the rank", sg::ChainSays(sg::Way::Clap, "R+90 L+90 R-90", 1, 3) ==
                                                "I right forward, II left forward (rank II), III right back (rank III)");
    Check("words: a rank not in the art", sg::ChainSays(sg::Way::Seal, "forward back", 1, 1) == "I forward, II back (later)");
}

}  // namespace

int main() {
    TestDefaults();
    TestReserved();
    TestPicker();
    TestUnique();
    TestSettle();
    TestLevels();
    TestSealTables();
    TestRecord();
    TestMigration();
    TestWords();
    std::printf("jutsu_signs_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
