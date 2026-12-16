// Offline checks for game_hud.txt (src/xr/GameHud.h): the words, what each mode shows, and that
// its pieces line up with the HUD's parts (src/xr/HudLayout.h).
//
//   build\bin\game_hud_selftest.exe

#include <cstdio>
#include <cstring>
#include <string>

#include "xr/GameHud.h"
#include "xr/HudLayout.h"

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

void TestParse() {
    using gamehud::Mode;
    Check("parse: no text is health (the default, 2026-12-16)", gamehud::Parse("").mode == Mode::Health);
    Check("parse: health", gamehud::Parse("health\n").mode == Mode::Health);
    Check("parse: health_only", gamehud::Parse("HEALTH_ONLY").mode == Mode::Health);
    Check("parse: on", gamehud::Parse("on\n").mode == Mode::On);
    Check("parse: minimal", gamehud::Parse("minimal\n").mode == Mode::Minimal);
    Check("parse: off", gamehud::Parse("off\r\n").mode == Mode::Off);
    Check("parse: upper case", gamehud::Parse("OFF").mode == Mode::Off);
    Check("parse: a comment", gamehud::Parse("# off\nminimal # off\n").mode == Mode::Minimal);
    Check("parse: the last word wins", gamehud::Parse("off\non\n").mode == Mode::On);
    const gamehud::Config odd = gamehud::Parse("maybe\n");
    Check("parse: an unknown word is flagged", odd.unknown);
    Check("parse: and leaves it health", odd.mode == Mode::Health);
    Check("parse: known words are not flagged", !gamehud::Parse("minimal\n").unknown);
}

void TestPieces() {
    using gamehud::Mode;
    using gamehud::Piece;
    for (int i = 0; i < gamehud::kPieces; ++i) {
        Check("on: every piece shown", gamehud::PieceShown(Mode::On, static_cast<Piece>(i)));
        Check("off: no piece shown", !gamehud::PieceShown(Mode::Off, static_cast<Piece>(i)));
    }
    Check("minimal: subtitles", gamehud::PieceShown(Mode::Minimal, Piece::Subtitles));
    Check("minimal: the prompt line", gamehud::PieceShown(Mode::Minimal, Piece::PromptLine));
    Check("minimal: cards", gamehud::PieceShown(Mode::Minimal, Piece::Card));
    Check("minimal: the band (cannot be cut)", gamehud::PieceShown(Mode::Minimal, Piece::Band));
    for (Piece p : {Piece::BottomLeft, Piece::BottomRight, Piece::TopLeft, Piece::TopRight,
                    Piece::Banner, Piece::Popups}) {
        Check("minimal: corners, banner and pop-ups dropped", !gamehud::PieceShown(Mode::Minimal, p));
    }
    Check("eyes: on", gamehud::EyesShown(Mode::On));
    Check("eyes: health (the world's prompts out of a fight)", gamehud::EyesShown(Mode::Health));
    for (int i = 0; i < gamehud::kPieces; ++i) {
        Check("health: every piece (the shader keeps its rectangles)",
              gamehud::PieceShown(Mode::Health, static_cast<Piece>(i)));
    }
    Check("health: its name parses back", gamehud::Parse(gamehud::Name(Mode::Health)).mode == Mode::Health &&
                                               std::strcmp(gamehud::Name(Mode::Health), "health") == 0);
    Check("health: said", std::strstr(gamehud::Describe(Mode::Health), "health bar") != nullptr);
    Check("eyes: minimal", gamehud::EyesShown(Mode::Minimal));
    Check("eyes: not off", !gamehud::EyesShown(Mode::Off));
    Check("names", std::strcmp(gamehud::Name(Mode::On), "on") == 0 &&
                       std::strcmp(gamehud::Name(Mode::Minimal), "minimal") == 0 &&
                       std::strcmp(gamehud::Name(Mode::Off), "off") == 0);
    Check("names parse back", gamehud::Parse(gamehud::Name(Mode::Minimal)).mode == Mode::Minimal &&
                                  gamehud::Parse(gamehud::Name(Mode::Off)).mode == Mode::Off);
}

// The first five pieces are hud::Parts() in its order.
void TestPartsLineUp() {
    Check("parts: five", hud::kParts == 5);
    const hud::Part* parts = hud::Parts();
    const char* names[] = {"bottom left", "bottom right", "top left", "top right", "subtitles"};
    for (int i = 0; i < hud::kParts && i < 5; ++i) {
        Check("parts: the order GameHud.h assumes", std::strcmp(parts[i].name, names[i]) == 0);
        Check("parts: index to piece", static_cast<int>(gamehud::PartPiece(i)) == i);
    }
    Check("parts: out of range is the band", gamehud::PartPiece(5) == gamehud::Piece::Band &&
                                                 gamehud::PartPiece(-1) == gamehud::Piece::Band);
    Check("parts: the subtitles kept in minimal",
          gamehud::PieceShown(gamehud::Mode::Minimal, gamehud::PartPiece(4)));
}

}  // namespace

int main() {
    TestParse();
    TestPieces();
    TestPartsLineUp();
    std::printf("game_hud_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
