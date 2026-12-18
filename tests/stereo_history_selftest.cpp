// Native stereo, workstream C (src/game/StereoHistory.h, docs/NATIVE-STEREO.md B12-C).
// Its words, the places' bytes on a made image and in the game's exe when it is there, the
// present keying, the pace, the hang guard and eye_size=.

#define _CRT_SECURE_NO_WARNINGS  // getenv
#include "game/StereoHistory.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace tsv::stereohistory;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL: %s\n", what);
    }
}

void TestWords() {
    const Words none = ParseWords("");
    Check(!none.keepLeft && !none.keyFrame && !none.pacePair && !none.eyeSize && !none.hangGuard,
          "no words: all off");
    const Words on = ParseWords("on fallback\nhistory_keep=left\npresent_key frame\nPACE=Pair\n"
                                "eye_size=1\nhang_guard on\n");
    Check(on.keepLeft, "history_keep=left");
    Check(on.keyFrame, "present_key frame");
    Check(on.pacePair, "PACE=Pair (any case)");
    Check(on.eyeSize, "eye_size=1");
    Check(on.hangGuard, "hang_guard on");
    const Words back = ParseWords("history_keep=left\nhistory_keep=off\npresent_key=frame\n"
                                  "present_key=count\npace=pair\npace=present\neye_size=0\n"
                                  "hang_guard=0\n");
    Check(!back.keepLeft && !back.keyFrame && !back.pacePair && !back.eyeSize && !back.hangGuard,
          "the last value wins, each back off");
    const Words odd = ParseWords("history_keep=maybe\n# pace=pair\npace=pair # a note\n"
                                 "  hang_guard = yes  \r\nhistory_cut=right\n");
    Check(!odd.keepLeft, "a value not understood leaves it off");
    Check(odd.pacePair, "a comment after the value");
    Check(odd.hangGuard, "spaces and CR around the key");
    Check(!ParseWords("# history_keep=left").keepLeft, "a commented line is nothing");
    Check(!ParseWords("history_cut=both\ngpu_wait=1\neyes=1").keepLeft,
          "other workstreams' words are not ours");
    Check(Same(ParseWords("pace=pair"), ParseWords("pace pair")), "Same: equal");
    Check(!Same(ParseWords("pace=pair"), ParseWords("")), "Same: differs");
}

// A made image with the places' bytes at their RVAs.
std::vector<uint8_t> MadeImage() {
    std::vector<uint8_t> image(0x1B00000, 0xCC);
    std::memcpy(image.data() + kTaaCopy.check, kTaaCopy.bytes, kTaaCopy.count);
    std::memcpy(image.data() + kPresentId.check, kPresentId.bytes, kPresentId.count);
    const uint8_t inc[6] = {0xFF, 0x05, 0x5D, 0x1F, 0x54, 0x01};
    std::memcpy(image.data() + kTickInc, inc, sizeof(inc));
    return image;
}

void TestPlaces() {
    std::vector<uint8_t> image = MadeImage();
    Found f = CheckPlaces(image.data(), image.size());
    Check(f.taaCopy && f.presentId && f.counter, "made image: every place found");
    Check(kTaaCopy.hook == 0x615212 && kTaaCopy.after == 0x615217, "the skip jumps the 5-byte call");
    Check(Rel32Target(image.data(), image.size(), 0x615212, 5) == kFullScreenCopy,
          "the copy's call goes to +0x7EAC40");
    Check(Rel32Target(image.data(), image.size(), kTickInc, 6) == kFrameCounter,
          "the tick's inc is the frame counter's");
    Check(kTaaCopy.hook >= kTaaCopy.check && kTaaCopy.after <= kTaaCopy.check + kTaaCopy.count,
          "the TAA hook and its skip inside the checked bytes");
    Check(kPresentId.hook >= kPresentId.check &&
              kPresentId.hook + 5 <= kPresentId.check + kPresentId.count,
          "the present hook inside the checked bytes");
    // A moved call: refused.
    image[0x615213] ^= 0x01;
    f = CheckPlaces(image.data(), image.size());
    Check(!f.taaCopy && f.presentId, "a TAA copy calling elsewhere is refused, the rest found");
    image = MadeImage();
    image[kPresentId.check + 4] = 0x05;  // mov edx, 5: another marker
    f = CheckPlaces(image.data(), image.size());
    Check(!f.presentId && f.taaCopy, "another marker is refused");
    image = MadeImage();
    image[kTickInc + 2] = 0x00;
    f = CheckPlaces(image.data(), image.size());
    Check(!f.counter, "an inc of another counter is refused");
    f = CheckPlaces(image.data(), 0x400000);
    Check(!f.taaCopy && !f.presentId && !f.counter, "an image too small: nothing");
    f = CheckPlaces(nullptr, 0);
    Check(!f.taaCopy && !f.presentId && !f.counter, "no image: nothing");
}

