#define _CRT_SECURE_NO_WARNINGS  // ShadowDouble.h reads its words with sscanf, as Urami.h does
// Offline checks for Bunshin, the shadow double (src/game/jutsu/ShadowDouble.h; Ghost Host reworked,
// 2026-12-18): ghost_host.txt's words (Ghost Host's old ones ignored), the ranks and two hands, the echoes
// counted one a swing (the swing's other enemies kept out of its echo), a kept echo, the other enemy
// picked, the time and the end, where it stands and flies, its look, its sounds (src/game/JutsuSynth.h)
// and its row of the arts' table (src/game/Jutsu.h).

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "game/Jutsu.h"
#include "game/JutsuSynth.h"
#include "game/SkillTree.h"
#include "game/jutsu/ShadowDouble.h"

namespace sd = tsv::shadowdouble;
namespace js = tsv::jutsusynth;
namespace ju = tsv::jutsu;
namespace flame = tsv::flame;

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

bool Near(float a, float b, float within = 0.01f) { return std::fabs(a - b) <= within; }

void TestWords() {
    const sd::Settings none = sd::Parse(false, "");
    Check("words: no file: on, the defaults", none.on && none.echoes == 0 && none.seconds == 0.0f &&
                                                   Near(none.reachCm, 600.0f) && Near(none.strikes, 1.0f) &&
                                                   none.rank == 1 && none.badLines == 0);
    Check("words: an empty file: the same", sd::Parse(true, "") == none);
    const sd::Settings all =
        sd::Parse(true, "echoes 5\nseconds 12.5\nreach 4\nstrikes 0.5\nrank 3\n# a note\n  \n");
    Check("words: each", all.on && all.echoes == 5 && Near(all.seconds, 12.5f) && Near(all.reachCm, 400.0f) &&
                             Near(all.strikes, 0.5f) && all.rank == 3 && all.badLines == 0);
    Check("words: off", !sd::Parse(true, "off\n").on);
    Check("words: Echoes = 2 (case, '=')", sd::Parse(true, "Echoes = 2\r\n").echoes == 2);
    const sd::Settings bad = sd::Parse(true, "echoes 9\nechoes 2.5\nseconds 1\nreach 30\nstrikes 4\nrank 4\nfly\n");
    Check("words: out of range or unknown: not understood, the defaults kept",
          bad.badLines == 7 && bad.echoes == 0 && bad.seconds == 0.0f && Near(bad.reachCm, 600.0f) &&
              Near(bad.strikes, 1.0f) && bad.rank == 1 && bad.firstBad == "echoes 9");
    Check("words: seconds 0 is by the rank", sd::Parse(true, "seconds 0\n").badLines == 0);
    const sd::Settings old = sd::Parse(true, "visible\ndry\necho 0.6\nmost 6\nper hit 0.1\nattack 0x1234\nsmoke 4\n");
    Check("words: Ghost Host's old words ignored, not bad, not off", old.on && old.oldWords == 7 && old.badLines == 0);
}

