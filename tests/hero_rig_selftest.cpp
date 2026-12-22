// Offline checks for young Jin's rig (src/game/HeroRig.h) and the game's stopped time in play
// (src/xr/FreezePrompt.h). docs/FLASHBACK.md.
//
//   build\bin\hero_rig_selftest.exe

#include <cmath>
#include <cstdio>

#include <cstring>
#include <vector>

#include "game/HeroRig.h"
#include "game/RigMap.h"
#include "game/WeaponJoint.h"
#include "xr/FreezePrompt.h"

using namespace tsv;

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

// A standing child's chain: the spine up from the hips, the neck, the skull and the head.
void Child(float chain[herorig::kChain][3]) {
    for (uint32_t joint = 0; joint < herorig::kChain; ++joint) {
        chain[joint][0] = 2.0f;
        chain[joint][1] = 0.0f;
        chain[joint][2] = joint < 3 ? 0.0f : 75.0f + 3.5f * static_cast<float>(joint - 3);
    }
    chain[17][2] = 128.0f;  // the skull, a little under the head joint
    chain[18][2] = 131.0f;  // the head
}

void RigChecks() {
    float chain[herorig::kChain][3];
    Child(chain);
    Check("the grown rig is the grown rig, whatever was read",
          herorig::Check(herorig::kGrownJoints, nullptr) == herorig::Verdict::Grown);
    Check("a child's rig with a head at 18",
          herorig::Check(420, chain) == herorig::Verdict::Head);
    Check("a bigger rig too", herorig::Check(700, chain) == herorig::Verdict::Head);
    Check("too few joints", herorig::Check(18, chain) == herorig::Verdict::TooFew);
    Check("absurdly many", herorig::Check(5000, chain) == herorig::Verdict::TooFew);
    Check("not read", herorig::Check(420, nullptr) == herorig::Verdict::Unread);

    Child(chain);
    chain[5][1] = NAN;
    Check("a joint that is not a number", herorig::Check(420, chain) == herorig::Verdict::Unread);

    Child(chain);
    chain[18][2] = 40.0f;  // a knee, say
    Check("joint 18 too low", herorig::Check(420, chain) == herorig::Verdict::NotAHead);

    Child(chain);
    chain[18][2] = 260.0f;
    Check("joint 18 too high", herorig::Check(420, chain) == herorig::Verdict::NotAHead);

    Child(chain);
    chain[18][0] = 90.0f;  // a hand held out
    Check("joint 18 far from over the hips",
          herorig::Check(420, chain) == herorig::Verdict::NotAHead);

    Child(chain);
    chain[12][2] = 170.0f;  // something of the chain well over joint 18
    Check("joint 18 not at the top of the chain",
          herorig::Check(420, chain) == herorig::Verdict::NotAHead);

    Child(chain);
    for (uint32_t joint = 0; joint < herorig::kChain; ++joint) {
        chain[joint][2] -= 40.0f;  // crouched: everything lower
    }
    chain[18][2] = 91.0f;
    Check("a crouched child still has a head",
          herorig::Check(420, chain) == herorig::Verdict::Head);
    Check("each verdict has a name",
          herorig::VerdictName(herorig::Verdict::NotAHead)[0] != '?' &&
              herorig::VerdictName(herorig::Verdict::Head)[0] != '?');
}

