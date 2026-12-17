// Offline checks for a held shield's sounds (src/game/ShieldSound.h, shield_sounds.txt, and the
// synthesized ones of src/game/ShieldSynth.h): the cues' two hashes against the game's table, which
// of the katana's sounds a contact drops, the file's words, one contact's time, and the thuds (wood:
// low, short, no clipping, no steel in the tail, three takes that differ).
//
//   build\bin\shield_sound_selftest.exe [--write-wavs <dir>]   (writes <dir>\shield_<name>.wav)

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "game/ShieldSound.h"
#include "game/ShieldSynth.h"

namespace ss = tsv::shieldsound;
namespace syn = tsv::shieldsynth;
namespace js = tsv::jutsusynth;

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

// The rows of init_sound.sprig's cue table for these names (the cue, then its Wwise event).
void TestHashes() {
    struct Row {
        const char* name;
        uint64_t cue;
        uint32_t event;
    };
    const Row rows[] = {
        {"wpn_shield_heavy_block", 0x861FA0764376F6B7ull, 0x999EE35Cu},
        {"wpn_mongol_shield_block", 0x405CB95DEB7E0D16ull, 0xA8907349u},
        {"wpn_mongol_buckler_block", 0x0FA3EA75A6A8A015ull, 0x9E4D7EFCu},
        {"wpn_mongol_shield_attack_impact", 0xEABE652F42F6DDE4ull, 0xDB5187B7u},
        {"wpn_shield_heavy_attack_impact", 0xC82F85F39AECA065ull, 0x32D11F82u},
        {"wpn_hero_katana_block", 0xD06F4DD01FABA21Bull, 0xBB556D78u},
        {"wpn_hero_katana_hit_flesh", 0x36A073AD1238A54Eull, 0x6C55FDCFu},
    };
    for (const Row& r : rows) {
        Check(r.name, ss::NameHash(r.name) == r.cue && ss::EventHash(r.name) == r.event);
    }
    for (const ss::Steel& s : ss::kSteel) {
        Check("a katana cue found by both hashes",
              ss::SteelOf(ss::NameHash(s.name)) == &s && ss::SteelOfEvent(ss::EventHash(s.name)) == &s);
        Check("a katana cue is for a guard or a bash", s.guard || s.bash);
    }
    for (int s = 0; s < ss::kShields; ++s) {
        for (int e = 0; e < ss::kEvents; ++e) {
            const char* name = ss::CueName(static_cast<ss::Shield>(s), static_cast<ss::Event>(e));
            Check("a shield's cue is none of the katana's", *name && !ss::SteelOf(ss::NameHash(name)));
            Check("a shield's cue has its name for the log", ss::NameOf(ss::NameHash(name)) != nullptr);
        }
    }
    Check("the shields by their names", ss::ShieldOf("an enemy's tall shield") == ss::Shield::Tall &&
                                            ss::ShieldOf("an enemy's round shield") == ss::Shield::Round &&
                                            ss::ShieldOf("an enemy's buckler") == ss::Shield::Buckler &&
                                            ss::ShieldOf(nullptr) == ss::Shield::Round);
}

void TestDrops() {
    const ss::Settings s = ss::Parse(true, "");
    const auto cue = [](const char* n) { return ss::NameHash(n); };
    using E = ss::Event;
    Check("a strike met: the katana's block is dropped", ss::Drops(s, E::Block, cue("wpn_hero_katana_block"), false));
    Check("a parry too", ss::Drops(s, E::Counter, cue("wpn_hero_katana_block_counter"), false));
    Check("a strike met: a cut's hit stays", !ss::Drops(s, E::Block, cue("wpn_hero_katana_hit_flesh"), true));
    Check("a bash: the cut's hit is dropped", ss::Drops(s, E::Bump, cue("wpn_hero_katana_hit_flesh"), false));
    Check("an enemy's clash elsewhere stays", !ss::Drops(s, E::Bump, cue("wpn_npc_katana_block"), false) &&
                                                  !ss::Drops(s, E::Block, cue("wpn_npc_katana_block"), true));
    Check("the bashed one's own is dropped", ss::Drops(s, E::Launch, cue("wpn_npc_katana_block"), true));
    Check("a shield's own sounds stay", !ss::Drops(s, E::Bump, cue("wpn_mongol_shield_block_hero"), true) &&
                                            !ss::Drops(s, E::Block, cue("wpn_shield_heavy_block"), true));
    Check("Wwise's door: only the player's own",
          ss::DropsEvent(s, E::Block, ss::EventHash("wpn_hero_katana_block")) &&
              !ss::DropsEvent(s, E::Bump, ss::EventHash("wpn_npc_katana_block")) &&
              !ss::DropsEvent(s, E::Block, ss::EventHash("wpn_mongol_shield_block")));
    const ss::Settings keep = ss::Parse(true, "keep_clash");
    Check("keep_clash drops nothing", !ss::Drops(keep, E::Block, cue("wpn_hero_katana_block"), true) &&
                                          !ss::DropsEvent(keep, E::Block, ss::EventHash("wpn_hero_katana_block")));
    const ss::Settings none = ss::Parse(false, "");
    Check("no file drops nothing", !none.on && !ss::Drops(none, E::Block, cue("wpn_hero_katana_block"), true));
    Check("a whoosh is not the landing", !ss::Lands(ss::SteelOf(cue("wpn_hero_katana_whoosh_block"))) &&
                                             ss::Lands(ss::SteelOf(cue("wpn_hero_katana_block"))) && !ss::Lands(nullptr));
}