void TestRanks() {
    const sd::Settings s;
    const sd::Plan one = sd::PlanFor(s, 1, 1.0f), two = sd::PlanFor(s, 2, 1.0f), three = sd::PlanFor(s, 3, 1.0f);
    Check("ranks: I 3 echoes, 8 s, no stagger", one.echoes == 3 && Near(one.seconds, 8.0f) && !one.stagger);
    Check("ranks: II Kasane 4 echoes, 10 s", two.echoes == 4 && Near(two.seconds, 10.0f) && !two.stagger);
    Check("ranks: III Kage-uchi staggers", three.echoes == 4 && Near(three.seconds, 10.0f) && three.stagger);
    Check("ranks: below 1 is I, above 3 is III", sd::PlanFor(s, 0, 1.0f).rank == 1 && sd::PlanFor(s, 7, 1.0f).rank == 3);
    const float power = ju::PowerOf(ju::Spell::GhostHost, true);
    Check("ranks: two hands one echo more (3 -> 4, 4 -> 5)",
          sd::PlanFor(s, 1, power).echoes == 4 && sd::PlanFor(s, 2, power).echoes == 5);
    Check("ranks: one hand x1", Near(ju::PowerOf(ju::Spell::GhostHost, false), 1.0f));
    const sd::Settings own = sd::Parse(true, "echoes 6\nseconds 5\n");
    const sd::Plan mine = sd::PlanFor(own, 3, 1.0f);
    Check("ranks: the file's echoes and seconds win, III still staggers",
          mine.echoes == 6 && Near(mine.seconds, 5.0f) && mine.stagger);
    Check("ranks: never more than kMostEchoes", sd::PlanFor(sd::Parse(true, "echoes 8\n"), 1, 2.0f).echoes == sd::kMostEchoes);
    Check("ranks: names", std::strcmp(sd::RankName(1), "I") == 0 && std::strcmp(sd::RankName(2), "II Kasane") == 0 &&
                              std::strcmp(sd::RankName(3), "III Kage-uchi") == 0);
}

void TestPick() {
    sd::Foe foes[4] = {{0xA, 100.0f, 0.0f}, {0xB, 300.0f, 0.0f}, {0xC, 0.0f, 450.0f}, {0xD, 700.0f, 0.0f}};
    const uintptr_t struckA[1] = {0xA};
    Check("pick: never the one struck: the next nearest", sd::PickOther(foes, 4, struckA, 1, 600.0f) == 1);
    const uintptr_t struckAB[2] = {0xA, 0xB};
    Check("pick: the swing's others kept out too", sd::PickOther(foes, 4, struckAB, 2, 600.0f) == 2);
    const uintptr_t struckABC[3] = {0xA, 0xB, 0xC};
    Check("pick: nobody else within reach: none", sd::PickOther(foes, 4, struckABC, 3, 600.0f) == -1);
    Check("pick: within a longer reach", sd::PickOther(foes, 4, struckABC, 3, 800.0f) == 3);
    sd::Foe gone[2] = {{0, 50.0f, 0.0f}, {0xE, 200.0f, 0.0f}};
    Check("pick: an empty row (no ally, nobody down) is skipped", sd::PickOther(gone, 2, struckA, 1, 600.0f) == 1);
    Check("pick: nobody listed", sd::PickOther(foes, 0, struckA, 1, 600.0f) == -1);
}

constexpr float kTo[3] = {100.0f, 0.0f, 0.0f}, kHit[3] = {120.0f, 0.0f, 118.0f};

// One echo through: struck, aimed, landed.
void Land(sd::Double* d, uintptr_t on, uint32_t swing, uint64_t at, bool made = true) {
    d->Strike(on, sd::Kind::Blade, swing, at);
    d->Aim(0x99, kTo, kHit);
    d->Resolve(made, at + sd::kLungeMs);
}