void TestOrdinal() {
    PresentOrdinal o;
    Check(o.Next(100) == 0, "the first present of an id: the left eye");
    Check(o.Next(100) == 1, "the second: the right eye");
    Check(o.Next(101) == 0, "a new id starts again");
    Check(o.Next(102) == 0, "a tick without a second render: the next id is a left eye again");
    Check(o.Next(102) == 1, "and its pair's right");
    Check(o.Next(102) == 2, "a third present with one id");
    Check(o.Next(50) == 0, "an id going back starts again");
    o.Reset();
    Check(o.Next(50) == 0, "after a reset");
}

struct V {
    int value = 0;
};

void TestKeyed() {
    KeyedViews<V> k;
    V out;
    Check(!k.Get(10, 0, &out), "nothing kept yet");
    k.Put(10, 0, V{1});
    k.Put(10, 1, V{2});
    k.Put(11, 0, V{3});
    Check(k.Get(10, 0, &out) && out.value == 1, "(10, left)");
    Check(k.Get(10, 1, &out) && out.value == 2, "(10, right)");
    Check(k.Get(11, 0, &out) && out.value == 3, "(11, left)");
    Check(!k.Get(11, 1, &out), "(11, right) not put");
    Check(!k.Get(12, 0, &out), "a frame not put");
    Check(!k.Get(10, 2, &out) && !k.Get(10, -1, &out), "only two eyes");
    Check(k.Newest() == 11, "the newest frame");
    k.Put(10 + KeyedViews<V>::kSlots, 0, V{4});  // the same slot, a newer frame
    Check(!k.Get(10, 0, &out) && !k.Get(10, 1, &out), "a slot taken by a newer frame drops the old");
    Check(k.Get(10 + KeyedViews<V>::kSlots, 0, &out) && out.value == 4, "the newer one kept");
    Check(!k.Get(10 + KeyedViews<V>::kSlots, 1, &out), "its right eye not yet");
    k.Clear();
    k.Put(0xFFFFFFFFu, 0, V{5});
    k.Put(0u, 0, V{6});
    Check(k.Newest() == 0u, "the newest across the counter's wrap");
    k.Clear();
    Check(!k.Get(0u, 0, &out) && k.Newest() == 0, "cleared");

    Check(KeyFor(false, true, 0, true) == Key::Off, "word off: the old way");
    Check(KeyFor(true, false, 0, false) == Key::NoId, "no id on the thread");
    Check(KeyFor(true, true, 2, true) == Key::Extra, "a third present keeps the old way");
    Check(KeyFor(true, true, 1, false) == Key::NoRecord, "no record");
    Check(KeyFor(true, true, 1, true) == Key::Keyed, "keyed");
}

void TestPace() {
    Check(!PaceSkips(false, true, true, 1), "pace=present: every present waits");
    Check(!PaceSkips(true, false, true, 1), "not native pairs: every present waits");
    Check(!PaceSkips(true, true, false, 1), "no id: every present waits");
    Check(!PaceSkips(true, true, true, 0), "the left eye's present waits");
    Check(PaceSkips(true, true, true, 1), "the right eye's goes at once");
    Check(PaceSkips(true, true, true, 2), "a third present too");
    // fix/heroine-body: the cap on the game's thread (frame generation's configure call), no id.
    Check(PaceSkips(true, true, false, 0, true), "the second render's wait on the game's thread goes at once");
    Check(!PaceSkips(true, true, false, 0, false), "the first render's wait on the game's thread waits");
    Check(!PaceSkips(false, true, false, 0, true), "pace=present: the second render waits too");
    Check(!PaceSkips(true, false, false, 0, true), "not native pairs: the second render waits");
}

