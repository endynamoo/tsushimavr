// Offline checks for LOD flicker (src/game/LodFlicker.h, docs/LOD-FLICKER.md):
// 1. Its words in native_stereo.txt (lod_hold= and lod_probe= off by default).
// 2. The lazy origin (lod_hold=): sway inside the band holds still, walking drags it, a jump snaps.
// 3. The flip table: a first look, the same verdict, a change, a change back within a second
//    (a flip), a stale thing starting over, the window's summary, a full table.
// 4. The sway tally: path, net and back and forth.
// 5. The places on a made image (refused with a byte changed or a call moved), and on the game's
//    exe when it is there (argument 1, TSUSHIMAVR_GAME_EXE, or Steam's folder).

#define _CRT_SECURE_NO_WARNINGS  // std::getenv

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#include "core/ModSwitches.h"
#include "game/LodFlicker.h"

using namespace tsv::syncstereo;
using namespace tsv::syncstereo::lodflicker;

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

bool Near(double a, double b, double tolerance = 1.0e-3) { return std::fabs(a - b) <= tolerance; }

// --- 1. The words ----------------------------------------------------------------------------------

void TestWords() {
    const Words none = ParseWords(true, "on fallback\nlod_eye=right\n");
    Check("words: lod_hold off by default", none.holdCm == 0.0f);
    Check("words: lod_probe off by default (its cost)", !none.probe && !ParseWords(false, "lod_probe=1").probe && ParseWords(true, "lod_probe=1").probe);
    Check("words: no file, no hold", ParseWords(false, "lod_hold=10").holdCm == 0.0f);
    Check("words: lod_hold=10", ParseWords(true, "on\nlod_hold=10\n").holdCm == 10.0f);
    Check("words: any case, a space, a comment after",
          ParseWords(true, "LOD_HOLD 25 # A/B").holdCm == 25.0f);
    Check("words: clamped to 100", ParseWords(true, "lod_hold=500").holdCm == kHoldMaxCm);
    Check("words: a negative is 0", ParseWords(true, "lod_hold=-3").holdCm == 0.0f);
    Check("words: off is 0", ParseWords(true, "lod_hold=10\nlod_hold=off").holdCm == 0.0f);
    Check("words: not a number leaves it", ParseWords(true, "lod_hold=10\nlod_hold=10cm").holdCm == 10.0f);
    Check("words: no value leaves it", ParseWords(true, "lod_hold").holdCm == 0.0f);
    Check("words: lod_probe=0", !ParseWords(true, "lod_probe=0").probe);
    Check("words: lod_probe back on", ParseWords(true, "lod_probe=0\nlod_probe=on").probe);
    Check("words: a comment line is not a word", ParseWords(true, "# lod_hold=10").holdCm == 0.0f);
    Check("words: a change is seen", !SameWords(ParseWords(true, ""), ParseWords(true, "lod_hold=5")) &&
                                         SameWords(ParseWords(true, "lod_hold=5"), ParseWords(true, "lod_hold 5")));
    // The mode and B11's words read as before from the same text.
    const Settings s = ParseSwitch(true, "on fallback\nlod_hold=10\nlod_probe=0\n");
    Check("words: the switch still reads `on fallback`", s.mode == Mode::On && s.fallback);
}

// --- 2. The lazy origin ------------------------------------------------------------------------------

void TestHold() {
    Hold h;
    float out[3];
    const float a[3] = {1000.0f, 2000.0f, 300.0f};
    HoldStep(&h, a, 10.0f, out);
    Check("hold: the first call is the eye", out[0] == a[0] && out[1] == a[1] && out[2] == a[2]);
    // Sway of 6 cm each way: the origin stays.
    for (int i = 0; i < 20; ++i) {
        const float s[3] = {a[0] + ((i & 1) ? 6.0f : -6.0f), a[1], a[2] + ((i & 2) ? 3.0f : 0.0f)};
        HoldStep(&h, s, 10.0f, out);
        Check("hold: sway inside the band holds still", out[0] == a[0] && out[1] == a[1] && out[2] == a[2]);
    }
    // Walk 100 cm along y: dragged, 10 cm behind.
    const float w[3] = {a[0], a[1] + 100.0f, a[2]};
    HoldStep(&h, w, 10.0f, out);
    Check("hold: walking drags it", Near(out[1], a[1] + 90.0f) && Near(Distance(out, w), 10.0));
    // The same eye again (the second render of a pair) gives the same origin.
    float again[3];
    HoldStep(&h, w, 10.0f, again);
    Check("hold: the same eye, the same origin", again[0] == out[0] && again[1] == out[1] && again[2] == out[2]);
    // Back 5 cm: inside the band, the origin stays.
    const float back[3] = {w[0], w[1] - 5.0f, w[2]};
    HoldStep(&h, back, 10.0f, again);
    Check("hold: a step back inside the band holds", again[1] == out[1]);
    // A jump (a cut, fast travel): taken at once.
    const float far[3] = {w[0] + 5000.0f, w[1], w[2]};
    HoldStep(&h, far, 10.0f, out);
    Check("hold: a jump is taken at once", out[0] == far[0] && out[1] == far[1]);
    // d = 0: the eye itself, and the state follows it.
    const float z[3] = {far[0] + 3.0f, far[1], far[2]};
    HoldStep(&h, z, 0.0f, out);
    Check("hold: 0 is the eye", out[0] == z[0]);
    const float z2[3] = {z[0] + 3.0f, z[1], z[2]};
    HoldStep(&h, z2, 10.0f, out);
    Check("hold: turned on, it starts at the eye it had", out[0] == z[0]);
}

