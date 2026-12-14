// Offline checks for native stereo's shared shadow work (src/game/StereoSharedShadows.h,
// docs/NATIVE-STEREO.md "B13-shared-shadows", feat/ns-shared-shadows):
// 1. tile_left= (off by default, any case, a comment after, the last wins, nothing without the
//    file, a bad value leaves it).
// 2. The skip rule: only the second render, only with the word and the places.
// 3. The shadow tile cache's places on the game's exe when it is there (argument 1,
//    TSUSHIMAVR_GAME_EXE, or Steam's folder), refused with a byte changed or a call moved.

#define _CRT_SECURE_NO_WARNINGS  // std::getenv

#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "core/ModSwitches.h"
#include "game/StereoSharedShadows.h"

using namespace tsv::syncstereo;
using namespace tsv::syncstereo::sharedshadows;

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

void TestWords() {
    Check("no file: off", !ParseWords(false, "tile_left=1\n").tileLeft);
    Check("`on` alone: off", !ParseWords(true, "on\ncascades=left\n").tileLeft);
    Check("tile_left=1", ParseWords(true, "on\ntile_left=1\n").tileLeft);
    Check("TILE_LEFT on (any case, a space, CRLF)", ParseWords(true, "on\r\nTILE_LEFT on\r\n").tileLeft);
    Check("a comment after", ParseWords(true, "tile_left = yes # one cache\n").tileLeft);
    Check("the last wins", !ParseWords(true, "tile_left=1\ntile_left=0\n").tileLeft);
    Check("a bad value leaves it", ParseWords(true, "tile_left=1\ntile_left=maybe\n").tileLeft);
    Check("a commented line is not read", !ParseWords(true, "# tile_left=1\n").tileLeft);
    Check("a longer key is not it", !ParseWords(true, "tile_lefts=1\n").tileLeft);
    Check("no newline at the end", ParseWords(true, "tile_left=1").tileLeft);
    Words a, b;
    b.tileLeft = true;
    Check("SameWords", SameWords(a, a) && !SameWords(a, b));
}

void TestRule() {
    Check("the second render with the word skips", SkipsTile(true, true, true));
    Check("the left render never", !SkipsTile(true, true, false));
    Check("without the word never", !SkipsTile(false, true, true));
    Check("without the places never", !SkipsTile(true, false, true));
}

void TestTable() {
    Check("the pick's call is 17 bytes into its piece", kTilePickCall == kTilePick + 17);
    Check("the choice comes before the end", kTileFit < kTileChoose && kTileChoose < kTileEnd);
    Check("every pattern parses", PatternSize(kTilePieces[0].pattern) == 15 &&
                                      PatternSize(kTilePieces[1].pattern) == 15 &&
                                      PatternSize(kTilePieces[2].pattern) == 9 &&
                                      PatternSize(kTilePieces[3].pattern) == 9 &&
                                      PatternSize(kTilePieces[4].pattern) == 14 &&
                                      PatternSize(kTilePieces[5].pattern) == 18);
}

void TestGame(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    const std::vector<uint8_t> exe((std::istreambuf_iterator<char>(file)),
                                   std::istreambuf_iterator<char>());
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
    Check("the exe: the shadow tile cache", CheckPlaces(fetch).tiles);
    std::vector<uint8_t> copy(text.data, text.data + text.size);
    FileText moved = text;
    moved.data = copy.data();
    const auto fetchCopy = [&](uint32_t rva, size_t size) { return FetchText(moved, rva, size); };
    bool refused = true;
    for (const TilePiece& g : kTilePieces) {
        copy[g.rva - text.rva] ^= 0xFF;
        if (CheckPlaces(fetchCopy).tiles) refused = false;
        copy[g.rva - text.rva] ^= 0xFF;
    }
    Check("a byte changed at each piece: refused; put back: found",
          refused && CheckPlaces(fetchCopy).tiles);
    copy[kTilePickCall + 1 - text.rva] += 1;
    Check("the tile set-up call elsewhere: refused", !CheckPlaces(fetchCopy).tiles);
    copy[kTilePickCall + 1 - text.rva] -= 1;
    copy[kTileCursorRead + 2 - text.rva] += 4;
    Check("another cursor: refused", !CheckPlaces(fetchCopy).tiles);
    copy[kTileCursorRead + 2 - text.rva] -= 4;
}

}  // namespace

int main(int argc, char** argv) {
    TestWords();
    TestRule();
    TestTable();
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