void TestHang() {
    Check(!Hung(0, 100000), "none running");
    Check(!Hung(1000, 1000 + kHangMs - 1), "under the limit");
    Check(Hung(1000, 1000 + kHangMs), "at the limit");
    Check(!Hung(5000, 4000), "a clock behind the start is not a hang");
    Check(ClearsGuard(false) && !ClearsGuard(true), "hang_guard=1 keeps the guard");
    // fix/ns-hang-jobs: the hang guard, the whole run.
    Check(kHangMs < kHangFallBackMs && kHangFallBackMs < kHangBailOutMs, "guard limits in order");
    Check(HangGuardStep(kHangFallBackMs - 1, false, false) == HangStep::None, "under: nothing");
    Check(HangGuardStep(kHangFallBackMs, false, false) == HangStep::FallBack, "AER at 10 s");
    Check(HangGuardStep(kHangFallBackMs + 5, true, false) == HangStep::None, "AER once");
    Check(HangGuardStep(kHangBailOutMs, true, false) == HangStep::BailOut, "closed at 60 s");
    Check(HangGuardStep(kHangBailOutMs + 1000, false, false) == HangStep::BailOut,
          "a watch held past both limits (a dump being written) bails out");
    Check(HangGuardStep(kHangBailOutMs + 1000, true, true) == HangStep::None, "closed once");
}

void TestHistoryEyes() {
    Check(ParseWords("history_eyes=1").historyEyes, "history_eyes=1");
    Check(!ParseWords("history_eyes=1\nhistory_eyes=off").historyEyes, "history_eyes back off");
    Check(!Same(ParseWords("history_eyes=1"), ParseWords("")), "Same sees history_eyes");
    // The sets: inside the AA object's sets, 0x628 apart from its known layout, two groups.
    int groups[2] = {0, 0};
    for (const HistorySet& h : kHistorySets) {
        Check((h.offset - 0x18) % kSetSize == 0 || h.offset == 0x19320 || h.offset == 0x19948 ||
                  h.offset == 0x19F70,
              "a known set");
        ++groups[h.group];
    }
    Check(groups[0] == 2 && groups[1] == 2, "two sets a group");
    Check(kHistorySets[0].offset == 0x640 && kHistorySets[0].made == Made::Template5 &&
              kHistorySets[0].listed,
          "+0x640: the template pool's set 5, listed");
    Check(kHistorySets[1].offset == 0x19320 && !kHistorySets[1].listed,
          "+0x19320: format 0x81, not listed (as the game)");
    // No self pointers.
    uint8_t set[kSetSize] = {};
    const uint64_t at = 0x7FF600001000ull;
    Check(NoSelfPointers(set, sizeof(set), at), "zeros are not self pointers");
    uint64_t inside = at + 0x88;
    std::memcpy(set + 0x40, &inside, sizeof(inside));
    Check(!NoSelfPointers(set, sizeof(set), at), "a pointer into itself is refused");
    uint64_t past = at + kSetSize;
    std::memcpy(set + 0x40, &past, sizeof(past));
    Check(NoSelfPointers(set, sizeof(set), at), "a pointer just past it is fine");
    Check(SameShape(2, 2) && !SameShape(0, 0) && !SameShape(2, 1), "the copy's shape");
    Check(OwnPrevious(0, true, false) && !OwnPrevious(1, true, false), "history_keep=left: left only");
    Check(OwnPrevious(0, false, true) && OwnPrevious(1, false, true), "history_eyes: both eyes");
    Check(!OwnPrevious(0, false, false) && !OwnPrevious(1, false, false), "neither: as before");
    Check(SkipsRightCopy(true, false) && !SkipsRightCopy(true, true) && !SkipsRightCopy(false, false),
          "history_keep's skip yields to history_eyes");
}