// --- 3. The flip table -------------------------------------------------------------------------------

void TestFlips() {
    auto t = std::make_unique<FlipTable<64>>();
    const uint64_t k = EntryKey(0x1234560000ull, 7);
    Check("flips: a first look", t->Note(k, true, 100, 50000) == Visit::kFirst);
    Check("flips: the same verdict", t->Note(k, true, 100, 50010) == Visit::kSame);  // the right render
    Check("flips: the same next tick", t->Note(k, true, 101, 50040) == Visit::kSame);
    Check("flips: a first change is not a flip", t->Note(k, false, 102, 50070) == Visit::kChange);
    Check("flips: back within a second is a flip", t->Note(k, true, 103, 50400) == Visit::kFlip);
    Check("flips: and again", t->Note(k, false, 104, 50900) == Visit::kFlip);
    Check("flips: a change after a steady second is not", t->Note(k, true, 105, 52000) == Visit::kChange);
    Check("flips: not looked at for 3 ticks starts over", t->Note(k, false, 109, 52100) == Visit::kStale);
    Check("flips: ... with the verdict it had then", t->Note(k, false, 110, 52130) == Visit::kSame);
    const uint64_t k2 = EntryKey(0x1234560000ull, 8);
    t->Note(k2, true, 110, 52130);
    const FlipWindow w = t->Take();
    Check("flips: the window: two things looked at", w.live == 2);
    Check("flips: the window: one flipped twice", w.flickered == 1 && w.worst == 2);
    const FlipWindow w2 = t->Take();
    Check("flips: the next window starts over", w2.live == 0 && w2.flickered == 0 && w2.worst == 0);
    Check("flips: the clock's wrap", t->Note(k, true, 111, 0x10) == Visit::kChange &&
                                         t->Note(k, false, 112, 0x10 + 200) == Visit::kFlip);
    const uint64_t k3 = EntryKey(0x7770000ull, 1);
    t->Note(k3, true, 0xFFFFFFFFu, 90000);
    Check("flips: the counter's wrap is one tick", t->Note(k3, false, 0, 90030) == Visit::kChange);
    // Different entries of a set, and different sets, are different keys.
    Check("flips: keys differ", EntryKey(0x1000, 1) != EntryKey(0x1000, 2) && EntryKey(0x1000, 1) != EntryKey(0x2000, 1));
    // A full table: the oldest gives way, nothing breaks.
    auto small = std::make_unique<FlipTable<16>>();
    for (uint32_t i = 0; i < 200; ++i) small->Note(EntryKey(0x5000 + i * 0x40, i), (i & 1) != 0, 1000 + i, 7000 + i);
    VerdictTally tally;
    tally.Add(small->Note(EntryKey(0x5000 + 199 * 0x40, 199), false, 1200, 7300));
    Check("flips: a full table keeps the newest", tally.visits == 1 && tally.changes == 1 && tally.flips == 0);
    tally.Add(Visit::kFlip);
    tally.Add(Visit::kSame);
    tally.Add(Visit::kStale);
    Check("flips: the tally", tally.visits == 4 && tally.changes == 2 && tally.flips == 1);
}

// --- 4. The sway tally -------------------------------------------------------------------------------

void TestSway() {
    Sway s;
    const float a[3] = {0.0f, 0.0f, 0.0f};
    s.Add(a, a);
    for (int i = 0; i < 10; ++i) {
        const float p[3] = {(i & 1) ? 4.0f : 0.0f, 0.0f, 0.0f};
        s.Add(p, a);
    }
    Check("sway: path 4 cm a step", Near(s.path, 36.0) || Near(s.path, 40.0));
    Check("sway: the held origin did not move", s.heldPath == 0.0);
    Check("sway: the worst gap", Near(s.worstGap, 4.0));
    Check("sway: net", Near(s.Net(), 4.0));
    const float jump[3] = {9000.0f, 0.0f, 0.0f};
    const double before = s.path;
    s.Add(jump, jump);
    Check("sway: a jump is not a path", s.path == before);
    s.Restart();
    Check("sway: restarted at the last eye", s.started && s.path == 0.0 && s.Net() == 0.0 && s.steps == 0);
}