void TestEchoes() {
    sd::Plan plan;
    sd::Double d;
    Check("echoes: no double, nothing counted", d.Strike(0xA, sd::Kind::Blade, 1, 100) == sd::Noted::NotUp);
    d.Begin(1000, plan);
    Check("echoes: up with 3 left", d.up() && d.left() == 3 && d.used() == 0);
    Check("echoes: a strike counts", d.Strike(0xA, sd::Kind::Blade, 7, 1100) == sd::Noted::Counted);
    Check("echoes: its swing's next enemy is kept out of it",
          d.Strike(0xB, sd::Kind::Blade, 7, 1110) == sd::Noted::SameSwing && d.pending().struckCount == 2 &&
              d.pending().struck[1] == 0xB);
    Check("echoes: another swing while it flies: busy", d.Strike(0xA, sd::Kind::Blade, 8, 1120) == sd::Noted::Busy);
    Check("echoes: a fist's swing 7 is another swing", d.Strike(0xA, sd::Kind::Fist, 7, 1121) == sd::Noted::Busy);
    Check("echoes: needs its enemy", d.NeedsAim() && !d.Due(2000));
    d.Aim(0x99, kTo, kHit);
    Check("echoes: aimed, not due before the lunge arrives", !d.NeedsAim() && !d.Due(1100 + sd::kLungeMs - 1));
    Check("echoes: due when it arrives", d.Due(1100 + sd::kLungeMs));
    d.Resolve(true, 1100 + sd::kLungeMs);
    Check("echoes: one made, 2 left", d.used() == 1 && d.left() == 2 && !d.pending().on);
    Check("echoes: the same swing again is not a second echo", d.Strike(0xC, sd::Kind::Blade, 7, 1300) == sd::Noted::Again);
    // A kept echo: no other enemy (the game step resolves it unmade).
    Check("echoes: the next swing counts", d.Strike(0xA, sd::Kind::Blade, 9, 1500) == sd::Noted::Counted);
    d.Resolve(false, 1510);
    Check("echoes: kept: none spent", d.used() == 1 && d.left() == 2);
    Check("echoes: a kept swing may try again", d.Strike(0xA, sd::Kind::Blade, 9, 1600) == sd::Noted::Counted);
    d.Aim(0x99, kTo, kHit);
    d.Resolve(true, 1760);
    Land(&d, 0xA, 10, 2000);
    Check("echoes: all three made", d.used() == 3 && d.left() == 0);
    Check("echoes: every echo made: no more", d.Strike(0xA, sd::Kind::Blade, 11, 2300) == sd::Noted::Spent);
    // The end: it waits for the double to come back from the last.
    const uint64_t back = 2000 + sd::kLungeMs + sd::kHoldMs + sd::kReturnMs;
    Check("end: not before it is back", d.EndNow(back - 1, false, false, false) == sd::End::None);
    Check("end: every echo made, once back", d.EndNow(back, false, false, false) == sd::End::Spent);
    d.Finish(back);
    Check("end: finished", !d.up() && d.ended() == back && d.EndNow(back + 1, false, false, false) == sd::End::None);
    Check("end: no strike after it", d.Strike(0xA, sd::Kind::Blade, 12, back + 5) == sd::Noted::NotUp);
}

void TestTime() {
    sd::Plan plan;
    sd::Double d;
    d.Begin(1000, plan);
    Check("time: not yet", d.EndNow(1000 + 7999, false, false, false) == sd::End::None);
    Check("time: 8 s", d.EndNow(1000 + 8000, false, false, false) == sd::End::Time);
    d.Strike(0xA, sd::Kind::Fist, 3, 8900);
    Check("time: a strike not aimed yet does not hold it", d.EndNow(9000, false, false, false) == sd::End::Time);
    d.Aim(0x99, kTo, kHit);
    Check("time: an aimed echo lands first", d.EndNow(9000, false, false, false) == sd::End::None);
    d.Resolve(true, 9060);
    Check("time: then it ends", d.EndNow(9061, false, false, false) == sd::End::Time);
    sd::Plan ten;
    ten.seconds = 10.0f;
    d.Begin(1000, ten);
    Check("time: II's 10 s", d.EndNow(10999, false, false, false) == sd::End::None &&
                                 d.EndNow(11000, false, false, false) == sd::End::Time);
    d.Begin(500, plan);
    Check("end: down first", d.EndNow(600, true, true, true) == sd::End::Off &&
                                 d.EndNow(600, true, true, false) == sd::End::Down &&
                                 d.EndNow(600, false, true, false) == sd::End::Load);
    Check("end: names", std::strcmp(sd::EndName(sd::End::Time), "its time is out") == 0 &&
                            *sd::EndName(sd::End::Spent) && *sd::EndName(sd::End::Down) && !*sd::EndName(sd::End::None));
}

