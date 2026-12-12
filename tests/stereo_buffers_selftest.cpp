// Offline checks for native stereo's own buffers and banked values (src/game/StereoBuffers.h,
// docs/NATIVE-STEREO.md B12-A):
// 1. The words own_streams=, own_light=, view_bank= (and that native_stereo.txt's own parser
//    is not changed by them).
// 2. The streams: the game's parity, the slots, a new stream as the init makes one, the swap of
//    12 slots and its undoing (a slot the game wrote in between kept).
// 3. The shadow/light buffer objects swapped by content.
// 4. The view windows: changed words, restore, pointer-like qwords left alone.
// 5. With the game's exe (argument 1, TSUSHIMAVR_GAME_EXE, or Steam's default folder): every
//    place on the pinned build, and a moved call or global refused. Skipped without the exe.

#define _CRT_SECURE_NO_WARNINGS  // std::getenv

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "core/ModSwitches.h"
#include "game/StereoBuffers.h"

using namespace tsv::stereobuf;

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

// --- 1. The words --------------------------------------------------------------------------------

void TestWords() {
    const Words none = ParseWords(true, "on\n");
    Check("words: off by default", !none.ownStreams && !none.ownLight && none.viewBank == ViewBank::Off);
    Check("words: no file, all off", !ParseWords(false, "own_streams=1\nown_light=1").ownStreams);
    const Words all = ParseWords(true, "on fallback\r\nown_streams=1\r\nOWN_LIGHT on\nview_bank=probe\n");
    Check("words: own_streams=1", all.ownStreams);
    Check("words: OWN_LIGHT on (any case, a space)", all.ownLight);
    Check("words: view_bank=probe", all.viewBank == ViewBank::Probe);
    Check("words: view_bank=restore", ParseWords(true, "view_bank=restore").viewBank == ViewBank::Restore);
    Check("words: the last wins", !ParseWords(true, "own_streams=1\nown_streams=0").ownStreams);
    Check("words: a comment is not a word", !ParseWords(true, "# own_streams=1\n").ownStreams);
    Check("words: after a comment's mark", ParseWords(true, "own_light=yes # try").ownLight);
    Check("words: a bad view_bank keeps the last",
          ParseWords(true, "view_bank=probe\nview_bank=maybe").viewBank == ViewBank::Probe);
    Check("words: view_bank=off", ParseWords(true, "view_bank=probe\nview_bank=off").viewBank == ViewBank::Off);
    Check("words: Same", Same(all, all) && !Same(all, none));
    Check("words: names", std::strcmp(ViewBankName(ViewBank::Restore), "restore") == 0 &&
                              std::strcmp(ViewBankName(ViewBank::Off), "off") == 0);
    // native_stereo.txt's own parser leaves them alone.
    const auto s = tsv::syncstereo::ParseSwitch(true, "on\nown_streams=1\nown_light=1\nview_bank=restore\n");
    const tsv::syncstereo::Settings plain = tsv::syncstereo::ParseSwitch(true, "on\n");
    Check("the switch: mode kept with the new words", s.mode == tsv::syncstereo::Mode::On);
    Check("the switch: nothing else changed",
          s.gpuWait == plain.gpuWait && s.skinWait == plain.skinWait &&
              s.historyCut == plain.historyCut && s.cascadesLeft == plain.cascadesLeft &&
              s.shadowMapsLeft == plain.shadowMapsLeft && s.eyes == plain.eyes);
}

// --- 2. The streams -------------------------------------------------------------------------------