// --- 5. The places -------------------------------------------------------------------------------------

struct Image {
    uint32_t base = 0x780000;
    std::vector<uint8_t> bytes = std::vector<uint8_t>(0x400000, 0xCC);
    void Put(uint32_t rva, const char* pattern) {
        size_t i = rva - base;
        for (const char* p = pattern; *p;) {
            while (*p == ' ') ++p;
            if (!*p) break;
            if (p[0] == '?') {
                p += 2;
                ++i;
                continue;
            }
            bytes[i++] = static_cast<uint8_t>(std::strtoul(std::string(p, 2).c_str(), nullptr, 16));
            p += 2;
        }
    }
    void Rel(uint32_t at, uint32_t dispAt, uint32_t size, uint32_t target) {
        const int32_t rel = static_cast<int32_t>(target) - static_cast<int32_t>(at + size);
        std::memcpy(&bytes[at - base + dispAt], &rel, 4);
    }
    const uint8_t* Fetch(uint32_t rva, size_t size) const {
        if (rva < base || rva + size > base + bytes.size()) return nullptr;
        return bytes.data() + (rva - base);
    }
};

Image MadeImage() {
    Image m;
    for (const Piece& g : kPieces) m.Put(g.delta, g.pattern);
    m.bytes[0x785742 - m.base] = 0xE8;
    m.Rel(0x785742, 1, 5, kOcclusionObject);
    m.bytes[0x785756 - m.base] = 0xE8;
    m.Rel(0x785756, 1, 5, kOcclusionTest);
    m.Rel(kWalkEntry + 4, 2, 6, kFrameCounter);
    return m;
}

void TestPlaces() {
    // The made image reaches +0xB02150 only by its rel32; the frame counter lies outside it.
    const Image m = MadeImage();
    const auto f = [&](uint32_t rva, size_t size) { return m.Fetch(rva, size); };
    Check("places: a made image", CheckPlaces(f));
    Image other = MadeImage();
    other.bytes[0x78579A + 3 - other.base] = 0x80;  // +0x880 at the walk
    const auto fo = [&](uint32_t rva, size_t size) { return other.Fetch(rva, size); };
    Check("places: another culling position at the walk refused", !CheckPlaces(fo));
    Image job = MadeImage();
    job.bytes[0x9E6388 + 3 - job.base] = 0xC0;  // +0x8C0 at the job
    const auto fj = [&](uint32_t rva, size_t size) { return job.Fetch(rva, size); };
    Check("places: another origin at the job refused", !CheckPlaces(fj));
    Image call = MadeImage();
    call.Rel(0x785756, 1, 5, kOcclusionTest + 0x10);
    const auto fc = [&](uint32_t rva, size_t size) { return call.Fetch(rva, size); };
    Check("places: another occlusion test refused", !CheckPlaces(fc));
    Image counter = MadeImage();
    counter.Rel(kWalkEntry + 4, 2, 6, kFrameCounter + 4);
    const auto fk = [&](uint32_t rva, size_t size) { return counter.Fetch(rva, size); };
    Check("places: another counter refused", !CheckPlaces(fk));
    Image slot = MadeImage();
    slot.bytes[0x785348 + 4 - slot.base] = 0x58;  // the view kept elsewhere
    const auto fs = [&](uint32_t rva, size_t size) { return slot.Fetch(rva, size); };
    Check("places: the view kept elsewhere refused", !CheckPlaces(fs));
    Check("places: the hooks", kWalkEntry == 0x785A47 && kWalkOcclusion == 0x78575B && kJobOrigin == 0x9E638F);
}

void TestGame(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    const std::vector<uint8_t> exe((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    if (exe.empty()) {
        std::printf("skipped: no game exe at %s\n", path.c_str());
        return;
    }
    FileText text;
    Check("the exe has a .text section", TextOfFile(exe.data(), exe.size(), &text));
    if (!text.data) return;
    if (exe.size() != tsv::modswitch::kPinnedSize) {
        std::printf("skipped: the exe is not the pinned build (%zu bytes)\n", exe.size());
        return;
    }
    const auto fetch = [&](uint32_t rva, size_t size) { return FetchText(text, rva, size); };
    Check("the exe: the proxy walk's and the cull job's places as written", CheckPlaces(fetch));
}

}  // namespace

int main(int argc, char** argv) {
    TestWords();
    TestHold();
    TestFlips();
    TestSway();
    TestPlaces();
    std::string exe = argc > 1 ? argv[1] : "";
    if (exe.empty()) {
        const char* env = std::getenv("TSUSHIMAVR_GAME_EXE");
        exe = env ? env
                  : "C:\\Program Files (x86)\\Steam\\steamapps\\common\\"
                    "Ghost of Tsushima DIRECTOR'S CUT\\GhostOfTsushima.exe";
    }
    TestGame(exe);
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