void TestWords() {
    const ss::Settings d = ss::Parse(true, "");
    Check("on while the file is there", d.on && d.source == ss::Source::Game && d.volume == ss::kVolumeDefault &&
                                            d.windowMs == ss::kWindowDefault && d.errors == 0);
    const ss::Settings s = ss::Parse(true,
                                     "source both  # a comment\r\nvolume 2\nwindow 10\nbump 0xC82F85F39AECA065\n"
                                     "block wpn_mongol_shield_impact\ndrop fx_blood_spray\nnonsense\nsource\nlaunch 0x\n");
    Check("the words", s.source == ss::Source::Both && s.volume == 1.0f && s.windowMs == 50 && s.drops == 1 &&
                           s.drop[0] == ss::NameHash("fx_blood_spray"));
    Check("three not understood", s.errors == 3);
    Check("a cue by hex or name", ss::CueFor(s, ss::Shield::Round, ss::Event::Bump) == 0xC82F85F39AECA065ull &&
                                      ss::CueFor(s, ss::Shield::Tall, ss::Event::Block) ==
                                          ss::NameHash("wpn_mongol_shield_impact"));
    Check("the rest as it ships", ss::CueFor(s, ss::Shield::Tall, ss::Event::Launch) ==
                                      ss::NameHash("wpn_shield_heavy_attack_impact"));
    Check("a dropped word's cue at the contact only",
          ss::Drops(s, ss::Event::Block, s.drop[0], true) && !ss::Drops(s, ss::Event::Block, s.drop[0], false));
    Check("off", !ss::Parse(true, "off\n").on);
    Check("harder is louder", ss::Power(ss::Event::Bump, 200.0f) < ss::Power(ss::Event::Bump, 600.0f) &&
                                  ss::Power(ss::Event::Launch, 500.0f) > ss::Power(ss::Event::Bump, 500.0f) &&
                                  ss::Power(ss::Event::Launch, 1.0e9f) <= 1.0f &&
                                  std::isfinite(ss::Power(ss::Event::Block, NAN)));
}

void TestContact() {
    ss::Contact c;
    Check("nothing yet", !c.Live(0) && !c.TakeOwed() && !c.EndsAtHit(5, 0));
    c.Open(ss::Event::Counter, 7, 1000, 500);  // the guard asked
    Check("asked: no sound before they meet", c.Live(1400) && !c.Live(1500) && !c.TakeOwed());
    Check("the same strike meets it", c.Same(7, 1200) && !c.Same(8, 1200) && !c.Same(7, 1600));
    Check("a hit before the sound does not end it", !c.EndsAtHit(9, 1200));
    c.Owe();
    Check("met: the sound once", c.TakeOwed() && !c.TakeOwed());
    c.Owe();
    Check("the game's clash after it: not again", !c.TakeOwed());
    Check("another person's cut ends it, his own stagger does not", c.EndsAtHit(9, 1300) && !c.EndsAtHit(7, 1300));
    c.Open(ss::Event::Bump, 7, 2000, 450);
    Check("a bash is no strike met", !c.Same(7, 2100) && c.number == 2 && !c.played);
    c.Owe();
    Check("a bash then a cut on the same one: the cut keeps its sound",
          c.TakeOwed() && !c.EndsAtHit(7, 2005) && c.EndsAtHit(7, 2200));
}