// The ping-pong of 2026-12-10: an enemy's 650-joint job on a dead world's palette.
void FilterChecks() {
    using herorig::Use;
    {
        herorig::RigFilter f;
        bool flipped = false;
        uint64_t t = 1000;
        for (int i = 0; i < 400; ++i, t += 5) {
            bool changed = false;
            const Use use = f.Note(i % 2 ? 650 : herorig::kGrownJoints, t, true, &changed);
            flipped = flipped || changed;
            if (i % 2 && use != Use::Ignore) flipped = true;
        }
        Check("655 and 650 alternating: the grown Jin, never a flip",
              !flipped && f.state == Use::Grown);
        Check("the 650s were counted as ignored", f.ignored == 200);
    }
    {
        herorig::RigFilter f;
        bool foreign = false;
        uint64_t t = 1000;
        for (int i = 0; i < 400; ++i, t += 5) {
            foreign = foreign ||
                      f.Note(i % 2 ? herorig::kYoungJoints : herorig::kGrownJoints, t, true) ==
                          Use::Foreign;
        }
        Check("655 and young Jin's 634 in the same frames: the grown Jin wins",
              !foreign && f.state == Use::Grown);
    }
    {
        herorig::RigFilter f;
        uint64_t t = 1000;
        for (int i = 0; i < 50; ++i, t += 16) f.Note(herorig::kGrownJoints, t, true);
        t += 3000;  // the load into the flashback
        int firstForeign = -1;
        for (int i = 0; i < 100; ++i, t += 16) {
            if (f.Note(herorig::kYoungJoints, t, true) == Use::Foreign && firstForeign < 0) {
                firstForeign = i;
            }
        }
        Check("a real flashback (634 only) switches to young Jin", f.state == Use::Foreign);
        Check("only after a steady run", firstForeign == herorig::kForeignJobs - 1);
        bool changed = false;
        Check("the grown Jin back at once",
              f.Note(herorig::kGrownJoints, t, true, &changed) == Use::Grown && changed);
    }
    {
        herorig::RigFilter f;
        uint64_t t = 1000;
        for (int i = 0; i < 100; ++i, t += 16) f.Note(herorig::kYoungJoints, t, true);
        Check("young Jin from the first image (no grown Jin before) switches too",
              f.state == Use::Foreign);
    }
    {
        herorig::RigFilter f;
        uint64_t t = 1000;
        for (int i = 0; i < 100; ++i, t += 16) f.Note(herorig::kYoungJoints, t, false);
        Check("after the spirit start's stamp, no young Jin", f.state == Use::Grown);
    }
    {
        herorig::RigFilter f;
        uint64_t t = 1000;
        for (int i = 0; i < 100; ++i, t += 16) f.Note(650, t, true);
        Check("an enemy's rig alone is never Jin", f.state == Use::Grown);
    }
    {
        herorig::RigFilter f;
        uint64_t t = 1000;
        f.Note(herorig::kGrownJoints, t, true);
        t += 1000;
        for (int i = 0; i < herorig::kForeignJobs - 1; ++i, t += 16) {
            f.Note(herorig::kYoungJoints, t, true);
        }
        f.Note(herorig::kGrownJoints, t, true);
        t += 1000;
        f.Note(herorig::kYoungJoints, t, true);
        Check("a grown Jin's job breaks the run", f.state == Use::Grown);
    }
}

void PaletteChecks() {
    using Change = herorig::PaletteRing::Change;
    herorig::PaletteRing ring;
    uint64_t t = 1000;
    int forgotten = -1;
    Check("the first palette: a new pawn", ring.Remember(0xA0, 0x1000, t) == Change::NewPawn);
    Check("seen again: known", ring.Remember(0xA0, 0x1000, t + 16) == Change::Known);
    // Two buffers the game alternates, both seen every image: both stay.
    for (int i = 0; i < 200; ++i) {
        t += 8;
        ring.Remember(0xA0, i % 2 ? 0x2000 : 0x1000, t);
    }
    Check("two alternating buffers stay", ring.Holds(0x1000) && ring.Holds(0x2000));
    // Five world loads with the same pawn: only the newest palette is held after each.
    for (uintptr_t world = 1; world <= 5; ++world) {
        t += 2800;  // the warp: the old palette is not seen
        const uintptr_t palette = 0x10000 * (world + 1);
        ring.Remember(0xA0, palette, t, &forgotten);
        ring.Remember(0xA0, palette, t + 16);
        bool onlyNew = ring.Holds(palette);
        for (uintptr_t old = 1; old < world; ++old) {
            onlyNew = onlyNew && !ring.Holds(0x10000 * (old + 1));
        }
        Check("after a load only the new palette is held", onlyNew && !ring.Holds(0x1000));
    }
    Check("the load forgot the old one", forgotten == 1);
    t += 16;
    Check("another pawn empties the ring", ring.Remember(0xB0, 0x9000, t, &forgotten) ==
                                                   Change::NewPawn &&
                                               forgotten == 1 && ring.Holds(0x9000) &&
                                               !ring.Holds(0x60000));
    Check("a null palette is never held", !ring.Holds(0));
}