void TestEyeSize() {
    const Words w = ParseWords("on\neye_size=1");
    Check(ResolutionText(true, "match", true, w) == "match", "resolution.txt's own word wins");
    Check(ResolutionText(false, "", true, w) == "eye", "native on + eye_size=1: eye");
    Check(ResolutionText(false, "", false, w).empty(), "native not on: the game's own size");
    Check(ResolutionText(false, "", true, ParseWords("on")).empty(), "eye_size off: nothing");
}

// The game's exe, mapped by sections at their RVAs.
bool LoadImage(const std::string& path, std::vector<uint8_t>* image) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return false;
    const std::vector<uint8_t> raw((std::istreambuf_iterator<char>(file)),
                                   std::istreambuf_iterator<char>());
    if (raw.size() < 0x400 || raw[0] != 'M' || raw[1] != 'Z') return false;
    uint32_t pe = 0;
    std::memcpy(&pe, raw.data() + 0x3C, 4);
    if (pe + 0x108 > raw.size() || std::memcmp(raw.data() + pe, "PE\0\0", 4) != 0) return false;
    uint16_t sections = 0, optSize = 0;
    std::memcpy(&sections, raw.data() + pe + 6, 2);
    std::memcpy(&optSize, raw.data() + pe + 20, 2);
    uint32_t sizeOfImage = 0;
    std::memcpy(&sizeOfImage, raw.data() + pe + 24 + 56, 4);
    image->assign(sizeOfImage, 0);
    const size_t table = pe + 24 + optSize;
    for (uint16_t i = 0; i < sections; ++i) {
        const uint8_t* s = raw.data() + table + i * 40;
        if (s + 40 > raw.data() + raw.size()) return false;
        uint32_t va = 0, rawSize = 0, rawAt = 0;
        std::memcpy(&va, s + 12, 4);
        std::memcpy(&rawSize, s + 16, 4);
        std::memcpy(&rawAt, s + 20, 4);
        if (static_cast<uint64_t>(rawAt) + rawSize > raw.size()) rawSize = 0;
        if (static_cast<uint64_t>(va) + rawSize > sizeOfImage) rawSize = sizeOfImage - va;
        std::memcpy(image->data() + va, raw.data() + rawAt, rawSize);
    }
    return true;
}

void TestGame(const std::string& exe) {
    std::vector<uint8_t> image;
    if (!LoadImage(exe, &image)) {
        std::printf("the game's exe not found (%s): its checks skipped\n", exe.c_str());
        return;
    }
    const Found f = CheckPlaces(image.data(), image.size());
    Check(f.taaCopy, "exe: the TAA history copy at +0x615212 (calls +0x7EAC40)");
    Check(f.presentId, "exe: the Present wrapper's frame id at +0x435216");
    Check(f.counter, "exe: the tick's inc of the frame counter +0x1A06750");
    Check(HistoryPlacesFound(image.data(), image.size()),
          "exe: every making of the temporal sets (+0x617BF5, +0x617F68, +0x6181D1, +0xAF9C99, "
          "+0x6137C3, +0x6068D3) and its call");
    {
        std::vector<uint8_t> moved = image;
        moved[0x617BF5 + 14] = 0x06;  // another template index
        Check(!HistoryPlacesFound(moved.data(), moved.size()), "exe: another template refused");
    }
    // The tick's latency markers give the frame counter as the id (mov r8d, [rip+X] -> +0x1A06750).
    const uint32_t markers[3] = {0x4C4850, 0x4C48BD, 0x4C4DB6};
    for (const uint32_t at : markers) {
        Check(image[at] == 0x44 && image[at + 1] == 0x8B && image[at + 2] == 0x05 &&
                  Rel32Target(image.data(), image.size(), at, 7) == kFrameCounter,
              "exe: a tick marker's id is the frame counter");
    }
    // The wrapper is slot 10 of its vtable (+0x110BB68), image base 0x140000000.
    uint64_t slot = 0;
    std::memcpy(&slot, image.data() + 0x110BBB8, sizeof(slot));
    Check(slot == 0x140434AC0ull, "exe: +0x434AC0 is the vtable's slot 10");
}

}  // namespace

int main(int argc, char** argv) {
    TestWords();
    TestPlaces();
    TestOrdinal();
    TestKeyed();
    TestPace();
    TestHang();
    TestEyeSize();
    TestHistoryEyes();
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