void TestStreams() {
    Check("parity: even", StreamParity(1000) == 0 && LightParity(1000) == 0);
    Check("parity: odd", StreamParity(1001) == 1 && LightParity(1001) == 1);
    Check("parity: odd negative is -1 for the streams (the game's signed %)",
          StreamParity(-3) == -1 && LightParity(-3) == 1);
    Check("slots: parity 0 stream 0", SlotOffset(0, 0) == 0x1D4B0);
    Check("slots: parity 1 stream 0", SlotOffset(1, 0) == 0x1D4B0 + 12 * 8);
    Check("slots: parity 1 stream 11", SlotOffset(1, 11) == 0x1D4B0 + 23 * 8);
    Check("slots: outside refused", SlotOffset(-1, 0) < 0 && SlotOffset(2, 0) < 0 &&
                                        SlotOffset(0, 12) < 0 && SlotOffset(0, -1) < 0);

    uint8_t s[kStreamSize];
    std::memset(s, 0xCC, sizeof(s));
    Check("fresh: made", FreshStream(64, 0x40000 / 64, s));
    bool zero = true;
    for (size_t i = 0; i < kStreamSize; ++i) {
        if (i >= 0x18 && i < 0x1C) continue;
        if (i >= 0x30) continue;
        zero = zero && s[i] == 0;
    }
    Check("fresh: cursor, array, count, lock and map 0", zero);
    Check("fresh: +0x18 is 5 (the init's qword)", ReadU64(s + 0x18) == 5);
    Check("fresh: stride and room", ReadI32(s + 0x30) == 64 && ReadI32(s + 0x34) == 0x1000);
    Check("fresh: looks like a stream", LooksLikeStream(s));
    uint8_t keep[kStreamSize];
    std::memcpy(keep, s, sizeof(s));
    Check("fresh: a bad stride refused", !FreshStream(0, 1, s) && !FreshStream(-4, 1, s) &&
                                             !FreshStream(0x40001, 1, s) && !FreshStream(4, 0, s));
    Check("fresh: a refused one writes nothing", std::memcmp(keep, s, sizeof(s)) == 0);
    uint8_t odd[kStreamSize];
    FreshStream(36, 0x40000 / 36, odd);
    Check("fresh: stride 36 (not a power of two)", LooksLikeStream(odd) && ReadI32(odd + 0x34) == 7281);
    int32_t wrong = 5;
    std::memcpy(odd + 0x34, &wrong, 4);
    Check("a stream whose room is not 0x40000 / stride is not one", !LooksLikeStream(odd));

    uint64_t slots[kStreams], ours[kStreams], game[kStreams];
    for (int i = 0; i < kStreams; ++i) {
        game[i] = 0x10000 + i * 0x40;
        ours[i] = 0x90000 + i * 0x40;
        slots[i] = game[i];
    }
    SlotSwap sw;
    Check("swap: installed", Install(slots, ours, &sw) == Swap::Done && sw.installed);
    bool allOurs = true;
    for (int i = 0; i < kStreams; ++i) allOurs = allOurs && slots[i] == ours[i];
    Check("swap: the slots are ours", allOurs);
    Check("swap: twice is Already", Install(slots, ours, &sw) == Swap::Already);
    Check("swap: back", Restore(slots, ours, &sw) == kStreams && !sw.installed);
    bool allGame = true;
    for (int i = 0; i < kStreams; ++i) allGame = allGame && slots[i] == game[i];
    Check("swap: the game's again", allGame);
    Check("swap: back twice does nothing", Restore(slots, ours, &sw) == 0);
    // The game's init wrote a slot in between: that one is kept.
    Install(slots, ours, &sw);
    slots[3] = 0x77777;
    Check("swap: 11 back when the game wrote one", Restore(slots, ours, &sw) == 11);
    Check("swap: the game's new one kept", slots[3] == 0x77777 && slots[4] == game[4]);
    // Refusals: a null slot, one of ours still in (not undone), a null of ours.
    slots[3] = game[3];
    SlotSwap r1;
    uint64_t withNull[kStreams];
    std::memcpy(withNull, slots, sizeof(slots));
    withNull[5] = 0;
    Check("swap: a null slot refused", Install(withNull, ours, &r1) == Swap::Refused && !r1.installed &&
                                           withNull[0] == game[0]);
    uint64_t stale[kStreams];
    std::memcpy(stale, slots, sizeof(slots));
    stale[7] = ours[2];
    Check("swap: one of ours still in refused", Install(stale, ours, &r1) == Swap::Refused &&
                                                    stale[0] == game[0]);
    uint64_t oursNull[kStreams];
    std::memcpy(oursNull, ours, sizeof(ours));
    oursNull[0] = 0;
    Check("swap: a null of ours refused", Install(slots, oursNull, &r1) == Swap::Refused &&
                                              slots[0] == game[0]);
}