void FreezeChecks() {
    using freeze::Prompt;
    {
        Prompt prompt;
        freeze::Output out = prompt.Update(1.0f, true, 0.1f, 1000);
        Check("running time: nothing", !out.frozen && !out.pressX && !out.started);
        out = prompt.Update(0.0f, true, 0.1f, 2000);
        Check("stopped, not yet settled", !out.frozen && !out.started);
        out = prompt.Update(0.0f, true, 0.1f, 2000 + freeze::kSettleMs);
        Check("stopped and settled: frozen", out.frozen && out.started && !out.pressX);
        out = prompt.Update(0.0f, true, 0.2f, 2600);
        Check("started only once", out.frozen && !out.started);
        out = prompt.Update(0.0f, true, 2.0f, 2700);
        Check("a swing presses X", out.pressX && out.swung);
        out = prompt.Update(0.0f, true, 2.5f, 2750);
        Check("X held, the same swing does not count twice", out.pressX && !out.swung);
        out = prompt.Update(0.0f, true, 2.5f, 2700 + freeze::kPressMs);
        Check("X let go after its time", !out.pressX);
        out = prompt.Update(0.0f, true, 2.5f, 3000);
        Check("still fast: no second press", !out.pressX && !out.swung);
        out = prompt.Update(0.0f, true, 0.2f, 3100);
        Check("slowed: armed again", !out.pressX);
        out = prompt.Update(0.0f, true, 1.8f, 3200);
        Check("a second swing", out.pressX && out.swung);
        out = prompt.Update(1.0f, true, 1.8f, 3300);
        Check("time runs again: nothing, no X", !out.frozen && !out.pressX);
    }
    {
        Prompt prompt;
        prompt.Update(0.0f, false, 0.1f, 1000);
        const freeze::Output out = prompt.Update(0.0f, false, 2.0f, 5000);
        Check("a menu (no play): never frozen", !out.frozen && !out.pressX);
    }
    {
        Prompt prompt;
        prompt.Update(0.0f, true, 2.0f, 1000);
        freeze::Output out = prompt.Update(0.0f, true, 2.0f, 1000 + freeze::kSettleMs);
        Check("a swing under way when it stopped does not count", out.frozen && !out.pressX);
        out = prompt.Update(0.0f, true, 0.1f, 1700);
        out = prompt.Update(0.0f, true, 2.0f, 1800);
        Check("after slowing it does", out.pressX);
    }
    {
        Prompt prompt;
        prompt.Update(NAN, true, 2.0f, 1000);
        const freeze::Output out = prompt.Update(NAN, true, 2.0f, 9000);
        Check("an unknown time scale: nothing", !out.frozen);
    }
    {
        Prompt prompt;
        prompt.Update(0.0f, true, NAN, 1000);
        freeze::Output out = prompt.Update(0.0f, true, NAN, 2000);
        Check("frozen without a tracked hand", out.frozen && !out.pressX);
        out = prompt.Update(0.0f, true, 0.1f, 2100);
        out = prompt.Update(0.0f, true, 2.0f, 2200);
        Check("the hand back: a swing still presses", out.pressX);
    }
    {
        Prompt prompt;
        prompt.Update(0.0f, true, 0.1f, 1000);
        prompt.Update(0.0f, true, 0.1f, 2000);
        prompt.Update(1.0f, true, 0.1f, 2100);
        const freeze::Output out = prompt.Update(0.0f, true, 0.1f, 2200);
        Check("a new stop settles again", !out.frozen);
    }
    const float a[3] = {0.0f, 0.0f, 0.0f}, b[3] = {0.03f, 0.04f, 0.0f};
    Check("speed", std::fabs(freeze::Speed(a, b, 50) - 1.0f) < 1.0e-4f);
    Check("speed with no time", std::isnan(freeze::Speed(a, b, 0)));
}

}  // namespace