double Energy(const std::vector<float>& b, double from, double to, double low, double high) {
    const size_t a = static_cast<size_t>(from * js::kRate);
    const size_t e = std::min(b.size(), static_cast<size_t>(to * js::kRate));
    double sum = 0.0;
    int n = 0;
    for (double hz = low; hz <= high; hz += (high - low) / 24.0, ++n) {
        double re = 0.0, im = 0.0;
        for (size_t i = a; i < e; ++i) {
            const double t = static_cast<double>(i) / js::kRate;
            re += b[i] * std::cos(js::kTwoPi * hz * t);
            im += b[i] * std::sin(js::kTwoPi * hz * t);
        }
        sum += std::sqrt(re * re + im * im) / static_cast<double>(e - a);
    }
    return sum / n;
}

double Rms(const std::vector<float>& b, double from, double to) {
    double sum = 0.0;
    size_t n = 0;
    for (size_t i = static_cast<size_t>(from * js::kRate); i < b.size() && i < static_cast<size_t>(to * js::kRate); ++i, ++n) {
        sum += static_cast<double>(b[i]) * b[i];
    }
    return n ? std::sqrt(sum / static_cast<double>(n)) : 0.0;
}

void TestSynth() {
    std::vector<float> all[syn::kSounds];
    for (int i = 0; i < syn::kSounds; ++i) {
        const bool bash = i >= syn::kTakes;
        Check("its index", syn::Index(bash, static_cast<uint32_t>(i % syn::kTakes + syn::kTakes)) == i);
        all[i] = syn::Render(bash, static_cast<uint32_t>(i % syn::kTakes));
        const std::vector<float>& b = all[i];
        bool finite = true;
        for (float v : b) finite = finite && std::isfinite(v);
        Check("finite, its length", finite && b.size() == static_cast<size_t>(js::Samples(bash ? syn::kBashS : syn::kThudS)));
        Check("no clipping, no silence", js::Peak(b) <= js::kMostPeak && js::Peak(b) > 0.5f);
        Check("starts and ends quiet", std::fabs(b.front()) < 0.01f && std::fabs(b.back()) < 1.0e-4f);
        Check("a thump: gone by the end", Rms(b, 0.0, 0.08) > 8.0 * Rms(b, bash ? 0.38 : 0.28, 1.0));
        Check("low: wood, not steel", Energy(b, 0.0, 0.15, 50.0, 900.0) > 6.0 * Energy(b, 0.0, 0.15, 2500.0, 6000.0));
        Check("no steel ring after it", Energy(b, 0.06, 0.2, 50.0, 900.0) > 12.0 * Energy(b, 0.06, 0.2, 2500.0, 6000.0));
    }
    for (int i = 0; i < syn::kTakes; ++i) {
        Check("the takes differ", all[i] != all[(i + 1) % syn::kTakes]);
        const std::vector<float>&thud = all[i], &bash = all[syn::kTakes + i];
        Check("the bash is deeper", Energy(bash, 0.0, 0.2, 40.0, 100.0) / Energy(bash, 0.0, 0.2, 150.0, 900.0) >
                                        Energy(thud, 0.0, 0.2, 40.0, 100.0) / Energy(thud, 0.0, 0.2, 150.0, 900.0));
        Check("and longer", Rms(bash, 0.12, 0.2) > Rms(thud, 0.12, 0.2));
    }
}

int WriteWavs(const char* dir) {
    for (int i = 0; i < syn::kSounds; ++i) {
        const bool bash = i >= syn::kTakes;
        char path[512];
        std::snprintf(path, sizeof(path), "%s\\shield_%s%d.wav", dir, bash ? "bash" : "thud", i % syn::kTakes + 1);
        FILE* f = nullptr;
        if (fopen_s(&f, path, "wb") != 0 || !f) {
            std::printf("cannot write %s\n", path);
            return 1;
        }
        const std::string w = js::Wav(syn::Render(bash, static_cast<uint32_t>(i % syn::kTakes)));
        std::fwrite(w.data(), 1, w.size(), f);
        std::fclose(f);
        std::printf("wrote %s\n", path);
    }
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc == 3 && std::strcmp(argv[1], "--write-wavs") == 0) return WriteWavs(argv[2]);
    TestHashes();
    TestDrops();
    TestWords();
    TestContact();
    TestSynth();
    std::printf("shield_sound_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