// --- 3. The light buffers ------------------------------------------------------------------------

void TestObjects() {
    uint8_t slot[kBufferObject], ours[kBufferObject], game[kBufferObject];
    for (size_t i = 0; i < kBufferObject; ++i) {
        game[i] = static_cast<uint8_t>(0x10 + i);
        ours[i] = static_cast<uint8_t>(0x80 + i);
    }
    std::memcpy(slot, game, sizeof(slot));
    ObjectSwap sw;
    Check("object: installed", InstallObject(slot, ours, &sw) == Swap::Done &&
                                   std::memcmp(slot, ours, sizeof(slot)) == 0);
    Check("object: twice is Already", InstallObject(slot, ours, &sw) == Swap::Already);
    // The game made ours a descriptor index while it was in (+0x14).
    const int32_t index = 1234;
    std::memcpy(slot + 0x14, &index, 4);
    Check("object: back", RestoreObject(slot, ours, &sw) && !sw.installed &&
                              std::memcmp(slot, game, sizeof(slot)) == 0);
    Check("object: ours keeps what the game added", ReadI32(ours + 0x14) == 1234);
    Check("object: back twice does nothing", !RestoreObject(slot, ours, &sw) &&
                                                 std::memcmp(slot, game, sizeof(slot)) == 0);
    // The game made its buffer again in between: the slot is left as it is.
    InstallObject(slot, ours, &sw);
    uint8_t remade[kBufferObject];
    std::memset(remade, 0x5A, sizeof(remade));
    std::memcpy(slot, remade, sizeof(slot));
    uint8_t oursBefore[kBufferObject];
    std::memcpy(oursBefore, ours, sizeof(ours));
    Check("object: a remade slot not put back", !RestoreObject(slot, ours, &sw) &&
                                                     std::memcmp(slot, remade, sizeof(slot)) == 0 &&
                                                     std::memcmp(ours, oursBefore, sizeof(ours)) == 0);
    // Refusals: ours without a resource, a slot without one, the slot already ours.
    ObjectSwap r;
    uint8_t empty[kBufferObject] = {};
    std::memcpy(slot, game, sizeof(slot));
    Check("object: ours without a resource refused", InstallObject(slot, empty, &r) == Swap::Refused &&
                                                         std::memcmp(slot, game, sizeof(slot)) == 0);
    Check("object: a slot without one refused", InstallObject(empty, ours, &r) == Swap::Refused);
    std::memcpy(slot, ours, sizeof(slot));
    Check("object: the slot already ours refused", InstallObject(slot, ours, &r) == Swap::Refused);
}

// --- 4. The view windows ------------------------------------------------------------------------