// The role map (RigMap.h) on a rig built like the heroine's: the 83 roles at her numbers (4 foot
// helpers she has none of), 511 more of his names elsewhere, her 68 own joints after her head (her
// face), his 65 own (the 4 helpers and 61 of his face) nowhere.
struct Rigs {
    std::vector<uint64_t> his, hers;
};
Rigs MakeRigs() {
    namespace ap = appearance;
    Rigs r;
    r.his.resize(rigmap::kJin);
    for (uint32_t i = 0; i < rigmap::kJin; ++i) r.his[i] = 0x5000000ull + i;
    std::vector<bool> role(rigmap::kJin, false);
    for (const ap::Role& x : ap::kRoles) {
        r.his[x.jin] = x.hash;
        role[x.jin] = true;
    }
    r.hers.assign(ap::kHeroineJoints, 0);
    std::vector<bool> used(ap::kHeroineJoints, false);
    for (const ap::Role& x : ap::kRoles) {
        if (x.heroine < 0) continue;
        r.hers[x.heroine] = x.hash;
        used[x.heroine] = true;
    }
    for (uint32_t j = 17; j < 17 + 68; ++j) {
        r.hers[j] = 0x9000000ull + j;  // her own (her face)
        used[j] = true;
    }
    int hisOnly = 0;
    uint32_t next = 0;
    for (uint32_t i = 0; i < rigmap::kJin; ++i) {
        if (role[i]) continue;
        if (i >= 19 && hisOnly < 61) {
            ++hisOnly;  // his own (his face)
            continue;
        }
        while (next < ap::kHeroineJoints && used[next]) ++next;
        if (next >= ap::kHeroineJoints) break;
        r.hers[next] = r.his[i];
        used[next] = true;
    }
    return r;
}

void Translation(float* m, float x, float y, float z) {
    std::memset(m, 0, 16 * sizeof(float));
    m[0] = m[5] = m[10] = m[15] = 1.0f;
    m[12] = x;
    m[13] = y;
    m[14] = z;
}

bool Near3(const float* a, float x, float y, float z) {
    return std::fabs(a[0] - x) < 1e-3f && std::fabs(a[1] - y) < 1e-3f && std::fabs(a[2] - z) < 1e-3f;
}