void TestLook() {
    const float feet[3] = {1000.0f, 2000.0f, 50.0f};
    float home[3] = {};
    sd::HomeOf(feet, 0.0f, home);  // facing +X: beside it on +Y, a little behind
    Check("look: home beside the onryo", Near(home[0], 1000.0f - sd::kBackCm) && Near(home[1], 2000.0f + sd::kSideCm) &&
                                             Near(home[2], 50.0f));
    float at[3] = {0.0f, 0.0f, 0.0f};
    const float to[3] = {100.0f, 0.0f, 0.0f};
    sd::Follow(at, to, 0.05f);
    Check("look: follows at its pace", Near(at[0], sd::kFollowCmS * 0.05f));
    float far[3] = {0.0f, 0.0f, 0.0f};
    const float there[3] = {5000.0f, 0.0f, 0.0f};
    sd::Follow(far, there, 0.01f);
    Check("look: from far, there at once (a teleport, a load)", Near(far[0], 5000.0f));
    float strikeTo[3], hit[3];
    const float him[3] = {500.0f, 0.0f, 10.0f}, from[3] = {0.0f, 0.0f, 10.0f};
    sd::StrikePoints(from, him, strikeTo, hit);
    Check("look: it strikes from in front of him, the flash at his chest",
          Near(strikeTo[0], 500.0f - sd::kFrontCm) && Near(hit[2], 10.0f + sd::kChestCm) && Near(hit[0], 480.0f));

    sd::Plan plan;
    sd::Double d;
    float p[3];
    Check("look: nothing before it is called", !d.Place(100, home, p) && d.Shown(100) == 0.0f);
    d.Begin(1000, plan);
    Check("look: fades in", Near(d.Shown(1000 + sd::kAppearMs / 2), 0.5f, 0.02f) && Near(d.Shown(5000), 1.0f));
    Check("look: at home while waiting", d.Place(2000, home, p) && Near(p[0], home[0]) && Near(p[1], home[1]));
    d.Strike(0xA, sd::Kind::Blade, 1, 3000);
    Check("look: a strike not aimed yet: still home", d.Place(3050, home, p) && Near(p[0], home[0]));
    const float lungeTo[3] = {home[0] + 400.0f, home[1], home[2]};
    d.Aim(0x99, lungeTo, hit);
    Check("look: half way through the lunge", d.Place(3000 + sd::kLungeMs / 2, home, p) && Near(p[0], home[0] + 200.0f, 1.0f));
    d.Resolve(true, 3000 + sd::kLungeMs);
    const uint64_t landed = 3000 + sd::kLungeMs;
    Check("look: held at him", d.Place(landed + sd::kHoldMs - 1, home, p) && Near(p[0], lungeTo[0]));
    Check("look: then back home", d.Place(landed + sd::kHoldMs + sd::kReturnMs, home, p) && Near(p[0], home[0]));
    Check("look: its flash kept", d.flash(0).at == landed && Near(d.flash(0).where[2], hit[2]));
    d.Finish(9000);
    Check("look: fades out", Near(d.Shown(9000 + sd::kFadeMs / 2), 0.5f, 0.02f) && d.Shown(9000 + sd::kFadeMs) == 0.0f &&
                                 !d.Place(9000 + sd::kFadeMs, home, p));

    flame::Tongue t[sd::kFigureTongues];
    Check("figure: nothing when not shown", sd::Figure(feet, 0.0f, 0.0f, t) == 0);
    Check("figure: its parts", sd::Figure(feet, 0.0f, 1.0f, t) == sd::kFigureTongues);
    float top = 0.0f;
    bool lit = true;
    for (const flame::Tongue& g : t) {
        top = std::fmax(top, g.at[2] + g.height - feet[2]);
        lit = lit && g.bright > 0.0f && g.radius > 0.0f;
    }
    Check("figure: a person's height (150 to 200 cm), every part lit", top >= 150.0f && top <= 200.0f && lit);
    Check("figure: dimmer as it fades", sd::Figure(feet, 0.0f, 0.5f, t) == sd::kFigureTongues && t[2].bright < 0.5f);
    flame::Tongue f[sd::kFlashTongues];
    Check("flash: shown at once", sd::EchoFlash(hit, 0.0f, f) == sd::kFlashTongues && f[0].bright > 1.0f);
    Check("flash: gone after its time", sd::EchoFlash(hit, static_cast<float>(sd::kFlashMs), f) == 0 &&
                                            sd::EchoFlash(hit, -1.0f, f) == 0);
}