void TestView() {
    Check("pointer: a heap pointer", LooksLikePointer(0x000001F2'3456'7890ull));
    Check("pointer: an image address", LooksLikePointer(0x00007FF6'1234'0000ull));
    Check("pointer: two floats are not", !LooksLikePointer(0x3F800000'3F800000ull));
    Check("pointer: a small counter is not", !LooksLikePointer(12345));
    Check("pointer: kernel space is not", !LooksLikePointer(0xFFFF8000'00000000ull));

    uint8_t banked[kViewWindow] = {}, now[kViewWindow] = {};
    for (size_t i = 0; i < kViewWindow; i += 4) {
        const float f = 1.0f + static_cast<float>(i);
        std::memcpy(banked + i, &f, 4);
        std::memcpy(now + i, &f, 4);
    }
    int restored = 0;
    WindowDiff d = CompareWindow(banked, now, kViewWindow, false, &restored);
    Check("view: the same, nothing changed", d.changed == 0 && d.first == -1 && restored == 0);
    const float used = 99.0f;
    std::memcpy(now + 0x10, &used, 4);
    std::memcpy(now + 0x24, &used, 4);
    const uint64_t pointer = 0x000001F2'0000'1000ull, pointer2 = 0x000001F2'0000'2000ull;
    std::memcpy(banked + 0x30, &pointer, 8);
    std::memcpy(now + 0x30, &pointer2, 8);
    d = CompareWindow(banked, now, kViewWindow, false, &restored);
    Check("view probe: 3 words changed, 1 in a pointer", d.changed == 3 && d.pointers == 1 &&
                                                            d.first == 0x10 && restored == 0);
    Check("view probe: nothing written", ReadI32(now + 0x10) == ReadI32(reinterpret_cast<const uint8_t*>(&used)));
    d = CompareWindow(banked, now, kViewWindow, true, &restored);
    Check("view restore: the two floats back", restored == 2 &&
                                                   std::memcmp(now + 0x10, banked + 0x10, 4) == 0 &&
                                                   std::memcmp(now + 0x24, banked + 0x24, 4) == 0);
    Check("view restore: the pointer left alone", ReadU64(now + 0x30) == pointer2);
    Check("view: five windows of 0x40", kViewWindows == 5 && kViewWindow == 0x40 &&
                                            kViewBank[0] == 0x34B73D0 + 0x2E8 &&
                                            kViewBank[4] == 0x1EF13B0);
}

// --- 5. The game's exe ----------------------------------------------------------------------------

void TestGame(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    const std::vector<uint8_t> exe((std::istreambuf_iterator<char>(file)),
                                   std::istreambuf_iterator<char>());
    if (exe.empty()) {
        std::printf("skipped: no game exe at %s\n", path.c_str());
        return;
    }
    tsv::syncstereo::FileText text;
    Check("the exe has a .text section", tsv::syncstereo::TextOfFile(exe.data(), exe.size(), &text));
    if (!text.data) return;
    if (exe.size() != tsv::modswitch::kPinnedSize) {
        std::printf("skipped: the exe is not the pinned build (%zu bytes)\n", exe.size());
        return;
    }
    const size_t textAt = static_cast<size_t>(text.data - exe.data());
    const auto fetchOf = [&](const std::vector<uint8_t>& bytes) {
        return [&bytes, &text, textAt](uint32_t rva, size_t size) -> const uint8_t* {
            if (rva < text.rva || rva + size > text.rva + text.size) return nullptr;
            return bytes.data() + textAt + (rva - text.rva);
        };
    };
    const Places p = CheckPlaces(fetchOf(exe));
    Check("pinned exe: the streams' places (reset site, reset, writer, init)", p.streams);
    Check("pinned exe: the light buffers' places (upload, its call, making, ctor, allocator)", p.light);
    for (const Piece& piece : kPieces) {
        char name[96];
        std::snprintf(name, sizeof(name), "pinned exe: piece +0x%X", piece.rva);
        Check(name, PieceOk(piece, fetchOf(exe)));
    }
    const auto moved = [&](uint32_t rva, uint8_t x) {
        std::vector<uint8_t> copy(exe);
        copy[textAt + (rva - text.rva)] ^= x;
        return CheckPlaces(fetchOf(copy));
    };
    {
        const Places m = moved(kResetSite + 3, 0x08);  // the lea's AA object moved
        Check("pinned exe: a moved AA object refused (streams), light kept", !m.streams && m.light);
    }
    {
        const Places m = moved(kResetSite + 8, 0x10);  // the reset's call moved
        Check("pinned exe: a moved reset call refused", !m.streams);
    }
    {
        const Places m = moved(0x6179C0 + 2, 0x04);  // the reset's counter moved
        Check("pinned exe: a moved counter in the reset refused", !m.streams);
    }
    {
        const Places m = moved(0x618B10 + 1, 0x01);  // the init's size 0x39
        Check("pinned exe: another stream size refused", !m.streams);
    }
    {
        const Places m = moved(kLightUpload + 25, 0x10);  // + 0x14F90 -> other
        Check("pinned exe: a moved light buffer refused, streams kept", !m.light && m.streams);
    }
    {
        const Places m = moved(kLightMake + 41, 0x10);  // the first allocation's call moved
        Check("pinned exe: a moved allocator call refused", !m.light);
    }
    {
        const Places m = moved(kLightUploadCall + 3, 0x08);  // the tick's manager moved
        Check("pinned exe: a moved shadow manager refused", !m.light);
    }
}

}  // namespace

int main(int argc, char** argv) {
    TestWords();
    TestStreams();
    TestObjects();
    TestView();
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