void RigMapChecks() {
    namespace ap = appearance;
    const Rigs r = MakeRigs();
    rigmap::Map m;
    Check("map: built", rigmap::Build(r.his.data(), rigmap::kJin, r.hers.data(), ap::kHeroineJoints, &m));
    Check("map: 590 shared, 65 his own, 68 hers", m.shared == 590 && m.hisOnly == 65 && m.itsOnly == 68);
    Check("map: every needed role (the 4 foot helpers optional), many elsewhere",
          m.kind == ap::RigKind::Remapped && m.missing == 0 && m.moved > 70);
    Check("map: usable", rigmap::Usable(m));
    // The early read's check (fix/heroine-body): a rig's names, not zeros or repeats.
    Check("names: his rig's names look valid", rigmap::NamesLookValid(r.his.data(), rigmap::kJin));
    {
        std::vector<uint64_t> bad(r.his.begin(), r.his.end());
        bad[10] = 0;
        Check("names: a zero is not a rig", !rigmap::NamesLookValid(bad.data(), rigmap::kJin));
        bad[10] = bad[11];
        Check("names: a repeat is not a rig", !rigmap::NamesLookValid(bad.data(), rigmap::kJin));
        Check("names: none is not a rig", !rigmap::NamesLookValid(nullptr, 0));
    }
    {
        // tsushimavr_rig.txt: his names kept between starts.
        const std::vector<uint64_t> his(r.his.begin(), r.his.end());
        const uint64_t exe = 0x6630C1D402A50000ull;
        const std::string text = rigmap::RigFileText(his, exe);
        std::vector<uint64_t> got;
        const char* why = "";
        Check("rig file: read back", rigmap::RigFileRead(text, exe, &got, &why) && got == his);
        Check("rig file: another build's is not used", !rigmap::RigFileRead(text, exe + 1, &got, &why) && got.empty() && *why);
        std::string cut = text.substr(0, text.size() / 2);
        Check("rig file: cut short", !rigmap::RigFileRead(cut, exe, &got, &why));
        std::string changed = text;
        changed[text.size() / 2] = changed[text.size() / 2] == '1' ? '2' : '1';
        Check("rig file: changed", !rigmap::RigFileRead(changed, exe, &got, &why));
        Check("rig file: empty or something else", !rigmap::RigFileRead("", exe, &got, &why) &&
                                                       !rigmap::RigFileRead("hello", exe, &got, &why));
        std::vector<uint64_t> twice = his;
        twice[5] = twice[6];
        Check("rig file: names that are not a rig's", !rigmap::RigFileRead(rigmap::RigFileText(twice, exe), exe, &got, &why));
    }
    Check("map: her R hand at his number", m.fromJin[561] == 582 && m.toJin[582] == 561);
    Check("map: her face follows her head", m.follows[17] == 16 && m.follows[84] == 16 && m.follows[16] == -1);
    Check("map: his own stand-ins are shared joints", m.fromJin[m.standIn[20]] >= 0 && m.standIn[18] == 18);
    // His numbers on her palette, for the readers outside the pose hook (GrassTouchGame.cpp's arms,
    // CameraProbe.cpp's head fallback: RigMapGame.h WornJoint).
    Check("worn: his R hand is her 582, his head her 16", rigmap::WornOf(m, 561) == 582 && rigmap::WornOf(m, 18) == 16);
    Check("worn: one of his own joints is her joint for its stand-in",
          rigmap::WornOf(m, 20) == m.fromJin[m.standIn[20]] && rigmap::WornOf(m, 20) >= 0);
    Check("worn: the root's -1 and numbers past his rig unchanged",
          rigmap::WornOf(m, -1) == -1 && rigmap::WornOf(m, 700) == 700);
    {
        rigmap::Map own;
        rigmap::Build(r.his.data(), rigmap::kJin, r.his.data(), rigmap::kJin, &own);
        bool same = true;
        for (int i = 0; i < static_cast<int>(rigmap::kJin); ++i) same = same && rigmap::WornOf(own, i) == i;
        Check("worn: on his own rig every joint is itself", same);
    }
    // The weapons' joints (WeaponJoint.h, the owner 2026-12-18: the katana and the tanto broke on her
    // rig): his numbers written into a thing on her rig go to her joints of the same names, and a
    // thing's number read on her rig comes back as his.
    {
        Check("weapons: the scabbard 592 is her 606, the sheath 594 her 608",
              weapons::WornFor(&m, 592) == 606u && weapons::WornFor(&m, 594) == 608u);
        Check("weapons: prop 1 637 is her 639, prop 2 639 her 641",
              weapons::WornFor(&m, 637) == 639u && weapons::WornFor(&m, 639) == 641u);
        Check("weapons: the back 5 is her 4, the hands 513/561 her 543/582",
              weapons::WornFor(&m, 5) == 4u && weapons::WornFor(&m, 513) == 543u && weapons::WornFor(&m, 561) == 582u);
        Check("weapons: read back, her 606/608/639/641/4 are his 592/594/637/639/5",
              weapons::HisFor(&m, 606) == 592u && weapons::HisFor(&m, 608) == 594u && weapons::HisFor(&m, 639) == 637u &&
                  weapons::HisFor(&m, 641) == 639u && weapons::HisFor(&m, 4) == 5u);
        // The bug itself: his numbers on her rig are other bones (a finger, her prop 1).
        Check("weapons: her 592 is not his scabbard, her 639 not his prop 2",
              weapons::HisFor(&m, 592) != 592u && weapons::HisFor(&m, 639) != 639u);
        bool all = true, round = true;
        for (const weapons::Named& j : weapons::kJoints) {
            bool missing = true;
            const uint32_t worn = weapons::WornFor(&m, j.his, &missing);
            all = all && !missing && m.fromJin[j.his] >= 0;
            round = round && weapons::HisFor(&m, worn) == j.his;
        }
        Check("weapons: every weapon joint found on her rig by name", all);
        Check("weapons: every weapon joint goes there and back", round);
        bool every = true;
        for (uint32_t i = 0; i < rigmap::kJin; ++i) {
            if (m.fromJin[i] >= 0) every = every && weapons::HisFor(&m, weapons::WornFor(&m, i)) == i;
        }
        Check("weapons: every shared joint goes there and back", every);
        // Her own joint (her face, 17): read as one of hers, matching none of his; written back as itself.
        const uint32_t own = weapons::HisFor(&m, 17);
        Check("weapons: her own joint reads as none of his, and goes back as itself",
              own >= static_cast<uint32_t>(rigmap::kOwnBase) && weapons::WornFor(&m, own) == 17u);
        Check("weapons: on no joint (0xFFFFFFFF) and past her rig unchanged",
              weapons::HisFor(&m, 0xFFFFFFFFu) == 0xFFFFFFFFu && weapons::WornFor(&m, 0xFFFFFFFFu) == 0xFFFFFFFFu &&
                  weapons::HisFor(&m, 700) == 700u && weapons::WornFor(&m, 700) == 700u);
        Check("weapons: no map (his own rig): every number itself",
              weapons::WornFor(nullptr, 637) == 637u && weapons::HisFor(nullptr, 639) == 639u &&
                  weapons::WornFor(nullptr, 0xFFFFFFFFu) == 0xFFFFFFFFu);
        rigmap::Map own2;
        rigmap::Build(r.his.data(), rigmap::kJin, r.his.data(), rigmap::kJin, &own2);
        bool same = true;
        for (const weapons::Named& j : weapons::kJoints) {
            same = same && weapons::WornFor(&own2, j.his) == j.his && weapons::HisFor(&own2, j.his) == j.his;
        }
        Check("weapons: on his own rig mapped, every weapon joint itself", same);
        // A rig without a name for his scabbard: his number back, said missing (the caller logs it).
        std::vector<uint64_t> noScabbard = r.hers;
        noScabbard[606] = 0x66;
        rigmap::Map ns;
        rigmap::Build(r.his.data(), rigmap::kJin, noScabbard.data(), ap::kHeroineJoints, &ns);
        bool missing = false;
        const uint32_t got = weapons::WornFor(&ns, 592, &missing);
        Check("weapons: a weapon joint the rig has no name for: stood in, not missing",
              !missing && got == static_cast<uint32_t>(rigmap::WornOf(ns, 592)) && ns.fromJin[592] < 0);
    }

    std::vector<float> hers(ap::kHeroineJoints * 16), copy(rigmap::kJin * 16), before;
    for (uint32_t j = 0; j < ap::kHeroineJoints; ++j) {
        Translation(&hers[j * 16], static_cast<float>(j), 2.0f * j, 3.0f * j);
    }
    rigmap::Gather(m, hers.data(), copy.data());
    Check("gather: her R hand (582) at his 561", Near3(&copy[561 * 16 + 12], 582.0f, 1164.0f, 1746.0f));
    Check("gather: her head (16) at his 18", Near3(&copy[18 * 16 + 12], 16.0f, 32.0f, 48.0f));
    before = copy;
    // The body code's edit: the head turned 90 degrees about z and moved 10 cm forward.
    float* head = &copy[18 * 16];
    const float hx = head[12], hy = head[13], hz = head[14];
    float turned[16] = {0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1, 0, hx + 10.0f, hy, hz, 1};
    std::memcpy(head, turned, sizeof(turned));
    Translation(&copy[561 * 16], 1.0f, 2.0f, 3.0f);  // the hand put somewhere
    const std::vector<float> herBefore = hers;
    const int moved = rigmap::Scatter(m, before.data(), copy.data(), hers.data());
    Check("scatter: the shared joints back at her numbers",
          Near3(&hers[582 * 16 + 12], 1.0f, 2.0f, 3.0f) && Near3(&hers[16 * 16 + 12], hx + 10.0f, hy, hz));
    // Her face joint 20 was 4 cm (x), 8 (y), 12 (z) from her head: now turned with it and moved.
    const float* face = &hers[20 * 16];
    Check("scatter: her own joints moved with the head (68)", moved == 68 &&
                                                                 Near3(face + 12, hx + 10.0f - 8.0f, hy + 4.0f, hz + 12.0f) &&
                                                                 std::fabs(face[1] - 1.0f) < 1e-4f);
    Check("scatter: a joint of hers far from the edit kept",
          std::memcmp(&hers[0], &herBefore[0], 16 * sizeof(float)) == 0);

    // Her blocks (kHeroineBlocks): her own joints follow the innermost block's joint. Her last
    // joint (657) a helper of her own under her chest, a twist joint of her own in her forearm.
    {
        std::vector<uint64_t> withHelpers = r.hers;
        withHelpers[657] = 0x9900001ull;
        withHelpers[538] = 0x9900002ull;
        rigmap::Map b, n;
        rigmap::Build(r.his.data(), rigmap::kJin, withHelpers.data(), ap::kHeroineJoints, &b, rigmap::kHeroineBlocks,
                      rigmap::kHeroineBlockCount);
        rigmap::Build(r.his.data(), rigmap::kJin, withHelpers.data(), ap::kHeroineJoints, &n);
        Check("blocks: her 657 follows her chest (8), her twist her forearm (537), her face her head (16)",
              b.follows[657] == 8 && b.follows[538] == 537 && b.follows[40] == 16 && b.byBlock == 70);
        Check("blocks: without them, the nearest shared joint before", n.follows[657] == 656 && n.byBlock == 0 &&
                                                                          n.follows[538] == 537);
        Check("blocks: still usable", rigmap::Usable(b));
        bool valid = true;
        for (const rigmap::Block& x : rigmap::kHeroineBlocks) {
            bool role = false;
            for (const ap::Role& y : ap::kRoles) role = role || y.heroine == x.joint;
            valid = valid && role && x.ranges[0].first == x.joint && x.ranges[0].last < 658;
        }
        Check("blocks: each a role's joint, its subtree from it", valid);
    }

    // His own rig: every joint at its own number.
    rigmap::Map self;
    rigmap::Build(r.his.data(), rigmap::kJin, r.his.data(), rigmap::kJin, &self);
    Check("map: his own rig is his", self.kind == ap::RigKind::Jin && self.shared == 655 && rigmap::Usable(self));
    // A rig without her L hand: refused.
    std::vector<uint64_t> handless = r.hers;
    handless[543] = 0x77;
    rigmap::Map no;
    rigmap::Build(r.his.data(), rigmap::kJin, handless.data(), ap::kHeroineJoints, &no);
    Check("map: a needed role missing is not usable", no.kind == ap::RigKind::Partial && !rigmap::Usable(no));
    Check("map: his table not 655, nothing", !rigmap::Build(r.his.data(), 650, r.hers.data(), 658, &no) &&
                                                 !rigmap::Usable(no));

    // The filter: her jobs the body's only while her rig is mapped.
    using herorig::Use;
    herorig::RigFilter f;
    bool changed = false;
    Check("filter: her 658 ignored without the map", f.Note(658, 1000, false) == Use::Ignore);
    Check("filter: her 658 the body's with it", f.Note(658, 1016, false, &changed, 658) == Use::Mapped && changed &&
                                                    f.state == Use::Mapped);
    Check("filter: the grown Jin's still his", f.Note(herorig::kGrownJoints, 1032, false, nullptr, 658) == Use::Grown);
    Check("filter: an enemy's 650 still ignored", f.Note(650, 1048, false, nullptr, 658) == Use::Ignore);
    Check("filter: never a map of 655 or 634", f.Note(634, 1064, true, nullptr, 634) != Use::Mapped &&
                                                   f.Note(herorig::kGrownJoints, 1080, true, nullptr, 655) == Use::Grown);
}

int main() {
    RigChecks();
    RigMapChecks();
    FilterChecks();
    PaletteChecks();
    FreezeChecks();
    std::printf("hero_rig_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