void TestTableAndSounds() {
    const ju::SpellInfo* info = ju::InfoOf(ju::Spell::GhostHost);
    Check("table: the id stays ghost_host", info && std::strcmp(info->id, "ghost_host") == 0);
    Check("table: Bunshin, its kanji, one-word button",
          info && std::strcmp(info->name, sd::kName) == 0 && std::strcmp(info->kanji, sd::kKanji) == 0 &&
              std::strcmp(info->button, "Bunshin") == 0);
    Check("table: 2 Ki by the gate (no longer its own drain)",
          info && Near(info->rule.cost, 2.0f) && !info->rule.selfPays &&
              Near(tsv::ki::DefaultCost(tsv::ki::Ability::GhostHost).ki, 2.0f));
    Check("table: no Jin, no Ghost Host in what the player reads",
          info && !std::strstr(info->says, "Jin") && !std::strstr(info->says, "Ghost Host"));
    Check("table: its cast sound is the double's whoosh", info && info->sound == js::Sound::BunshinAppear &&
                                                              js::CastLike(js::Sound::BunshinAppear));
    bool node = false;
    for (const tsv::skills::Node& n : tsv::skills::kNodes) {
        if (std::strcmp(n.id, "ghost_host") != 0) continue;
        node = std::strcmp(n.name, "Bunshin") == 0 && n.ranks == 3 && std::strcmp(n.rank[1].name, "Kasane") == 0 &&
               std::strcmp(n.rank[2].name, "Kage-uchi") == 0 && n.rank[0].built && n.rank[1].built && n.rank[2].built;
    }
    Check("tree: Bunshin, three ranks (Kasane, Kage-uchi), all built", node);
    // Its sounds: a whoosh, an echo (a second ring 90 ms on), a sigh.
    for (js::Sound s : {js::Sound::BunshinAppear, js::Sound::BunshinEcho, js::Sound::BunshinFade}) {
        const std::vector<float> b = js::Render(s);
        char label[96];
        std::snprintf(label, sizeof(label), "sound %s: heard, not clipping, ends in silence, no loop", js::Name(s));
        Check(label, js::Peak(b) > 0.2f && js::Peak(b) <= js::kMostPeak && std::fabs(b.back()) < 1e-4f &&
                         !js::IsLoop(s));
    }
    const std::vector<float> echo = js::Render(js::Sound::BunshinEcho);
    auto rms = [](const std::vector<float>& b, double from, double to) {
        double sum = 0.0;
        size_t n = 0;
        for (size_t i = static_cast<size_t>(from * js::kRate); i < static_cast<size_t>(to * js::kRate) && i < b.size(); ++i) {
            sum += static_cast<double>(b[i]) * b[i];
            ++n;
        }
        return n ? std::sqrt(sum / static_cast<double>(n)) : 0.0;
    };
    Check("sound echo: its echo rings again at 90 ms (louder just after it than just before)",
          rms(echo, 0.092, 0.11) > 1.3 * rms(echo, 0.07, 0.088));
    const std::vector<float> fade = js::Render(js::Sound::BunshinFade);
    Check("sound fade: a sigh: it swells, then dies", rms(fade, 0.15, 0.3) > 2.0 * rms(fade, 0.8, 0.95));
}

}  // namespace

int main() {
    TestWords();
    TestRanks();
    TestPick();
    TestEchoes();
    TestTime();
    TestLook();
    TestTableAndSounds();
    std::printf("shadow_double_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
