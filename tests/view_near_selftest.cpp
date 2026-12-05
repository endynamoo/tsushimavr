// Offline checks for the near plane of the mod's views (src/game/ViewNear.h).
//
//   build\bin\view_near_selftest.exe

#include <cmath>
#include <cstdio>

#include "game/ViewNear.h"

using namespace tsv::viewnear;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok, float value = 0.0f) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s value=%.3f\n", name, value);
    }
}

bool Near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

}  // namespace

int main() {
    // No file: on, 16.5 cm, the mod's near plane in cutscenes too.
    {
        const Settings s = Parse("");
        Check("default on", s.on);
        Check("default cm", Near(s.cm, kDefaultCm), s.cm);
        Check("default not game in cutscene", !s.gameInCutscene);
        Check("default nothing unknown", s.unknown == 0);
        const Settings n = Parse(nullptr);
        Check("null on", n.on && Near(n.cm, kDefaultCm));
    }
    // The documented forms.
    {
        const Settings s = Parse("near_cull 12\r\n");
        Check("near_cull 12", s.on && Near(s.cm, 12.0f), s.cm);
        Check("near_cull 12 understood", s.unknown == 0);
        Check("bare number", Near(Parse("20").cm, 20.0f));
        Check("decimal", Near(Parse("near_cull 7.5").cm, 7.5f));
        Check("off", !Parse("off").on);
        Check("off with a number", !Parse("near_cull 12 off").on);
        const Settings g = Parse("near_cull 14\ngame_cutscene # A/B\n");
        Check("game_cutscene", g.gameInCutscene && Near(g.cm, 14.0f) && g.unknown == 0);
        Check("comment only", Parse("# nothing\n").unknown == 0);
    }
    // Out of range or not understood: the default stays, and it is counted.
    {
        const Settings a = Parse("near_cull 0.5");
        Check("too near keeps default", Near(a.cm, kDefaultCm) && a.unknown == 1, a.cm);
        const Settings b = Parse("near_cull 200");
        Check("too far keeps default", Near(b.cm, kDefaultCm) && b.unknown == 1, b.cm);
        const Settings c = Parse("banana");
        Check("unknown word", c.on && c.unknown == 1);
        const Settings d = Parse("near_cull off");
        Check("near_cull without a number", !d.on && d.unknown == 1);
        Check("nan", Near(Parse("nan").cm, kDefaultCm));
        Check("bounds", ValidCm(kMinCm) && ValidCm(kMaxCm) && !ValidCm(0.0f) && !ValidCm(121.0f));
    }
    // Which near plane a SetNear call gets.
    {
        const Settings on = Parse("");
        // The cutscene's NEAR_CLIP for its shot camera, in Jin's eyes: the mod's.
        Check("cutscene in eyes: mod", Near(Near(60.0f, true, true, on), kDefaultCm));
        Check("cutscene small near: mod", Near(Near(2.0f, true, true, on), kDefaultCm));
        // Play: the mod's, over the game's 10 cm.
        Check("play: mod", Near(Near(kGameCm, true, false, on), kDefaultCm));
        // Not the mod's view (shadows, reflections, the game's shot on the screen): the game's.
        Check("not owned: game", Near(Near(60.0f, false, true, on), 60.0f));
        Check("not owned in play: game", Near(Near(kGameCm, false, false, on), kGameCm));
        const Settings off = Parse("off");
        Check("off: game", Near(Near(60.0f, true, true, off), 60.0f));
        Check("off in play: game", Near(Near(kGameCm, true, false, off), kGameCm));
        const Settings ab = Parse("game_cutscene");
        Check("game_cutscene: the cutscene's", Near(Near(60.0f, true, true, ab), 60.0f));
        Check("game_cutscene in play: mod", Near(Near(kGameCm, true, false, ab), kDefaultCm));
        Settings bad = on;
        bad.cm = -3.0f;
        Check("invalid setting: game", Near(Near(kGameCm, true, false, bad), kGameCm));
    }
    // The hook's bytes are View::SetNear's: push rbx; sub rsp, 20h; mov rax, [rcx];
    // mov rbx, rcx; movss [rcx+664h], xmm1.
    {
        Check("bytes store the near at +0x664",
              kSetNearBytes[12] == 0xF3 && kSetNearBytes[15] == 0x89 &&
                  kSetNearBytes[16] == (kViewNear & 0xFF) &&
                  kSetNearBytes[17] == ((kViewNear >> 8) & 0xFF));
    }

    std::printf("view_near_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
